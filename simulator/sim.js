'use strict';
const $ = id => document.getElementById(id);
const paths={
 pulse:'M2 12h5l3-9 4 18 3-9h5', pause:'M8 5v14M16 5v14',play:'M6 4l13 8-13 8Z',
 reset:'M3 11a9 9 0 1 1 2 7M3 4v7h7',sliders:'M4 6h6m4 0h6M4 18h11m4 0h1M4 12h1m4 0h11M10 4h4v4h-4zM5 10h4v4H5zM15 16h4v4h-4z',
 help:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M9 9a3 3 0 1 1 5 2c-1 1-2 1-2 3M12 17h.01',
 band:'M7 6l1-4h8l1 4M7 18l1 4h8l1-4M8 6h8q3 0 3 3v6q0 3-3 3H8q-3 0-3-3V9q0-3 3-3M8 12h2l1-2 2 4 1-2h2',
 chip:'M5 5h14v14H5zM9 9h6v6H9zM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3',
 phone:'M7 2h10q2 0 2 2v16q0 2-2 2H7q-2 0-2-2V4q0-2 2-2M10 19h4',
 pen:'M4 16L17 3q1-1 2 0l2 2q1 1 0 2L8 20l-6 2zM14 6l4 4',
 hand:'M8 12V5a1.5 1.5 0 1 1 3 0v6-8a1.5 1.5 0 1 1 3 0v8-6a1.5 1.5 0 1 1 3 0v7-4a1.5 1.5 0 1 1 3 0v7a7 7 0 0 1-13 4L3 13q-1-3 2-2l3 3z',
 shift:'M12 3l10 11h-6v6H8v-6H2Z',space:'M3 9v6h18V9',delete:'M9 5H22v14H9l-7-7zM12 9l6 6m0-6l-6 6',
 enter:'M21 5v10H4l5-5m-5 5l5 5',battery:'M2 7h17v10H2zM22 10v4M5 10h10v4H5zM5 12h10',
 rotate:'M4 10l6-6 10 10-6 6zM15 2q7 0 7 7m0 0-3-2M9 22q-7 0-7-7m0 0 3 2',
 down:'M6 9l6 6 6-6',left:'M15 5l-7 7 7 7',bars:'M4 19v-3m5 3v-7m5 7V8m5 11V4',
 wifi:'M2 8q10-9 20 0M5 12q7-7 14 0M9 16q3-3 6 0M12 20h.1',share:'M6 10H4v11h16V10h-2M12 15V2m-4 4 4-4 4 4',
 more:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M7 12h.2m4.8 0h.2m4.8 0h.2',check:'M3 5l2 2 3-4M3 16l2 2 3-4M11 6h10M11 17h10',
 clip:'M20 11l-8 8A6 6 0 0 1 3 11l9-9a4 4 0 1 1 6 6l-9 9a2 2 0 0 1-3-3l8-8',
 compose:'M11 4H4q-2 0-2 2v14q0 2 2 2h14q2 0 2-2v-7M10 12L20 2l2 2-10 10-4 2Z',
 globe:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M2 12h20M12 2q-9 10 0 20 9-10 0-20',
 trash:'M3 6h18M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7m4-7v7',
 terminal:'M4 5l7 7-7 7M13 19h7',folder:'M3 5h7l2 3h9v12H3zM3 11h18',
 close:'M5 5l14 14M5 19 19 5',download:'M4 15v5h16v-5M12 3v12M7 10l5 5 5-5',
 power:'M12 2v9M6 5a9 9 0 1 0 12 0',stop:'M5 5h14v14H5z',
 right:'M4 12h16m-7-7 7 7-7 7',up:'M12 20V4m-7 7 7-7 7 7'
};
const icon=name=>'<svg aria-hidden="true" viewBox="0 0 24 24"><path d="'+paths[name]+'"/></svg>';
document.querySelectorAll('[data-icon]').forEach(el=>el.outerHTML=icon(el.dataset.icon));
const bytes=Uint8Array.from(atob(wasmData),s=>s.charCodeAt(0));
const w=new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
w._initialize();
const names=['검지 탭','중지 탭','검지 두 번','중지 두 번','왼쪽','오른쪽','위로','아래로','홀드','핀치','시계 방향','반시계 방향'];
const actionNames=[];
for(let i=0;w.actionName(i);i++){
    const data=new Uint8Array(w.memory.buffer,w.actionName(i));
    actionNames.push(new TextDecoder().decode(data.subarray(0,data.indexOf(0))));
}
const basic=Hangul.consonants+Hangul.vowels;
const modes=['대기','제스처','필기','학습','디버그','키 시험'];
const stages=['연결 해제','탐색 중','발견','연결 중','인증 중','연결됨','재연결 중','차단됨','구독 확인 중'];
const state=w.state, band=()=>state(3)===5, phone=()=>!!state(2), armed=()=>!!state(1);
let clock=0, wall=performance.now(), paused=false, sleeping=false, shift=false, pane=2, frozen=false;
let demo=null, fileRows=null, replayAt=0, replayIndex=0, shown=8, lost=0, trialGap=false, lag=false, failure=false;
let stickPower=86, bandPower=92, drain=false, lastDrain=0;
let logs=[], note=[], caret=0, korean=true, pointer=[70,102], volume=50, playing=false;
let last='', lastTime=-1, lastFrame=0, toastTimer, mediaTimer, lastKey='';
const hex=b=>b.toString(16).padStart(2,'0').toUpperCase();
const pad=v=>String(v).padStart(2,'0');
const stamp=()=>pad(Math.floor(clock/60000))+':'+pad(Math.floor(clock/1000)%60)+'.'+String(Math.floor(clock%1000)).padStart(3,'0');
function say(text){
    clearTimeout(toastTimer);
    $('toast').textContent=text; $('toast').hidden=false;
    toastTimer=setTimeout(()=>$('toast').hidden=true,2400);
}
function log(type,message){
    logs.unshift({time:stamp(),type,message});
    if(logs.length>400)logs.pop();
    renderLog();
}
function renderLog(){
    const list=$('logs'), filter=$('filter').value, fragment=document.createDocumentFragment();
    for(const row of logs){
        if(filter && row.type!==filter)continue;
        const el=document.createElement('div');
        el.className='log';
        for(const [tag,field] of [['time','time'],['span','type'],['div','message']]){
            const part=document.createElement(tag);
            if(tag==='span')part.className='tag '+row.type;
            part.textContent=row[field]; el.append(part);
        }
        fragment.append(el);
    }
    if(!fragment.childElementCount)fragment.append('표시할 이벤트가 없습니다.');
    list.replaceChildren(fragment);
}
function flash(el){
    if(!el)return;
    clearTimeout(el.timer);el.classList.add('flash');
    el.timer=setTimeout(()=>el.classList.remove('flash'),245);
}
function media(text){
    $('media').textContent=text;$('media').hidden=false;
    clearTimeout(mediaTimer);mediaTimer=setTimeout(()=>$('media').hidden=true,1300);
}
function drawNote(){
    $('text').textContent=Hangul.compose(note.slice(0,caret));
    $('after').textContent=Hangul.compose(note.slice(caret));
    $('placeholder').hidden=note.length>0;
    $('quick').textContent=note.length?$('text').textContent+'▏'+$('after').textContent:'입력 대기 중';
    $('quick').scrollLeft=$('quick').scrollWidth;
    $('quick').scrollTop=$('quick').scrollHeight;
    const area=$('text').parentElement;
    const delta=$('cursor').getBoundingClientRect().top-area.getBoundingClientRect().top;
    if(delta<0)area.scrollTop+=delta-4;
    else if(delta>area.clientHeight-26)area.scrollTop+=delta-area.clientHeight+26;
}
function keyboard(){
    $('keyboard').innerHTML='';
    for(const str of ['qwertyuiop','asdfghjkl','^zxcvbnm<']){
        const row=document.createElement('div');row.className='row';
        for(const k of str){
            const btn=document.createElement('span');btn.dataset.key=k;
            btn.textContent=k==='^'?'⇧':k==='<'?'⌫':korean?Hangul.keys[k]:k;
            if('^<'.includes(k))btn.className='mod';
            row.append(btn);
        }
        $('keyboard').append(row);
    }
    $('keyboard').insertAdjacentHTML('beforeend','<div class="row bottom"><span class="mod">123</span><span data-key=" ">space</span><span class="mod" data-key="enter">return</span></div>');
    $('lang').lastElementChild.textContent=korean?'한국어 · 두벌식':'English · QWERTY';
}
function language(){korean=!korean;keyboard();log('HID','입력기 전환 · '+(korean?'한국어':'영어'))}
function receive(id,d){
    if(id===2){
        const signed=n=>n>127?n-256:n;
        pointer[0]=Math.max(0,Math.min(155,pointer[0]+signed(d[1])));
        pointer[1]=Math.max(0,Math.min(320,pointer[1]+signed(d[2])));
        Object.assign($('pointer').style,{display:'block',left:pointer[0]+'px',top:pointer[1]+'px'});
        if(d[0])media('클릭');
        if(d[3]){ $('text').parentElement.scrollTop-=signed(d[3])*42; media(d[3]===1?'스크롤 ↑':'스크롤 ↓'); }
        return;
    }
    if(id===3){
        if(d[0]===0xcd)media((playing=!playing)?'재생':'일시 정지');
        else{volume=Math.min(100,Math.max(0,volume+(d[0]===0xe9?5:-5)));media('음량 '+volume+'%')}
        return;
    }
    const code=d[2], upper=d[0]&2;
    if((code===44 && d[0]&1)||code===144){language();return}
    let key='',value='';
    if(code>=4 && code<=29){
        key=String.fromCharCode(97+code-4);
        value=korean?(upper && Hangul.shifted[key] || Hangul.keys[key]):(upper?key.toUpperCase():key);
    }else if(code===42){
        key='<'; if(caret>0)note.splice(--caret,1);
    }else if(code===44){key=' ';value=' '}
    else if(code===40){key='enter';value='\n'}
    else if(code===79||code===80||code===81||code===82){
        // Move by a rendered syllable, never split the keystrokes of a 받침.
        if(code===82)caret=0;
        else if(code===81)caret=note.length;
        else{
            const direction=code===79?1:-1;
            const rendered=Hangul.compose(note);
            const goal=Hangul.compose(note.slice(0,caret)).length+direction;
            for(let j=caret+direction;j>=0 && j<=note.length;j+=direction){
                const left=Hangul.compose(note.slice(0,j));
                if(left.length===goal && left+Hangul.compose(note.slice(j))===rendered){
                    caret=j; break;
                }
            }
        }
    }else if(code===41){media('Esc')}
    else if(code>=30&&code<=39)value=(upper?'!@#$%^&*()':'1234567890')[code-30];
    else value=({55:'.',54:',',56:upper?'?':'/',45:upper?'_':'-',51:':',52:"'"})[code]||'';
    if(value)note.splice(caret++,0,value);
    if(key){
        const el=$('keyboard').querySelector('[data-key="'+key+'"]');
        if(el){el.classList.add('hit');clearTimeout(el.timer);el.timer=setTimeout(()=>el.classList.remove('hit'),180)}
        lastKey=key===' '?'SPACE':key.toUpperCase();
    }
    drawNote();
}
function dispatch(ok){
    const size=w.reports(), addr=w.consume();
    const view=new Uint8Array(w.memory.buffer,addr,size*10);
    for(let n=0;n<size;n++){
        const idx=n*10,id=view[idx], d=view.slice(idx+2,idx+2+view[idx+1]);
        const press=d.some(Boolean);
        if(press)receive(id,d);
        log('HID',['','키보드','마우스','미디어'][id]+' '+(press?'입력':'해제')+'  ·  '+Array.from(d,hex).join(' '));
    }
    if(failure && !ok && !armed()){
        failure=false;w.failNext(0);
        log('ERR','HID 전송 실패 · 입력 잠금');say('전송 실패로 입력을 잠갔습니다.');
    }
    return ok;
}
function unavailable(requireBand=true){
    if(paused)return '시뮬레이션을 재개하세요.';
    if(!stickPower)return '설정에서 StickS3 배터리를 충전하세요.';
    if(requireBand && !band())return '뉴럴밴드를 연결하세요.';
    if(!phone())return '가상 iPhone을 연결하세요.';
    return '';
}
function wake(){return w.tick(clock,1)}
function stopDemo(){
    if(!demo)return;
    demo=null;
    $('demo').innerHTML=icon('play')+'‘한글’ 입력 시연';
    w.arm(0);
}
function changeMode(n){
    stopDemo();wake();w.mode(n);last='';lastKey='';
    if(n===1 || n===2)pane=n;
    if(n===3){pane=2;shift=false;keys()}
    log('SYS',modes[n]+' 모드 · 입력 잠금'); render();
}
function toggleInput(){
    if(armed()){ stopDemo();w.arm(0);log('SYS','입력 잠금');render();return; }
    const why=unavailable(state(0)!==5);
    if(why)return say(why);
    wake();
    if(w.arm(1))log('SYS','입력 활성화 · 30초 후 자동 잠금');
    else say('필기, 제스처 또는 키 시험 모드를 선택하세요.');
    render();
}
function choose(n){
    if(paused)return say('시뮬레이션을 재개하세요.');
    if(n!==state(0))changeMode(n);
}
function toggleLink(phoneLink){
    if(paused)return;
    if(!stickPower||(!phoneLink&&!bandPower))return say('설정에서 배터리를 충전하세요.');
    const on=phoneLink?!phone():!band();
    stopDemo();wake();w.link(phoneLink,on);
    log('BLE',(phoneLink?'가상 iPhone':'뉴럴밴드')+(on?' 연결 완료':' 연결 해제')+' · 입력 잠금');render();
}
function gate(mode){
    let why=unavailable();
    if(!why && state(0)!==mode)why=modes[mode]+' 모드를 선택하세요.';
    if(!why && !armed())why='먼저 ‘입력 활성화’를 누르세요.';
    if(why){say(why);return false}
    wake();return true;
}
const reviewing=()=>state(0)===2 && $('review').checked;
const sending=()=>state(15)>0;
function renderDraft(){
    const active=reviewing(), busy=sending();
    $('review').disabled=paused||state(0)!==2||!!demo||!!state(14);
    $('editor').hidden=!active;
    $('demo').hidden=active;
    const mode=active?w.languageMode():0, wait=w.waitingFor();
    $('lang').disabled=paused||(busy&&!wait);
    $('erase').disabled=paused||busy;
    $('languagePanel').hidden=!active;
    $('switchMethod').disabled=busy;
    $('sync').hidden=!wait;
    if(wait){
        const matches=wait===(korean?1:2);
        $('syncText').textContent=matches?'입력기 확인 후 이어 보내세요.':'가상 휴대폰 아래에서 '+(wait===1?'한국어':'영어')+'로 전환하세요.';
        $('syncOK').disabled=!matches;
    }
    if($('letters').dataset.mode!==String(mode)){shift=false;keys()}
    [...$('languages').children].forEach((b,i)=>{
        b.setAttribute('aria-pressed',i===mode);
        b.disabled=busy||!armed();
    });
    $('languageHint').textContent=['한글 자모를 입력하세요. 언어를 바꿔도 초안은 유지됩니다.',
        '영문·숫자·기호 합성 필기 · Shift로 대문자를 입력하세요.',
        '공백이나 Enter를 입력하면 한글로 돌아갑니다.'][mode];
    $('punctuation').lastElementChild.disabled=!!mode;
    $('englishMarks').hidden=!mode;

    const draft=$('draft');
    const data=new Uint32Array(w.memory.buffer,w.preview(),state(17)+1);
    draft.textContent=String.fromCodePoint(...data.subarray(0,data.indexOf(0)));
    draft.classList.toggle('boundary',!!state(16));
    draft.scrollTop=draft.scrollHeight;
    $('draftCount').textContent=busy?'남은 키 '+state(15):state(14)+' / '+state(17);
    $('cancelDraft').disabled=paused||!state(14);
    $('correctDraft').disabled=$('commit').disabled=$('eraseGlyph').disabled=busy||!state(14)||!armed();
    if(/[A-Za-z0-9]/.test(draft.textContent))$('correctDraft').disabled=true;
    $('commit').lastChild.textContent=busy?'전송 중':'확정 전송';
    if(active && armed()){
        $('hint').textContent=busy?'취소하면 남은 키 전송을 중지합니다.':'삭제는 자모 한 단계씩 되돌립니다. 잠그면 초안이 지워집니다.';
    }
}
function confirmDraft(){
    if(!gate(2)||sending())return;
    if(!korean&&!/[A-Za-z]/.test($('draft').textContent))return say('가상 iPhone 입력기를 한국어로 전환하세요.');
    if(!w.confirmMixed(korean?1:2,Number($('switchMethod').value)))return say(state(6)<state(14)*30?'자동 잠금까지 전송 시간이 부족합니다.':'두벌식으로 조합할 수 없는 경계입니다. 음절 구분을 수정하세요.');
    $('toast').hidden=true;
    log('SYS','초안 확정 · '+state(15)+'키');
    render();
}
function write(ch,auto=false){
    if(!auto && state(0)===3)return trainSample(ch);
    if(demo&&!auto)return say('시연을 중지한 후 입력하세요.');
    if(!gate(2)||sending())return false;
    let idx=basic.indexOf(ch);
    if(idx>=0){
        const guess=simulateEmg(idx);
        if(guess<0){render();return false;}
        ch=basic[guess];
    }else if(reviewing() && w.languageMode() && englishLabels.includes(ch.toLowerCase())){
        const expected=ch.toLowerCase(),id=englishLabels.indexOf(expected);
        const start=performance.now(),guess=w.englishStroke(id,900+id,trialGap);
        $('measurement').textContent='G5E1 · '+(performance.now()-start).toFixed(2)+' ms';
        fileRows=null;replayInfo();signal=adc.slice();lastTime=clock;
        if(trialGap){lost++;trialGap=false}
        if(guess<0){
            log('ERR','G5E1 · 필기 구간 거부');say('신호 또는 판정이 불확실해 건너뛰었습니다.');render();return false;
        }
        const predicted=englishLabels[guess];
        log('EMG','G5E1 합성 필기 · '+expected+' → '+predicted);
        ch=/[A-Z]/.test(ch)?predicted.toUpperCase():predicted;
    }
    last=({' ':'공백','\b':'삭제','\n':'Enter'})[ch]||ch;
    flash(Array.from(document.querySelectorAll('#letters button,#edits button')).find(el=>el.value===ch));
    const ok=reviewing()?w.edit(ch.codePointAt(0)):dispatch(w.writeKey(ch.codePointAt(0)));
    if(!ok && reviewing())say(state(14)>=state(17)?'초안을 확정하거나 일부 지워주세요.':'입력할 자모를 확인하세요.');
    if(shift&&!auto){shift=false;keys()}
    render();return ok;
}
function trainSample(ch){
    if(paused || !band())return say('실행 중인 가상 뉴럴밴드가 필요합니다.');
    const index=basic.indexOf(ch);
    if(index<0)return say('기본 자모 24개를 사용할 수 있습니다.');
    wake();
    const guess=simulateEmg(index);
    last=guess<0?'누락':basic[guess];
    if(guess>=0)log('SYS','학습 모드 · '+last+' 모의 추론만 실행');
    render();
}
function gesture(i){
    if(!gate(1))return;
    last=names[i];flash($('gestureList').children[i]);
    const ok=dispatch(w.gesture(i,lag?250:0));
    if(!ok)log('ERR',last+' 처리 안 됨 · '+(lag?'250 ms 지연':!armed()?'전송 실패':'중복 또는 매핑 없음'));
    else log('SYS',last+' → '+actionNames[w.mapping(i,255)]);
    render();
}
function startDemo(){
    if(demo){stopDemo();log('SYS','시연 중지');render();return}
    const why=unavailable();
    if(why)return say(why);
    if(state(0)!==2)changeMode(2);
    if(!korean)language();
    if(shift){shift=false;keys()}
    wake();w.arm(1);demo={i:0,next:clock};
    log('SYS','한글 입력 시연 시작');
    $('demo').innerHTML=icon('stop')+'시연 중지';render();
}
function keys(){
    $('shift').setAttribute('aria-pressed',shift);
    $('letters').replaceChildren();
    const mode=reviewing()?w.languageMode():0;
    $('letters').dataset.mode=mode;
    $('letters').classList.toggle('english',!!mode);
    $('alphabetTitle').textContent=mode?'영문 키':'한글 자모';
    for(const ch of mode?"abcdefghijklmnopqrstuvwxyz-'":basic){
        const symbol=mode?(shift?ch.toUpperCase():ch):shift?({'ㄱ':'ㄲ','ㄷ':'ㄸ','ㅂ':'ㅃ','ㅅ':'ㅆ','ㅈ':'ㅉ','ㅏ':'ㅐ','ㅑ':'ㅒ','ㅓ':'ㅔ','ㅕ':'ㅖ'})[ch]||ch:ch;
        const b=document.createElement('button');b.textContent=b.value=symbol;
        if(Hangul.vowels.includes(ch))b.className='vowel';
        b.onclick=()=>write(symbol);$('letters').append(b);
    }
}
function gestures(){
    $('gestureList').replaceChildren();
    names.forEach((name,i)=>{
        const b=document.createElement('button');
        b.innerHTML=icon(['hand','hand','hand','hand','left','right','up','down','hand','hand','rotate','reset'][i])+name+'<small>'+actionNames[w.mapping(i,255)]+'</small>';
        b.onclick=()=>gesture(i);$('gestureList').append(b);
    });
}
// The ADC layout and artificial class pattern match the host lab (not physiological signals).
const adc=new Uint16Array(w.memory.buffer,w.samples(),8192);
let seed=1, signal=null;
function random(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/4294967296}
function simulateEmg(index){
    for(let t=0;t<1024;t++)for(let c=0;c<8;c++){
        const time=Math.floor(t/128)-3*Math.floor(index/8);
        const amp=c===index%8 && (time===0||time===1)?226:6;
        adc[8*t+c]=32768+Math.floor((amp*2+1)*random())-amp;
    }
    fileRows=null;replayInfo();signal=adc.slice();lastTime=clock;
    const start=performance.now(),prediction=w.infer(trialGap?31:-1);
    const duration=(performance.now()-start).toFixed(2);
    $('measurement').textContent='WASM '+duration+' ms';
    if(prediction<0){
        const problem=trialGap?'신호 누락':'활동 구간 또는 추론 결과 불확실';
        if(trialGap){lost++;trialGap=false}
        log('ERR',problem+' · 필기 구간 거부');say(problem+' · 입력을 건너뛰었습니다.');
    }else log('EMG','합성 신호  ·  '+basic[index]+' → '+basic[prediction]+'  ·  '+duration+' ms');
    return prediction;
}
let localModel=null, modelVersion=0, fileVersion=0;
function clearModel(){
    modelVersion++;
    localModel=null;
    w.bankClear();
    $('modelBank').hidden=true;
    if(fileRows) for(const row of fileRows) delete row.prediction;
    $('chooseModel').textContent='모델 열기';
    $('modelInfo').textContent='학습실 .g5m + .jsonl · 로컬 재생 전용';
}
function evaluateReplay(){
    if(!localModel)return;
    const info=$('modelInfo');
    const title=localModel.name+' · '+(localModel.mock?'합성':'실측');
    if(!fileRows){info.textContent=title+' · 세션을 여세요.';return}
    if(fileRows.some(row=>(row.kind==='mock')!==localModel.mock)){
        info.textContent=title+' · 출처 불일치로 평가 중단';return;
    }
    let correct=0, rejected=0;
    for(const row of fileRows){
        adc.set(row.data);
        const id=w.replayModel(Number(localModel.mock));
        row.prediction=id<0?'거부':basic[id];
        if(id<0)rejected++;
        else if(row.prediction===row.label)correct++;
    }
    adc.fill(0);
    info.textContent=title+' · 정답 '+correct+'/'+fileRows.length+' · 거부 '+rejected;
}
$('chooseSession').onclick=()=>$('load').click();
$('chooseModel').onclick=()=>{
    if(!localModel){$('modelFile').click();return}
    clearModel();wave();
};
function refreshBank(){
    stopDemo();w.arm(0);
    if(fileRows)for(const row of fileRows)delete row.prediction;
    const active=w.bankState(0);
    localModel=active<0?null:{name:(w.bankState(3)?'TCN':'CNN')+' · '+('AB'[active])+w.bankState(1),mock:!!w.bankState(4)};
    $('modelBank').hidden=!localModel;
    $('chooseModel').textContent=localModel?'모델 해제':'모델 열기';
    if(localModel)evaluateReplay();
    else {
        clearModel();
        $('modelInfo').textContent='정상 모델 없음 · 재생 중단';
    }
    render();wave();
}
function showBank(message=''){
    const active=w.bankState(0),damaged=w.bankState(2);
    const slot=i=>active===i?'사용 중':damaged&(1<<i)?'손상':w.bankState(1)>1?'이전 정상본':'비어 있음';
    show('모델 교체와 자동 복구',`
        <p id="bankMessage" role="status"></p>
        <div class="setting">저장 공간 A<b>${slot(0)}</b></div>
        <div class="setting">저장 공간 B<b>${slot(1)}</b></div>
        <p>같은 사용자의 같은 출처 .g5m 파일을 선택하세요. 교체와 재시작 시 입력이 잠기고 미전송 초안이 지워집니다.</p>
        <label class="setting">다음 저장 중 전원 차단 모의 시험<input id="bankCut" type="checkbox"></label>
        <button class="wide" id="bankReplace">다른 모델로 교체</button>
        <button class="wide" id="bankRestart">가상 재시작 후 검사</button>
        <button class="wide" id="bankDamage" ${slot(1-active)==='이전 정상본'?'':'disabled'}>현재 복사본 손상 후 이전 모델 복구 시험</button>
        <p>이 탭의 메모리에서만 시험합니다. 원본 파일은 그대로 유지되며 모델 해제 또는 새로고침 시 두 복사본이 사라집니다.</p>`);
    $('bankMessage').textContent=message||localModel.name+' 사용 중';
    $('bankReplace').onclick=()=>$('modelFile').click();
    const restart=damage=>{
        modelVersion++;
        const ok=w.bankRestart(damage);
        refreshBank();
        if(ok)showBank((damage?'이전 모델 복구 완료 · ':'재검사 완료 · ')+localModel.name);
        else $('modal').close();
    };
    $('bankRestart').onclick=()=>restart(0);
    $('bankDamage').onclick=()=>restart(1);
}
$('modelBank').onclick=()=>showBank();
$('modelFile').onchange=async e=>{
    const file=e.target.files[0]; e.target.value='';
    if(!file)return;
    const replacing=!!localModel;
    const cut=replacing && $('modal').open && $('bankCut')?.checked;
    const version=++modelVersion;
    try{
        if(file.size>w.modelCapacity() || file.size<8)throw Error();
        const bytes=new Uint8Array(await file.arrayBuffer());
        if(version!==modelVersion)return;
        new Uint8Array(w.memory.buffer,w.modelBuffer(),bytes.length).set(bytes);
        const result=w.bankInstall(bytes.length,Number(!!cut));
        if(!result)throw Error();
        refreshBank();
        if(replacing && $('modal').open && $('bankMessage') && localModel){
            const msg=result<0?'저장 중단 · 이전 모델 유지':result===2?'동일한 모델 유지':'교체 완료';
            showBank(msg+' · '+localModel.name);
        }
    }catch{
        if(version!==modelVersion)return;
        const msg=replacing?'형식 또는 출처 불일치 · 기존 모델 유지':'학습실에서 저장한 .g5m 모델을 선택하세요.';
        if($('modal').open && $('bankMessage'))$('bankMessage').textContent=msg;
        else say(msg);
    }
};
function replayInfo(){
    evaluateReplay();
    $('kind').textContent=fileRows?'파일 재생':'합성 EMG';
    $('replay').title=fileRows?'파일 재생 종료':'기록 파일 재생';
    $('replay').innerHTML=icon(fileRows?'stop':'folder');
    $('sourceInfo').textContent=fileRows?'재생 전용':'2,048 Hz';
}
async function readFile(file){
    if(!file)return;
    const version=++fileVersion;
    try{
        if(file.size>16*1024*1024)throw Error();
        const lines=(await file.text()).trim().split(/\r?\n/);
        if(version!==fileVersion)return;
        if(lines.length>256)throw Error();
        const windows=lines.map(line=>{
            const d=JSON.parse(line);
            if(d.schema!=='glass5ide.emg.1'||JSON.stringify(d.format)!=='[2048,8,16,16,0]'||
                !['recorded','mock'].includes(d.source)||typeof d.label!=='string'||d.label.length!==1||
                !basic.includes(d.label)||d.packets.length!==64)throw Error();
            const data=new Uint16Array(8192);
            d.packets.forEach(([seq,t,values],i)=>{
                if(!Number.isSafeInteger(seq)||!Number.isSafeInteger(t)||seq<0||t<0||
                    !Array.isArray(values)||values.length!==128||values.some(n=>!Number.isInteger(n)||n<0||n>65535))throw Error();
                if(i>0 && (seq!==d.packets[i-1][0]+1||Math.abs(t-d.packets[i-1][1]-7800)>800))throw Error();
                data.set(values,i*128);
            });
            return {data,label:d.label,kind:d.source};
        });
        stopDemo();w.arm(0);fileRows=windows; replayIndex=0;replayAt=clock+500;frozen=false;
        replayInfo();render();log('EMG','로컬 파형 재생 · '+windows.length+'구간 · HID 전송 없음');
    }catch{ say('호환되는 16 MB 이하의 연속 EMG JSONL 파일을 선택하세요.'); }
}
const colors=['#009d80','#337ede','#8952ce','#e07733','#008da4','#e75178','#6878d4','#308856'];
function wave(){
    const canvas=$('scope'), width=canvas.clientWidth, height=canvas.clientHeight;
    const ratio=window.devicePixelRatio||1;
    if(canvas.width!==Math.round(width*ratio)||canvas.height!==Math.round(height*ratio)){
        canvas.width=width*ratio;canvas.height=height*ratio;
    }
    const ctx=canvas.getContext('2d');
    ctx.setTransform(ratio,0,0,ratio,0,0);ctx.clearRect(0,0,width,height);
    const x0=50,x1=width-22,dy=(height-10)/shown;
    ctx.strokeStyle='#edf0f4';ctx.lineWidth=1;
    for(let j=0;j<=12;j++)ctx.fillStyle='#f0f2f4',ctx.fillRect(x0+(x1-x0)*j/12,4,1,height-8);
    const row=fileRows?.[replayIndex];
    const raw=row?.data || (band() && lastTime>=0 && clock-lastTime<900?signal:null);
    if(row)$('measurement').textContent=row.label+(row.prediction?' → '+row.prediction:'')+' · '+(replayIndex+1)+'/'+fileRows.length+' · '+(row.kind==='mock'?'합성':'기록');
    ctx.font='10px Menlo,monospace';
    for(let c=0;c<shown;c++){
        const y=5+dy*(c+.5);
        ctx.fillStyle=colors[c];ctx.fillText('CH'+(c+1),14,y+3);
        ctx.strokeStyle=colors[c];ctx.lineWidth=1.15;ctx.beginPath();
        let center=0,peak=0;
        if(raw){
            for(let i=c;i<raw.length;i+=8)center+=raw[i]/1024;
            for(let i=c;i<raw.length;i+=8)peak=Math.max(peak,Math.abs(raw[i]-center));
        }
        const points=raw?1024:Math.floor(x1-x0);
        for(let x=0;x<points;x++){
            const u=x+Math.floor(clock/15)+c*734;
            const hash=Math.sin(u*127.1)*43758.5453;
            const envelope=.19+.72*Math.pow(Math.max(0,Math.sin(u*.045+c*2)),6);
            const sample=raw?(raw[x*8+c]-center)/Math.max(peak,row?1:180):band()?(hash-Math.floor(hash)-.5)*2*envelope:0;
            ctx.lineTo(x0+(x1-x0)*x/(points-1),y-sample*dy*.48);
        }
        ctx.stroke();
    }
}
function display(){
    const lcd=$('lcd'),ctx=lcd.getContext('2d'),land=lcd.width>200;
    const W=lcd.width,H=lcd.height,m=state(0),on=armed();
    ctx.fillStyle='#081217';ctx.fillRect(0,0,W,H);
    if(!stickPower || state(10))return;
    function text(msg,x,y,color='#eff8f9',size=12,align='left',mono=false){
        ctx.textAlign=align;ctx.fillStyle=color;
        ctx.font='600 '+size+'px '+(mono?'Menlo,monospace':'-apple-system,system-ui,sans-serif');
        ctx.fillText(msg,x,y,W-16);
    }
    function led(x,ok,title){
        ctx.beginPath();ctx.arc(x,17,3,0,Math.PI*2);ctx.fillStyle=ok?'#5af5b6':'#ffae6d';ctx.fill();
        text(title,x+8,20,'#bfccd1',10,'left',true);
    }
    led(13,band(),'BAND');led(land?74:87,phone(),'HID');
    ctx.fillStyle='#203136';ctx.fillRect(10,30,W-20,1);
    text(modes[m]+' 모드',W/2,land?49:57,'#7bedd3',land?12:14,'center');
    let hero=last,sub=lastKey?'HID   '+lastKey:'';
    if(reviewing()){
        hero=$('draft').textContent.replaceAll('\n','↵').slice(-6);
        sub=['KO','EN','EN 1'][w.languageMode()]+' · '+(sending()?'남은 키 '+state(15):'초안');
    }
    if(m===0){hero='대기';sub='A 연결 · B 탐색'}
    if(m===1){hero=last||names[state(7)];sub=actionNames[w.mapping(state(7),255)]}
    if(m===3){hero=last||'모의 학습';sub='HID OFF'}
    if(m===4){hero='TX '+state(4);sub='ERR '+state(5)+'  LOST '+lost}
    if(m===5){hero=state(9)?actionNames[state(9)]:('ㅎㅏㄴㄱㅡㄹ'[state(8)]||'완료');sub=state(9)?'A SEND':state(8)+' / 6'}
    if(hero){
        text(hero,W/2,land?83:125,'#fff',hero.length===1?(land?32:49):18,'center');
        text(sub,W/2,land?99:151,'#aabec4',11,'center',true);
    }else{
        const cx=W/2,cy=land?74:100;
        ctx.save();ctx.translate(cx,cy);ctx.scale(land?.8:1,land?.8:1);
        ctx.strokeStyle='#dbfcf7';ctx.lineWidth=2.4;ctx.lineJoin='round';ctx.lineCap='round';
        ctx.stroke(new Path2D('M-9 7L10 -12Q12 -14 14 -12L16 -10Q18 -8 16 -6L-3 13L-11 15ZM6 -8L12 -2M-17 -5Q-11 -12 -6 -7T-4 -1M5 14H15'));
        ctx.restore();
        if(!land)text('자모 입력 대기',W/2,145,'#cfdbdf',12,'center');
    }
    if(!land){
        ctx.fillStyle=on?'#53eac5':'#499c92';
        for(let i=0;i<32;i++){
            const h=band()?2+Math.floor((.5+.5*Math.sin(i*.45+clock*.004))*Math.abs(Math.sin(i*3.9+clock*.008))*18):2;
            ctx.fillRect(13+3.45*i,174-h/2,2,h);
        }
    }
    ctx.fillStyle=on?'#0f403a':'#192a31';ctx.beginPath();ctx.roundRect(11,H-33,W-22,24,5);ctx.fill();
    text(on?'입력 ON   '+Math.ceil(state(6)/1000)+'s':'입력 잠금',W/2,H-17,on?'#78fbd5':'#a0b8c4',11,'center');
}
function render(){
    document.body.classList.toggle('armed',armed());
    document.body.classList.toggle('paused',paused);
    $('runtime').textContent=paused?'일시 정지':'실행 중';
    $('pause').innerHTML=icon(paused?'play':'pause');
    $('pause').title=paused?'시뮬레이션 재개':'일시 정지';
    $('freeze').innerHTML=icon(frozen?'play':'pause');
    $('freeze').title=frozen?'파형 재개':'파형 멈춤';
    for(const [id,connected,desc] of [['phone',phone(),phone()?'연결됨':'연결 해제'],['band',band(),stages[state(3)]]]){
        $(id).setAttribute('aria-checked',connected);
        $(id).firstElementChild.textContent=desc;
        $(id).disabled=paused;
    }
    $('stickPower').textContent=stickPower+'%';
    $('bandLevel').lastElementChild.textContent=bandPower+'%';
    $('bandLevel').classList.toggle('low',bandPower<20);
    $('stickPower').parentElement.classList.toggle('low',stickPower<20);
    $('band').title='뉴럴밴드 배터리 '+bandPower+'%';
    $('mode').value=$('mode').options[state(0)].value;
    $('mode').disabled=paused;
    $('writingPane').hidden=pane!==2;
    $('gesturePane').hidden=pane!==1;
    $('writing').setAttribute('aria-pressed',pane===2);
    $('gestures').setAttribute('aria-pressed',pane===1);
    $('arm').classList.toggle('stop',armed());
    $('arm').innerHTML=icon(armed()?'stop':'power')+(armed()?'입력 중지':'입력 활성화');
    $('shift').disabled=$('demo').disabled=state(0)===3||paused;
    $('editMap').disabled=$('erase').disabled=$('lang').disabled=paused;
    $('arm').disabled=paused||![1,2,5].includes(state(0));
    $('hint').textContent=paused?'상단 재생 버튼으로 다시 시작하세요.':state(0)===5?'A를 길게 눌러 켜고 짧게 눌러 전송하세요.':
        state(0)===3?'기본 자모를 눌러 모의 추론만 실행합니다.':![1,2].includes(state(0))?'이 모드에서는 HID 입력이 차단됩니다.':unavailable()||
        (demo?'시연 중 · 합성 신호로 자모를 입력합니다.':armed()?'B 버튼으로 입력을 즉시 중지할 수 있습니다.':'입력을 활성화하거나 시연을 시작하세요.');
    renderDraft();
    $('lost').textContent='누락 '+lost;
    $('cursor').style.visibility=phone()?'visible':'hidden';
    display();
}
function doButton(side,held){
    if(paused || !stickPower)return;
    if(wake()){render();return}
    const m=state(0), was=armed();
    if(demo && !side)return;
    if(demo)stopDemo();
    const key=side?'B':'A';
    log('SYS',key+' 버튼 · '+(held?'길게':'짧게'));
    if(was && side){ w.arm(0);log('SYS','긴급 입력 중지'); }
    else if(m===0 && held && side && !bandPower)say('밴드 배터리를 충전하세요.');
    else{
        const ok=dispatch(w.button(side,held));
        if(m!==state(0)){last=lastKey='';if([1,2].includes(state(0)))pane=state(0);log('SYS',modes[state(0)]+' 모드')}
        else if(m===1){
            last='';gestures();
            if(side)say('현재 매핑을 세션에 저장했습니다.');
            else say(names[state(7)]+' → '+actionNames[w.mapping(state(7),255)]);
        }else if(m===0&&held)log('BLE',side?'모의 밴드 탐색 및 연결':'모의 HID 연결');
        else if(!ok)say(m===5?'가상 iPhone 연결 후 A를 길게 눌러 활성화하세요.':'B로 모드를 변경하세요. 필기 입력은 자모판을 사용하세요.');
    }
    render();
}
function bindButton(el,side){
    let timer, active=false, fired=false;
    const actual=$(side?'btnB':'btnA');
    const call=$(side?'callB':'callA');
    const start=()=>{
        if(active||paused)return;
        active=true; fired=false;
        actual.classList.add('pressed');call.classList.add('pressed');
        if(state(10)||side&&armed()){doButton(side,false);fired=true;return}
        timer=setTimeout(()=>{if(active){doButton(side,true);fired=true}},900);
    };
    function end(cancel=false){
        clearTimeout(timer);
        actual.classList.remove('pressed');call.classList.remove('pressed');
        if(active&&!fired&&!cancel)doButton(side,false);
        active=false;
    }
    el.onpointerdown=e=>{if(e.button!==0)return;el.setPointerCapture(e.pointerId);start()};
    el.onpointerup=()=>end();el.onpointercancel=el.onlostpointercapture=()=>end(true);
    el.oncontextmenu=e=>e.preventDefault();
    el.onkeydown=e=>{if(['Enter',' '].includes(e.key)){e.preventDefault();if(!e.repeat)start()}};
    el.onkeyup=e=>{if(['Enter',' '].includes(e.key)){e.preventDefault();end()}};
    el.onblur=()=>end(true);
    el.onclick=e=>{if(!e.detail&&!active)doButton(side,false)};
}
function show(title,html){
    $('title').textContent=title;
    $('content').innerHTML=html;
    $('modal').showModal();
}
function battery(){
    if(!stickPower||!bandPower){
        stopDemo();w.link(0,0);
        if(!stickPower)w.link(1,0);
    }
    render();
}
function settings(){
    show('시뮬레이션 설정',`
    <label class="setting">StickS3 배터리<input type="range" id="stick" min="0" max="100" value="${stickPower}"><output>${stickPower}%</output></label>
    <label class="setting">밴드 배터리<input type="range" id="cell" min="0" max="100" value="${bandPower}"><output>${bandPower}%</output></label>
    <label class="setting">가속 방전 · 10초에 1%<input type="checkbox" id="drain"></label>
    <label class="setting">30초 유휴 시 화면 끄기<input type="checkbox" id="sleep"></label>
    <hr>
    <label class="setting">다음 필기 패킷 1개 누락<input type="checkbox" id="gap"></label>
    <label class="setting">제스처 250 ms 지연<input type="checkbox" id="lag"></label>
    <label class="setting">다음 HID 전송 실패<input type="checkbox" id="failure"></label>
    <p>현재 세션 · DataX 프레임 ${state(12)}개 · EMG 순번 누락 구간 ${state(13)}개</p>
    <button class="wide" id="bleLoad">BLE 동시 연결 부하 시험</button>
    <button class="wide" id="reject">밴드 구독 거절 시험</button>
    <label class="setting">재연결 실패 횟수<select id="misses">
    <option value="0">첫 시도에 복구</option><option value="2">2회 실패 후 복구</option>
    <option value="5">5회 실패 후 차단</option></select></label>
    <button class="wide" id="drop">밴드 일시 끊김 시험</button>
    <p>1·2·4·8·16초 간격으로 다시 시도합니다. 연결이 30초 유지되면 횟수가 초기화됩니다. 복구 후 입력은 직접 켜세요.</p>`);
    for(const [id,on] of [['drain',drain],['sleep',sleeping],['gap',trialGap],['lag',lag],['failure',failure]])$(id).checked=on;
    $('drain').onchange=e=>{drain=e.target.checked;lastDrain=clock};
    $('sleep').onchange=e=>{sleeping=e.target.checked;wake()};
    $('gap').onchange=e=>trialGap=e.target.checked;
    $('lag').onchange=e=>lag=e.target.checked;
    $('failure').onchange=e=>{failure=e.target.checked;w.failNext(failure)};
    for(const id of ['stick','cell'])$(id).oninput=e=>{
        const n=+e.target.value;
        if(id==='stick')stickPower=n;else bandPower=n;
        e.target.nextElementSibling.textContent=n+'%';battery();
        $('reject').disabled=$('drop').disabled=!band()||paused;
    };
    $('reject').disabled=$('drop').disabled=!band()||paused;
    $('bleLoad').onclick=openBleLoad;
    $('reject').onclick=()=>{
        $('modal').close();stopDemo();w.rejectSubscription();
        log('ERR','밴드 구독 거절 · 입력 잠금 · 밴드 스위치로 다시 연결하세요');render();
    };
    $('drop').onclick=()=>{
        $('modal').close();stopDemo();w.drop(+$('misses').value);showRecovery();
    };
}
function editMap(){
    show('제스처 매핑',names.map((name,i)=>'<label class="setting">'+name+'<select>'+actionNames.map((a,j)=>'<option '+(w.mapping(i,255)===j?'selected':'')+'>'+a+'</option>').join('')+'</select></label>').join('')+
        '<button id="saveMap" class="wide">이 세션에 저장</button><p>새로고침이나 초기화 시 기본값으로 돌아갑니다.</p>');
    $('saveMap').onclick=()=>{
        document.querySelectorAll('#content select').forEach((s,i)=>w.mapping(i,s.selectedIndex));
        w.arm(0);w.button(1,1);gestures();log('SYS','제스처 매핑 저장 · 입력 잠금');
        $('modal').close();render();
    };
}
function reset(){
    clearModel();fileVersion++;adc.fill(0);w.reset();clock=0;wall=performance.now();lastTime=-1;lastFrame=0;seed=1;
    $('review').checked=false;
    $('switchMethod').value='1';
    paused=sleeping=shift=frozen=trialGap=lag=failure=drain=false;
    last=lastKey='';stickPower=86;bandPower=92;pane=2;fileRows=signal=null;
    shown=8;lost=caret=0;note=[];korean=true;pointer=[70,102];volume=50;playing=false;
    logs=[];$('filter').value='';$('toast').hidden=true;$('media').hidden=true;$('pointer').style.display='none';
    $('channels').textContent='8 CH';$('measurement').textContent='500 ms / 구간';
    $('date').textContent=new Date().toLocaleDateString('ko-KR',{year:'numeric',month:'long',day:'numeric'});
    if($('lcd').width!==135)rotate();
    stopDemo();keys();gestures();keyboard();drawNote();replayInfo();render();wave();
    log('SYS','StickS3 시작 · WebAssembly');
    log('BLE','뉴럴밴드 연결 완료');
    log('BLE','가상 iPhone HID 연결 완료');
    log('EMG','8채널 합성 신호 준비 완료');
    log('SYS','필기 모드 · 입력 잠금');
}
function rotate(){
    const horizontal=document.querySelector('.unit').classList.toggle('rotated');
    $('lcd').width=horizontal?240:135;$('lcd').height=horizontal?135:240;
    display();
}
function pause(){
    paused=!paused;wall=performance.now();
    if(paused){stopDemo();w.arm(0)}
    log('SYS',paused?'시뮬레이션 정지 · 입력 잠금':'시뮬레이션 재개');render();
}
$('modal').onclick=e=>{const r=$('modal').getBoundingClientRect();if(e.target===$('modal') && (e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom))$('modal').close()};
$('close').onclick=()=>$('modal').close();
$('reset').onclick=()=>{
    show('시뮬레이터 초기화','<p>메모, 매핑, 이벤트 로그와 모든 가상 설정을 초기 상태로 돌립니다.</p><button id="confirmReset" class="wide">초기화</button>');
    $('confirmReset').onclick=()=>{$('modal').close();reset()};
};
$('settings').onclick=settings;$('editMap').onclick=editMap;
$('help').onclick=()=>show('사용 방법',`
<p><b>한글 입력</b><br>‘한글’ 입력 시연을 누르거나 입력을 활성화한 뒤 ㅎ ㅏ ㄴ ㄱ ㅡ ㄹ을 선택하세요. 기본 24자는 합성 신호를 INT8 모델에 통과시킵니다. Shift와 편집 키는 키 변환만 시험합니다.</p>
<p><b>확인 후 전송</b><br>초안에서 삭제는 마지막 입력을, 한 글자 삭제는 마지막 음절을 지웁니다. 음절 구분은 공백 없이 새 음절을 시작합니다. 확정 전송을 누르면 두벌식 키를 차례로 보냅니다. 잠그면 초안과 남은 키가 사라집니다.</p>
<p><b>버튼 조작</b><br>B를 누르면 모드가 바뀌고 입력 중에는 즉시 잠깁니다. 길게 누르기는 0.9초입니다. 대기에서 A를 길게 누르면 가상 iPhone, B는 밴드를 연결합니다. 키 시험에서 A를 길게 누른 뒤 짧게 6번 눌러 한글을 입력합니다. 잠긴 상태에서 B를 길게 눌러 다른 동작을 고릅니다.</p>
<p><b>제스처</b><br>매핑 설정에서 동작을 바꿀 수 있습니다. A로 선택, 길게 A로 동작 변경, 길게 B로 세션 내 저장도 가능합니다. 가상 마우스와 미디어는 화면에만 표시됩니다.</p>
<p><b>신호와 오류</b><br>상단 설정에서 누락과 재연결을 시험하세요. 폴더 버튼으로 MyoGlyph JSONL 파일을 재생합니다. 구간당 500 ms, 최대 256구간입니다. 미리 보기 전용으로, 새 합성 필기를 입력하면 파일 재생을 종료합니다.</p>
<p>기본 LCD는 세로이고 회전 버튼으로 펌웨어의 가로 해상도를 볼 수 있습니다. 실제 무선 통신과 iOS를 모사한 화면입니다. 로그에는 키 코드가 포함되므로 내보내기 전에 확인하세요.</p>`);
$('arm').onclick=toggleInput;$('pause').onclick=pause;$('demo').onclick=startDemo;
$('mode').onchange=e=>choose(e.target.selectedIndex);
$('writing').onclick=()=>choose(2);$('gestures').onclick=()=>choose(1);
$('band').onclick=()=>toggleLink(0);$('phone').onclick=()=>toggleLink(1);
$('lang').onclick=()=>{if(!demo){language();render()}};
[...$('languages').children].forEach((b,i)=>b.onclick=()=>{
    if(gate(2)&&!sending()&&w.chooseLanguage(i)){shift=false;keys();render()}
});
const englishLabels="abcdefghijklmnopqrstuvwxyz0123456789.,?!-_@/:'";
for(const ch of '_@/:'){
    const b=document.createElement('button');
    b.textContent=ch;b.onclick=()=>write(ch);$('englishMarks').append(b);
}
for(const ch of '1234567890'){
    const b=document.createElement('button');
    b.textContent=ch;b.onclick=()=>write(ch);$('numbers').append(b);
}
$('syncOK').onclick=()=>{
    if(!w.observeLayout(korean?1:2))say('입력기를 확인한 후 다시 누르세요.');
    render();
};
$('erase').onclick=()=>{stopDemo();note=[];caret=0;last=lastKey='';drawNote();render();log('SYS','가상 메모 비움')};
$('rotate').onclick=rotate;$('lcd').onclick=()=>{wake();display()};
$('review').onchange=()=>{
    if(!reviewing()&&armed())w.chooseLanguage(0);
    last=lastKey='';render()
};
$('commit').onclick=confirmDraft;
$('cancelDraft').onclick=()=>{
    const busy=sending();
    w.cancelDraft();last=lastKey='';
    log('SYS',busy?'남은 키 전송 취소 · 전송된 키는 유지':'초안 취소');render();
};
$('eraseGlyph').onclick=()=>{if(gate(2)){w.eraseGlyph();render()}};
for(const b of $('punctuation').children)b.onclick=()=>write(b.value||b.textContent);
$('shift').onclick=()=>{shift=!shift;keys()};
[...$('edits').children].forEach((b,i)=>{b.value=[' ','\b','\n'][i];b.onclick=()=>write(b.value)});
for(const id of ['btnA','btnB','callA','callB'])bindButton($(id),Number(id.endsWith('B')));
$('filter').onchange=renderLog;
$('clear').onclick=()=>{logs=[];renderLog()};
$('download').onclick=()=>{
    const a=document.createElement('a');a.download='stick-events.txt';
    a.href=URL.createObjectURL(new Blob([logs.slice().reverse().map(r=>r.time+' '+r.type+' '+r.message).join('\n')],{type:'text/plain'}));
    a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
};
$('freeze').onclick=()=>{frozen=!frozen;replayAt=clock+500;render()};
$('channels').onclick=()=>{shown=shown===8?4:8;$('channels').textContent=shown+' CH';wave()};
$('replay').onclick=()=>{
    if(!fileRows){$('load').click();return}
    fileRows=signal=null;$('measurement').textContent='500 ms / 구간';replayInfo();wave();
};
$('load').onchange=e=>{readFile(e.target.files[0]);e.target.value=''};
function showRecovery(){
    if(state(3)===6)log('BLE',`입력 잠금 · ${state(18)}/5차 재시도까지 ${Math.ceil(state(19)/1000)}초`);
    else if(state(3)===7)log('ERR','재연결 중단 · 밴드 스위치로 다시 연결하세요');
    else if(band())log('BLE','모의 밴드 재연결 · 입력 잠금');
    render();
}
function frame(time){
    if(!paused){
        clock+=Math.max(0,time-wall);
        const before=state(3),attempt=state(18),stalls=state(20),was=armed();
        w.tick(clock,!sleeping||!!demo);
        if(before!==state(3)||(state(3)===6 && attempt!==state(18)))showRecovery();
        if(was&&!armed()){stopDemo();log('SYS',stalls!==state(20)?'전송 지연 · 남은 입력 취소':'30초 경과 · 입력 잠금');render()}
        if(sending()){
            const beforeWait=w.waitingFor();
            // Only the simulated host exposes its selected keyboard directly.
            if(beforeWait && $('switchMethod').value!=='0' && w.observeLayout(korean?1:2))render();
            const sent=w.advance();
            if(sent||!sending()||beforeWait!==w.waitingFor()){
                dispatch(sent);
                if(sent&&!sending())log('SYS','초안 전송 완료');
                render();
            }
        }
        if(drain&&clock-lastDrain>=10000){
            lastDrain=clock;stickPower=Math.max(0,stickPower-1);bandPower=Math.max(0,bandPower-1);battery();
        }
        if(demo&&clock>=demo.next){
            if(demo.i===6){stopDemo();log('SYS','한글 시연 완료 · 입력 잠금');render()}
            else{
                demo.next=clock+450;
                if(!write('ㅎㅏㄴㄱㅡㄹ'[demo.i++],true)){stopDemo();render()}
            }
        }
        if(time-lastFrame>=50){
            if(!frozen){
                if(fileRows&&clock>=replayAt){replayIndex=(replayIndex+1)%fileRows.length;replayAt=clock+500}
                wave();
            }
            display();lastFrame=time;
        }
    }
    wall=time;requestAnimationFrame(frame);
}
window.addEventListener('resize',wave);
reset();requestAnimationFrame(frame);
