#pragma once
#include "composer.hpp"
#include "lexicon.hpp"
#include "grammar.hpp"
#include <algorithm>

namespace bridge::hangul::correction {
inline bool syllable(char32_t c) { return c>=U'가' && c<=U'힣'; }

// Expand shifted keys to the recognizer's 24 basic labels, even for ㅙ and ㄲ.
struct Basic {
    char32_t data[7]{};
    unsigned size=0;
    explicit Basic(char32_t c) {
        const Keys keys(c);
        constexpr std::u32string_view split=U"ㄱㄱㄷㄷㅂㅂㅅㅅㅈㅈㅏㅣㅑㅣㅓㅣㅕㅣ";
        for(unsigned i=0;i<keys.size;i++) {
            auto k=keys.data[i];
            auto id=symbols.find(k);
            if(id<24) data[size++]=k;
            else if(id<symbols.size()) {
                data[size++]=split[(id-24)*2];
                data[size++]=split[(id-24)*2+1];
            } else { size=0; return; }
        }
    }
};

enum Reason : uint8_t { Edit=1, Space=2, Context=4, Personal=8, Runner=16, Sentence=32, Grammar=64, Boundary=128 };
struct Hint { char32_t first,second; int gap; };
struct Choice { Text text; int score=0; unsigned why=0; };

class Corrector {
    static constexpr unsigned builtin=std::size(words), capacity=12, span=24;
    // Bounded beam over syllable offsets. Paths contain IDs, never text copies.
    struct Path {
        int16_t score=0;
        uint8_t count=0,why=0,edits=0,ids[8]{};
    };
    struct Beam {
        Path paths[3]{};
        unsigned size=0;
        void push(Path p) {
            unsigned i=0;
            while(i<size && paths[i].score>=p.score) ++i;
            if(i==3) return;
            if(size<3) ++size;
            for(unsigned j=size-1;j>i;j--) paths[j]=paths[j-1];
            paths[i]=p;
        }
    };
    // Only the next eight offsets can receive paths from this position.
    static constexpr unsigned window=Word::limit+1;
    Beam beams[window]{};
    Word custom[capacity]{};
    unsigned used=0;
    uint8_t preference[builtin+capacity]{};
    Choice choices[3]{};
    unsigned found=0;
    const Word &word(unsigned id) const { return id<builtin?words[id]:custom[id-builtin]; }
    int lookup(std::u32string_view s) const {
        if(s.empty() || s.size()>Word::limit) return -1;
        for(unsigned id=0;id<builtin+used;id++) {
            const auto w=word(id).view();
            if(w.size()==s.size() && std::equal(w.begin(),w.end(),s.begin())) return int(id);
        }
        return -1;
    }
    static bool pair(int a,int b) {
        if(a<0 || b<0) return false;
        for(auto p:pairs) if(p.left==a && p.right==b) return true;
        return false;
    }
    struct Link { uint8_t first,second; };
    Link phrases[12]{};
    unsigned links=0;
    bool remembered(int a,int b) const {
        for(unsigned i=0;i<links;i++) if(phrases[i].first==a && phrases[i].second==b) return true;
        return false;
    }
    bool linked(int a,int b) const { return pair(a,b) || remembered(a,b); }
    static int confusion(char32_t a,char32_t b) {
        constexpr std::u32string_view common=U"ㅏㅓㅗㅜㅑㅕㅛㅠㄴㄹㄱㅋㄷㅌㅂㅍㅈㅊㅁㅇ";
        for(unsigned i=0;i<common.size();i+=2)
            if((common[i]==a && common[i+1]==b)||(common[i]==b && common[i+1]==a)) return 5;
        return 0;
    }
    // A final consonant and the next doubled initial may share the same
    // basic key stream, e.g. 낤시 and 날씨. Preserve every observed key.
    static bool sameKeys(const char32_t* source,std::u16string_view target) {
        char32_t expanded[8*7];
        unsigned size=0,at=0;
        for(auto c:target) {
            Basic keys(c);
            for(unsigned k=0;k<keys.size;k++) expanded[size++]=keys.data[k];
        }
        for(unsigned i=0;i<target.size();i++) {
            Basic keys(source[i]);
            for(unsigned k=0;k<keys.size;k++)
                if(at==size || expanded[at++]!=keys.data[k]) return false;
        }
        return at==size;
    }
    // Allow one insertion, deletion or substitution inside one syllable.
    static int difference(char32_t from,char32_t to,const Hint* hints,uint8_t &why) {
        Basic a(from),b(to);
        if(!a.size || !b.size || a.size+1<b.size || b.size+1<a.size) return -1;
        unsigned i=0;
        while(i<a.size && i<b.size && a.data[i]==b.data[i]) ++i;
        if(i==a.size && i==b.size) return -1;
        unsigned x=i+(a.size>=b.size),y=i+(a.size<=b.size);
        while(x<a.size && y<b.size && a.data[x]==b.data[y]) { ++x; ++y; }
        if(x!=a.size || y!=b.size) return -1;
        why|=Edit;
        if(a.size!=b.size) return 0;
        int bonus=confusion(a.data[i],b.data[i]);
        if(hints && hints[i].second==b.data[i] && hints[i].gap>=0 && hints[i].gap<40) {
            why|=Runner;
            bonus+=12-hints[i].gap/5;
        }
        return bonus;
    }
    // A sentence beam stores at most four disjoint replacements per path.
    // The original input is always kept separately by the caller.
    struct Patch { uint8_t begin,end; Path path; };
    struct Line {
        Patch changes[4]{};
        int score=0,last=-1;
        unsigned count=0,why=0;
    };
    struct Lines {
        Line data[3]{};
        unsigned size=0;
        void push(const Line& next) {
            unsigned i=0;
            while(i<size && data[i].score>=next.score) ++i;
            if(i==3) return;
            if(size<3) ++size;
            for(unsigned j=size-1;j>i;j--) data[j]=data[j-1];
            data[i]=next;
        }
    } lines,updated;
    Text normalized;
    unsigned grammarFlags=0;
    bool protectedForm(std::u32string_view s) const {
        return grammar::common(s) || grammar::noun(s) || !grammar::ending(s).empty() ||
               (s.size()>1 && grammar::particle({s.data(),s.size()-1},s.back()));
    }
    void normalize(std::u32string_view s) {
        normalized.size=0;
        grammarFlags=0;
        // Only consume a single space immediately before a standalone particle.
        for(unsigned i=0;i<s.size();) {
            if(!syllable(s[i])) { normalized.append(&s[i++],1); continue; }
            const unsigned start=i;
            while(i<s.size() && syllable(s[i])) ++i;
            std::u32string_view token{s.data()+start,i-start};
            if(i+1<s.size() && s[i]==U' ' && (i+2==s.size() || !syllable(s[i+2])) &&
               (s[i+1]!=U'가' || (i+3<s.size() && s[i+2]==U' ' && syllable(s[i+3]))) &&
               grammar::particle(token,s[i+1]) && lookup({s.data()+i+1,1})<0) {
                normalized.append(token.data(),token.size());
                auto suffix=grammar::particle(token,s[i+1]);
                normalized.append(&suffix,1);
                grammarFlags|=Grammar|Space;
                if(suffix!=s[i+1]) grammarFlags|=Edit;
                i+=2;
                continue;
            }
            if(lookup(token)<0 && token.size()>=2) {
                auto suffix=grammar::particle({token.data(),token.size()-1},token.back());
                if(suffix && suffix!=token.back()) {
                    normalized.append(token.data(),token.size()-1);
                    normalized.append(&suffix,1);
                    grammarFlags|=Grammar|Edit;
                    continue;
                }
                auto ending=grammar::ending(token);
                if(!ending.empty() && ending!=token) {
                    normalized.append(ending.data(),ending.size());
                    grammarFlags|=Grammar|Edit;
                    continue;
                }
            }
            normalized.append(token.data(),token.size());
        }
    }
    void publish(Choice& next) {
        Draft d;
        for(auto c:next.text.view()) if(!d.input(c)) return;
        if(d.preview().view()!=next.text.view()) return;
        for(unsigned k=0;k<found;k++) if(choices[k].text.view()==next.text.view()) return;
        unsigned i=0;
        while(i<found && choices[i].score>=next.score) ++i;
        if(i==3) return;
        if(found<3) ++found;
        for(unsigned j=found-1;j>i;j--) choices[j]=choices[j-1];
        choices[i]=next;
    }
    bool render(Text& out,const Path& p) const {
        for(unsigned i=0;i<p.count;i++) {
            if(i && !out.append(U" ",1)) return false;
            for(char32_t c:word(p.ids[i]).view()) if(!out.append(&c,1)) return false;
        }
        return true;
    }
    void combine(std::u32string_view input,unsigned begin,unsigned end,const Beam& candidates) {
        updated.size=0;
        for(unsigned j=0;j<lines.size;j++) {
            const auto& prev=lines.data[j];
            if(prev.count==4) { updated.push(prev); continue; }
            for(unsigned k=0;k<candidates.size;k++) {
                const auto& p=candidates.paths[k];
                Line next=prev;
                next.changes[next.count++]={uint8_t(begin),uint8_t(end),p};
                next.why|=p.why;
                next.score+=p.score;
                if(prev.count && prev.changes[prev.count-1].end+1==begin && input[begin-1]==U' ' &&
                   linked(prev.last,p.ids[0])) {
                    next.score+=24;
                    next.why|=Context;
                    if(remembered(prev.last,p.ids[0])) next.why|=Personal;
                }
                next.last=p.ids[p.count-1];
                updated.push(next);
            }
        }
        lines=updated;
        for(unsigned k=0;k<candidates.size;k++) {
            const auto& p=candidates.paths[k];
            Choice next;
            if(begin) next.text.append(input.data(),begin);
            if(!render(next.text,p)) continue;
            if(end<input.size() && !next.text.append(input.data()+end,input.size()-end)) continue;
            next.score=p.score;
            next.why=p.why|grammarFlags;
            publish(next);
        }
    }
    void finish(std::u32string_view input) {
        for(unsigned i=0;i<lines.size;i++) {
            const Line& line=lines.data[i];
            if(line.count<2) continue;
            Choice result;
            unsigned at=0;
            bool ok=true;
            for(unsigned j=0;j<line.count;j++) {
                auto& change=line.changes[j];
                if((at<change.begin && !result.text.append(input.data()+at,change.begin-at)) ||
                   !render(result.text,change.path)) { ok=false; break; }
                at=change.end;
            }
            if(!ok || (at<input.size() && !result.text.append(input.data()+at,input.size()-at))) continue;
            result.score=2048+line.score;
            result.why=grammarFlags|line.why|Sentence;
            publish(result);
        }
        if(grammarFlags) {
            Choice grammarOnly{normalized,-1024,grammarFlags};
            publish(grammarOnly);
        }
    }
    void run(std::u32string_view input,unsigned begin,unsigned end,const Hint* hints) {
        const unsigned n=end-begin;
        const std::u32string_view token{input.data()+begin,n};
        if(n<2 || n>span || lookup(token)>=0 || protectedForm(token)) return;
        unsigned l=begin,r=end;
        while(l && input[l-1]==U' ') --l;
        unsigned start=l;
        while(start && syllable(input[start-1])) --start;
        while(r<input.size() && input[r]==U' ') ++r;
        unsigned finish=r;
        while(finish<input.size() && syllable(input[finish])) ++finish;
        const int left=lookup({input.data()+start,l-start}),right=lookup({input.data()+r,finish-r});
        unsigned offsets[span+1];
        offsets[0]=0;
        if(hints) for(unsigned i=0;i<n;i++) offsets[i+1]=offsets[i]+Basic(input[begin+i]).size;
        for(auto &slot:beams) slot.size=0;
        beams[0].push({});
        for(unsigned pos=0;pos<n;pos++) {
            auto &beam=beams[pos%window];
            if(!beam.size) continue;
            for(unsigned id=0;id<builtin+used;id++) {
                auto target=word(id).view();
                unsigned last=pos+target.size();
                if(last>n) continue;
                uint8_t why=0;
                int bonus=0;
                bool match=true;
                for(unsigned j=0;j<target.size();j++) {
                    char32_t c=input[begin+pos+j];
                    if(c==char32_t(target[j])) continue;
                    if(target.size()==1) { match=false; break; }
                    // Most words differ in multiple syllables. Skip expensive
                    // key expansion unless the remainder is identical.
                    for(unsigned t=j+1;t<target.size();++t)
                        if(input[begin+pos+t]!=char32_t(target[t])) { match=false; break; }
                    if(!match) {
                        if((c-U'가')/28==(char32_t(target[j])-U'가')/28 &&
                           sameKeys(input.data()+begin+pos,target)) {
                            match=true;
                            why=Boundary;
                            bonus=150;
                        }
                        break;
                    }
                    bonus=difference(c,target[j],hints?hints+offsets[pos+j]:nullptr,why);
                    match=bonus>=0;
                    break;
                }
                if(!match) continue;
                for(unsigned k=0;k<beam.size;k++) {
                    Path path=beam.paths[k];
                    if(path.count==std::size(path.ids) || (why && path.edits==3)) continue;
                    const int previous=pos?int(path.ids[path.count-1]):left;
                    bool adjacent=linked(previous,id);
                    if(pos && !adjacent) continue;
                    int neighbors=int(adjacent)+int(last==n && linked(id,right));
                    if(remembered(previous,id) || (last==n && remembered(id,right))) {
                        path.why|=Personal;
                        path.score+=10;
                    }
                    if(why && ++path.edits>1) path.why|=Sentence;
                    if(pos) path.why|=Space;
                    if(neighbors) path.why|=Context;
                    if(id>=builtin || preference[id]) path.why|=Personal;
                    path.why|=why;
                    // Exact splits outrank edits. Only external context adds a
                    // large prior, so longer paths don't win by adding spaces.
                    path.score+=bonus+(why?-180:0)+word(id).prior+preference[id]
                                +(pos?-8:0)+(neighbors-int(pos!=0))*24;
                    path.ids[path.count++]=uint8_t(id);
                    beams[last%window].push(path);
                }
            }
            beam.size=0; // Reuse after all outgoing paths have been visited.
        }
        if(beams[n%window].size) combine(input,begin,end,beams[n%window]);
    }
public:
    bool add(std::u32string_view s) {
        if(s.empty() || s.size()>Word::limit || !std::all_of(s.begin(),s.end(),syllable)) return false;
        int id=lookup(s);
        if(id<0) {
            if(used==capacity) return false;
            auto &w=custom[used];
            std::copy(s.begin(),s.end(),w.text);
            w.length=uint8_t(s.size());
            w.prior=8;
            id=builtin+used++;
        }
        preference[id]=10;
        return true;
    }
    // Explicit local feedback. No automatic learning from a prediction.
    void prefer(std::u32string_view s) {
        int id=lookup(s);
        if(id>=0) preference[id]=std::min(15,preference[id]+5);
    }
    // Explicit, session-local pair preferences. Only store known word IDs.
    unsigned remember(std::u32string_view text) {
        if(text.size()>Text::limit) return 0;
        int previous=-1;
        unsigned added=0;
        for(unsigned i=0;i<text.size();) {
            if(!syllable(text[i])) { previous=-1; ++i; continue; }
            unsigned start=i;
            while(i<text.size() && syllable(text[i])) ++i;
            int id=lookup({text.data()+start,i-start});
            if(previous>=0 && id>=0 && !remembered(previous,id)) {
                if(links==std::size(phrases)) {
                    for(unsigned j=1;j<links;j++) phrases[j-1]=phrases[j];
                    --links;
                }
                phrases[links++]={uint8_t(previous),uint8_t(id)};
                ++added;
            }
            previous=id;
            if(i<text.size() && text[i]==U' ') ++i;
        }
        return added;
    }
    unsigned suggest(std::u32string_view s,const Hint* hints=nullptr,unsigned count=0) {
        found=0;
        if(s.size()>Text::limit) return 0;
        normalize(s);
        if(grammarFlags) {
            if(grammarFlags&Edit) hints=nullptr;
            s=normalized.view();
        }
        lines.size=1;
        lines.data[0]={};
        // Only align a runner-up stream if it exactly reconstructs the preview.
        unsigned total=0;
        if(hints) {
            for(auto c:s) if(syllable(c)) {
                Basic keys(c);
                for(unsigned i=0;i<keys.size;i++,total++)
                    if(total>=count || hints[total].first!=keys.data[i]) { hints=nullptr; break; }
                if(!hints) break;
            }
            if(total!=count) hints=nullptr;
        }
        unsigned at=0;
        for(unsigned i=0;i<s.size();) {
            if(!syllable(s[i])) { ++i; continue; }
            unsigned start=i;
            while(i<s.size() && syllable(s[i])) ++i;
            run(s,start,i,hints?hints+at:nullptr);
            if(hints) for(unsigned j=start;j<i;j++) at+=Basic(s[j]).size;
        }
        finish(s);
        return found;
    }
    const Choice* get(unsigned i) const { return i<found?&choices[i]:nullptr; }
};
static_assert(sizeof(Corrector)<=3072);
}
