// Input and candidate text travel as bounded UTF-32 buffers. Only the C++
// controller can replace a draft. There is no HID call in the review flow.
function proofInput(value){
    const chars=Array.from(value,c=>c.codePointAt(0));
    if(chars.length>96)return 97;
    new Uint32Array(w.memory.buffer,w.proofBuffer(),97).set(chars);
    return chars.length;
}
function proofChoice(index){
    const why=w.proofRead(index);
    if(why<0)return null;
    const row=new Uint32Array(w.memory.buffer,w.proofBuffer(),97);
    const text=String.fromCodePoint(...row.subarray(0,row.indexOf(0)));
    const labels=['자모 교정','띄어쓰기','문맥','개인 표현','인식 2순위','문장 교정','조사·어미','음절 경계'];
    return {text,reason:labels.filter((_,i)=>why&(1<<i)).join(' · ')};
}
function localWords(){
    w.proofReset();
    const words=[...new Set($('myWords').value.normalize('NFC').split(/\s+/).filter(Boolean))];
    return words.length<=12 && words.every(word=>w.proofWord(proofInput(word),0));
}
function proofResults(mode,typed=''){
    const count=w.proofRun(mode,proofInput(typed));
    if(count<0)return false;
    const original=proofChoice(-1).text;
    const group=$('wordOptions');
    group.replaceChildren();
    const options=[];
    const select=index=>{
        for(const item of options)item.button.setAttribute('aria-pressed',item.index===index);
        const value=options.find(o=>o.index===index).text;
        $('wordResult').textContent=value;
        $('takeWord').disabled=mode===2 && index<0;
        if($('preferWord'))$('preferWord').disabled=index<0;
        if($('rememberPhrase')){
            const remember=$('rememberPhrase');
            remember.disabled=!/[가-힣] [가-힣]/u.test(value);
            remember.onclick=()=>{
                const added=w.proofRemember(index);
                remember.disabled=true;
                $('strokeStats').textContent=added?'연결 '+added+'개를 기억했습니다. 이 창에서 붙여 쓴 표현도 검사해 보세요.':
                    '새로 기억할 연결이 없습니다. 낯선 단어는 내 교정 단어에 등록하세요.';
            };
        }
        $('takeWord').onclick=()=>{
            if(paused || sending() || demo || !w.proofApply(index)){
                $('strokeStats').textContent=mode===2?'초안이 변경됐거나 잠겼습니다. 다시 확인하세요.':
                    '필기 입력을 활성화하고 초안을 비운 뒤 다시 시도하세요. 두벌식 96키까지 가능합니다.';
                render();return;
            }
            $('review').checked=true;
            render();
            $('modal').close();
        };
    };
    for(let i=-1;i<count;i++){
        const {text,reason}=proofChoice(i);
        const button=document.createElement('button');
        const title=document.createElement('span'),hint=document.createElement('small');
        // All suggested edits preserve syllable count. Compare without spaces.
        const plain=original.replaceAll(' ','');
        let offset=0;
        for(const ch of text){
            if(ch===' ' || plain[offset++]===ch){title.append(ch);continue}
            const mark=document.createElement('mark');
            mark.textContent=ch;title.append(mark);
        }
        hint.textContent=i<0?'원문 유지':reason;
        button.append(title,hint);
        button.onclick=()=>select(i);
        options.push({index:i,button,text});
        if(count)group.append(button);
    }
    select(-1);
    if(mode!==1)$('strokeStats').textContent=count?'후보 '+count+'개 · 선택 후 초안에 적용하세요.':'추천할 변경이 없습니다.';
    if($('preferWord'))$('preferWord').onclick=()=>{
        const tokens=s=>s.match(/[가-힣]+/gu)||[];
        const before=tokens(original);
        for(const word of tokens($('wordResult').textContent))
            if(!before.includes(word))w.proofWord(proofInput(word),1);
        $('preferWord').disabled=true;
        $('strokeStats').textContent='이 창에서 다음 검사부터 선택한 단어를 우선합니다.';
    };
    return true;
}
function openProof(fromDraft){
    if(sending()||demo)return say('현재 전송을 마친 뒤 실행하세요.');
    if(fromDraft && (!reviewing()||!armed()||!state(14)))return;
    show('한글 문맥 교정',`
    <div id="proofLab">
      <p>여러 어절의 오인식과 띄어쓰기를 함께 검사합니다. 바뀐 글자는 노란색으로 표시합니다.</p>
      <div id="sampleArea" ${fromDraft?'hidden':''}>
        <label for="proofText">검사할 문장</label>
        <input id="proofText" autocomplete="off" maxlength="96" value="오늘날씨가좋다">
        <div id="examples"></div>
      </div>
      <details><summary>내 교정 단어</summary>
        <input id="myWords" maxlength="107" autocomplete="off" aria-label="내 교정 단어" placeholder="공백으로 구분 · 이 창에서만 사용">
      </details>
      <button id="checkProof" class="wide">문맥 검사</button>
      <div id="wordOptions" aria-label="원문 및 교정 후보"></div>
      <div class="proofReview">
        <div class="line"><strong>선택한 문장</strong><button id="preferWord" class="bare" disabled>이 창에서 선택 기억</button></div>
        <output id="wordResult" aria-live="polite"></output>
        <button id="rememberPhrase" class="bare" disabled>이 창에서 단어 연결 기억</button>
        <span id="strokeStats" role="status"></span>
      </div>
      <button class="wide" id="takeWord">${fromDraft?'초안에 적용':'확인용 초안으로 가져오기'}</button>
      <small>가상 iPhone에는 ‘확정 전송’을 눌러야 입력됩니다.</small>
    </div>`);
    const invalidate=()=>{
        $('wordOptions').replaceChildren();
        $('wordResult').textContent='—';
        $('takeWord').disabled=$('preferWord').disabled=$('rememberPhrase').disabled=true;
        $('strokeStats').textContent='문맥 검사를 눌러 확인하세요.';
    };
    let dictionary='';
    function check(){
        invalidate();
        if(dictionary!==$('myWords').value){
            dictionary=null;
            if(!localWords()){
                $('strokeStats').textContent='한 단어에 한글 1~8자, 최대 12개까지 등록하세요.';return;
            }
            dictionary=$('myWords').value;
        }
        const text=$('proofText').value.normalize('NFC');
        if(!fromDraft && (!text.trim()||/[^가-힣 .,!?]/u.test(text))){
            $('strokeStats').textContent='완성된 한글, 공백, 마침표, 쉼표, 물음표, 느낌표를 사용할 수 있습니다.';return;
        }
        if(!proofResults(fromDraft?2:0,text))$('strokeStats').textContent='검사할 초안이 없습니다.';
    }
    for(const sample of ['오눌 날씨가 졸아요!','내일 학교 에 갈께요.','오늘날씨가좋다','남은 시잔','전통 시잔','안녕하새요','한근입력']){
        const button=document.createElement('button');
        button.textContent=sample;
        button.onclick=()=>{$('proofText').value=sample;check()};
        $('examples').append(button);
    }
    $('proofLab').oninput=invalidate;
    $('proofText').onkeydown=e=>{if(e.key==='Enter' && !e.isComposing)check()};
    $('checkProof').onclick=check;
    w.proofReset();
    check();
}
$('modal').addEventListener('close',()=>{
    if(!$('modal').open && ($('proofLab')||$('strokeLab'))){
        w.proofReset();
        $('content').replaceChildren();
    }
});
$('correct').onclick=()=>openProof(false);
$('correctDraft').onclick=()=>openProof(true);
