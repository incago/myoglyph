function decompose(text){
    const keys=[];
    for(const ch of text){
        if(ch===' '){keys.push(' ');continue}
        const cp=ch.codePointAt(0);
        if(!w.strokeKeys(cp,0))return null;
        for(let offset=0;offset<=6;offset+=6){
            let code=w.strokeKeys(cp,offset);
            while(code){keys.push(basic[(code&31)-1]);code>>>=5}
        }
    }
    return keys;
}
function runStrokes(seed){
    $('feedback').replaceChildren();
    $('wordOptions').replaceChildren();
    $('takeWord').disabled=true;
    $('wordResult').textContent='—';
    $('strokeStats').textContent='';
    $('strokePlot').replaceChildren();
    $('sharedInfo').textContent='';
    $('strokeList').replaceChildren();
    const phrase=$('phrase').value.trim().normalize('NFC');
    const keys=decompose(phrase);
    const problem=msg=>{$('strokeStats').textContent=msg};
    if(!keys||!keys.length||keys.length>48)return problem('기본 자모 24개와 공백으로 구성된 문구를 자모 48개 이내로 입력하세요.');
    const fixedDuration=Number($('pace').value), fault=Number($('strokeFault').value);
    const samples=[],segments=[];
    const count=keys.filter(ch=>ch!==' ').length;
    let issue='',source=0;
    const mode=$('strokeMode').value;
    const shape=Number($('strokeShape').value);
    const firstSeed=Number.isInteger(seed)?seed:(shape>=5?813:113);
    let pendingSpaces=0;
    const delayed=['adaptive','learned','shared'].includes(mode);
    const pause=mode==='joined'||delayed?0:Number($('strokePause').value);
    const durations=[33,78,49,67,44,83];
    const lengthAt=i=>fixedDuration||durations[i%durations.length];
    let packets=80+40+(count-1)*pause;
    for(let i=0;i<count;i++)packets+=lengthAt(i);
    if(packets>=30*128)return problem('가상 입력 시간이 30초에 이릅니다. 휴식이나 동작 길이를 줄이거나 문장을 나눠 주세요.');
    if(!w.strokeBegin({standard:0,rapid:1,joined:2,adaptive:3,learned:4,shared:5}[mode],Number($('liveTempo').checked)))return problem('연속 필기 초기화 실패');
    function step(id,pos,n,error=0){
        const ptr=w.strokeStep(id,pos,n,firstSeed+source,error,shape);
        if(!ptr){issue='입력 잠금';return}
        const [ratio,event,prediction,gap,start,end,active,learnedEdge,delay,original]=new Float32Array(w.memory.buffer,ptr,10);
        samples.push(ratio);
        if(event===3){
            const record=Array.from(new Float32Array(w.memory.buffer,ptr+40,66));
            segments.push({record,start,end,gap,learnedEdge,delay,original,ch:basic[prediction]||'거부'});
            while(pendingSpaces && prediction>=0){
                if(!w.strokeSpace()){issue='공백 입력 실패';break}
                pendingSpaces--;
            }
            if(prediction<0)issue='점수 차이가 부족합니다.';
        }
        if(!active && (mode==='learned'||mode==='shared') && (event===9 || event===5)){
            issue='자모 경계가 불분명합니다. 자모 사이에 짧게 쉬고 빠른 필기 모드로 재시도하세요.';
            return;
        }
        if(!active)issue=({5:'동작이 너무 깁니다. 자모 사이 휴식을 늘려 보세요.',
            6:'패킷 누락',7:'채널 포화',8:'채널 고정',9:'경계가 불분명합니다. 합성 신호와 검출 방식을 확인하세요.',4:'동작이 너무 짧습니다.'})[event]||'신호 오류';
    }
    for(let i=0;i<80;i++)step(24,0,0);
    for(const ch of keys){
        if(issue)break;
        if(ch===' '){
            // Delayed decisions must commit the previous jamo before its space.
            if(delayed && segments.length<source)pendingSpaces++;
            else if(!w.strokeSpace())issue='공백 입력 실패';
            continue;
        }
        const duration=lengthAt(source);
        let id=basic.indexOf(ch);
        // Corrupt only the signal generator. The classifier never sees the prompt.
        if(fault===3 && source===count-1)id=id===1?5:1;
        for(let i=0;i<duration&&!issue;i++)
            step(id,i,duration,source===0&&i===12&&fault<3?fault:0);
        // Drain the final segment even when the simulated pen never pauses.
        const rest=source+1===count?40:pause;
        for(let i=0;i<rest&&!issue;i++)step(24,0,0);
        source++;
    }
    const span=samples.length*1000/128;
    const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
    svg.setAttribute('viewBox','0 0 600 104');
    svg.setAttribute('aria-label','휴식 대비 근전도 세기와 검출된 구간');
    const path=samples.map((v,i)=>(i?'L':'M')+(i*600/samples.length).toFixed(2)+' '+(98-Math.min(v*2.1,75)).toFixed(2)).join('');
    // Numeric coordinates and symbols below come only from the fixed WASM ABI.
    svg.innerHTML=segments.map(({start,end,ch,delay})=>
        '<rect y="1" height="102" rx="3" x="'+start*600/span+'" width="'+(end-start)*600/span+'" fill="'+(delay?'#ffe3a4':'#d1f3e7')+'"/>'+
        '<text text-anchor="middle" y="17" x="'+(start+end)*300/span+'">'+ch+'</text>').join('')+
        '<path d="'+path+'" fill="none" stroke="#00775f" stroke-width="1.8"/>';
    $('strokePlot').append(svg);
    for(const s of segments){
        const cell=document.createElement('span');
        cell.textContent=s.ch+'  ·  '+Math.round(s.end-s.start)+' ms  ·  '+s.gap+'%'+(s.delay?' · 경계 추정':s.learnedEdge?' · AI 경계':'');
        if(s.original>=0)cell.textContent=basic[s.original]+' → '+s.ch+' · 개인화'+(s.delay?' · 경계 추정':'');
        if(s.delay)cell.className='sharedEdge';
        $('strokeList').append(cell);
    }
    const estimates=segments.filter(s=>s.delay);
    $('sharedInfo').textContent=estimates.length
        ?'주황색 '+estimates.length+'곳은 다음 동작을 관찰한 뒤 경계를 추정했습니다. 추정 위치에서 판정까지 평균 '+Math.round(estimates.reduce((a,s)=>a+s.delay,0)*1000/128/estimates.length)+' ms입니다.':'';
    if(issue || segments.length!==source)return problem((issue||'구간 수 불일치')+' · 초안으로 가져오지 않습니다.');
    if(!fault && !$('liveTempo').checked && !estimates.length)
        offerFeedback(segments,keys.filter(ch=>ch!==' '));
    if(!localWords())return problem('내 교정 단어는 한글 1~8자, 최대 12개까지 입력하세요.');
    if(!proofResults(1))return problem('인식 결과를 다시 확인하세요.');
    const tempo=$('liveTempo').checked?' · 동작 시간 '+(w.durationScale()/10).toFixed(1)+'%':'';
    $('strokeStats').textContent=segments.length+'구간  ·  '+(span/1000).toFixed(2)+'초  ·  자동 전송 없음'+tempo;
}
$('continuous').onclick=()=>{
    if(sending()||demo)return say('현재 전송을 마친 뒤 실행하세요.');
    show('연속 필기 실험',`
    <details id="habitPanel">
      <summary>개인화 프로필 · <span id="habitState">기본 모델</span></summary>
      <p>Mac 학습실에서 만든 합성 G5P 파일만 사용합니다. 이 창을 닫으면 해제됩니다.</p>
      <button id="habitDemo">빠른 필기 예제 적용</button>
      <button id="habitOff">해제</button>
      <label>수집 별칭 <input id="habitAlias" maxlength="40" autocomplete="off" placeholder="demo-fast"></label>
      <label>프로필 <input type="file" id="habitFile" accept=".g5p"></label>
      <button id="habitApply">파일 적용</button>
      <p id="habitResult" role="status"></p>
      <div id="liveLab" hidden>
        <label><input type="checkbox" id="liveTempo"> 아래 문구에 실시간 속도 적응 사용</label>
        <small>재생할 때마다 학습한 속도에서 시작합니다. 프로필 파일은 바뀌지 않습니다.</small>
        <h4>착용 위치 자동 재보정 실험</h4>
        <p>가상으로 ‘한글’을 두 번 쓴 뒤 별도 48자모를 비교합니다. 위치 이동은 이 실험에만 적용됩니다.</p>
        <div class="liveControls">
          <label>채널 이동 <select id="liveShift">
            <option value="-8">−1</option><option value="-4">−0.5</option><option value="0">없음</option>
            <option value="4" selected>+0.5</option><option value="8">+1</option>
          </select></label>
          <label>동작 시간 <select id="liveRate">
            <option value="75">75%</option><option value="100">100%</option><option value="150" selected>150%</option>
          </select></label>
        </div>
        <label><input id="liveConflict" type="checkbox"> 두 번째 기준 동작 중 밴드 이동</label>
        <div id="liveScores" role="status"></div>
        <p id="liveReport"></p>
      </div>
    </details>
    <div id="strokeLab">
      <p>문구를 합성 근전도 신호로 바꿉니다. TCN은 가상 밴드에서 받은 신호만 보고 자모를 판정합니다.</p>
      <div class="analysisControls">
        <label>합성할 문구<input id="phrase" value="한글" maxlength="48"></label>
        <label>동작 길이<select id="pace"><option value="32">250 ms</option><option value="55" selected>430 ms</option><option value="82">641 ms</option><option value="0">자모마다 변경</option></select></label>
        <label>시험 조건<select id="strokeFault"><option value="0">기본</option><option value="1">패킷 누락</option><option value="2">채널 포화</option><option value="3">끝 자모 변경</option></select></label>
      </div>
      <div class="analysisControls cadence">
        <label>자모 사이 휴식<select id="strokePause"><option value="40">313 ms</option><option value="12">94 ms</option><option value="6">47 ms</option><option value="3">23 ms</option><option value="0">없음</option></select></label>
        <label>경계 검출<select id="strokeMode"><option value="standard">기본</option><option value="rapid">빠른 필기</option><option value="joined">무휴식 필기</option><option value="adaptive">비정형 필기</option><option value="learned">AI 경계 검출</option><option value="shared">동일 채널 추정</option></select></label>
      </div>
      <label class="strokeShape">합성 신호
        <select id="strokeShape"><option value="0">기본 동작</option><option value="1">앞뒤 길이 비대칭</option><option value="2">채널 겹침</option><option value="3">비대칭 + 겹침</option><option value="4">비대칭 + 겹침 · 끝 감쇠 없음</option><option value="5">빠른 필기 · 인접 채널 혼합</option><option value="6">느린 필기 · 인접 채널 혼합</option></select>
      </label>
      <small id="paceHelp">무휴식 필기는 자모 사이를 쉬지 않고 활성 채널 변화로 경계를 추정합니다.</small>
      <label>내 교정 단어 <input id="myWords" maxlength="96" placeholder="공백으로 구분 · 이 창에서만 사용"></label>
      <button id="newCapture" hidden>새 합성 신호로 재생</button>
      <button id="feedbackExample" hidden>자모 수정 연습 · 한글한글</button>
      <button id="sentenceExample">문장 필기 예시</button>
      <button id="sharedExample">동일 채널 예시 · 바나나</button>
      <button class="wide" id="runStrokes">합성 신호 재생</button>
      <div id="strokePlot"></div>
      <div class="analysisSummary"><strong id="wordResult"></strong><span id="strokeStats" role="status"></span></div>
      <div id="feedback"></div>
      <div id="wordOptions"></div>
      <div id="strokeList"></div><small id="sharedInfo"></small>
      <p>자모별 검출 시간과 상위 두 점수의 상대 차이입니다. 교정 후보를 선택하면 띄어쓰기와 자모를 함께 고칠 수 있습니다.</p>
      <button id="takeWord" class="wide">확인용 초안으로 가져오기</button>
      <small>필기 모드에서 먼저 입력을 활성화하세요. 기존 초안이 있으면 유지합니다.</small>
    </div>`);
    connectHabits();
    $('strokeMode').onchange=()=>{
        const joined=$('strokeMode').value==='joined';
        const adaptive=$('strokeMode').value==='adaptive';
        const learned=$('strokeMode').value==='learned';
        const shared=$('strokeMode').value==='shared';
        $('strokePause').disabled=joined||adaptive||learned||shared;
        if(joined||adaptive||learned||shared)$('strokePause').value='0';
        if((learned||shared) && $('strokeShape').value==='0')$('strokeShape').value='4';
        if(adaptive && $('strokeShape').value==='0')$('strokeShape').value='3';
        $('paceHelp').textContent=shared
            ?'같은 채널이 이어지면 다음 채널 변화까지 기다립니다. 주황색 구간의 끝 시각은 추정값입니다.'
            :learned
            ?'학습한 결정 트리로 신호가 약해지지 않는 경계도 찾습니다. 같은 채널이 이어지면 구분하지 못할 수 있습니다.'
            :adaptive
            ?'채널 전환과 끝의 신호 감쇠를 찾습니다. 같은 합성 신호로 무휴식 필기와 비교하세요.'
            :joined
            ?'앞뒤 동작의 길이가 같은 것으로 가정합니다. 기본 동작과 비대칭 신호를 비교하세요.'
            :'47 ms 휴식으로 기본과 빠른 필기를 비교하거나 휴식 없이 재생해 보세요.';
    };
    $('newCapture').onclick=()=>runStrokes(crypto.getRandomValues(new Uint32Array(1))[0]);
    $('feedbackExample').onclick=()=>{
        $('phrase').value='한글한글';
        $('pace').value='32';
        $('strokePause').value='40';
        $('strokeFault').value='0';
        $('strokeShape').value='5';
        $('strokeMode').value='standard';
        $('liveTempo').checked=false;
        $('strokeMode').onchange();
        runStrokes();
    };
    $('sentenceExample').onclick=()=>{
        $('phrase').value='오늘날씨가정말좋아요';
        $('pace').value='55';
        $('strokePause').value='12';
        $('strokeFault').value='0';
        $('strokeShape').value='0';
        $('strokeMode').value='standard';
        $('strokeMode').onchange();
        runStrokes();
    };
    $('sharedExample').onclick=()=>{
        $('phrase').value='바나나';
        $('pace').value='55';
        $('strokeFault').value='0';
        $('strokeShape').value='4';
        $('strokeMode').value='shared';
        $('strokeMode').onchange();
        runStrokes();
    };
    $('runStrokes').onclick=runStrokes;
    $('strokeLab').oninput=()=>{
        $('feedback').replaceChildren();
        $('takeWord').disabled=true;
        $('wordOptions').replaceChildren();
        $('wordResult').textContent='—';
        $('sharedInfo').textContent='';
        $('strokeList').replaceChildren();
        $('strokePlot').replaceChildren();
        $('strokeStats').textContent='변경된 조건으로 다시 재생하세요.';
    };
    runStrokes();
};


function connectHabits(){
    const panel=$('habitPanel'), file=$('habitFile'), alias=$('habitAlias');
    let revision=0;
    w.clearHabits();
    function clear(){
        revision++;
        w.clearHabits();
        panel.binding=null;
        $('newCapture').hidden=$('feedbackExample').hidden=true;
        $('liveLab').hidden=true;
        $('liveTempo').checked=false;
        $('liveScores').replaceChildren();
        $('liveReport').textContent='';
        $('habitState').textContent='기본 모델';
        $('habitResult').textContent='';
        $('strokeLab').oninput();
    }
    function compare(){
        const ptr=w.liveTrial(Number($('liveShift').value),Number($('liveRate').value),Number($('liveConflict').checked));
        const panel=$('liveScores');
        panel.replaceChildren();
        if(!ptr){
            $('liveReport').textContent='재보정 보류 · 두 기준 동작이 일치하지 않거나 프로필과 맞지 않습니다.';
            return;
        }
        const [shift,total,fixed,aligned,live,harmed,rejected,scale,updates]=new Int32Array(w.memory.buffer,ptr,9);
        for(const [title,value] of [['기존 판정',fixed],['위치 보정 후',aligned],['속도 적응 후',live]]){
            const cell=document.createElement('div'),number=document.createElement('strong');
            number.textContent=value+' / '+total;
            cell.append(title,number);
            panel.append(cell);
        }
        $('liveReport').textContent=(shift?'채널 '+shift/8+'칸 보정':'기준 위치 유지')+
            ' · 시간 배율 '+(scale/10).toFixed(1)+'% ('+updates+'회 조정) · 속도 적응으로 틀린 자모 '+harmed+'개 · 거부 '+rejected+'개';
    }
    for(const key of ['liveShift','liveRate','liveConflict'])$(key).onchange=compare;
    $('liveTempo').onchange=runStrokes;
    function report(count,bytes){
        if(!count){
            $('habitResult').textContent='적용 실패 · 합성 G5P 파일, 모델 버전과 수집 별칭을 확인하세요.';
            return;
        }
        const [total,base,personal,fixed,harmed,rejected]=new Uint32Array(w.memory.buffer,w.habitScores(),6);
        panel.binding={writer:feedbackHex(bytes.slice(40,72)),profile:crypto.subtle.digest('SHA-256',bytes)};
        $('newCapture').hidden=$('feedbackExample').hidden=false;
        $('liveLab').hidden=false;
        compare();
        $('habitState').textContent=count+'자모 적용 중';
        $('habitResult').textContent='빠른 필기 합성 비교 '+total+'개 · 기본 '+base+' → 개인 '+personal+
            ' · 교정 성공 '+fixed+' · 오교정 '+harmed+' · 거부 '+rejected+' · 아래 문구와 별도 시험입니다.';
        runStrokes();
    }
    $('habitOff').onclick=()=>{
        clear();file.value=alias.value='';runStrokes();
    };
    $('habitDemo').onclick=()=>{
        clear();file.value=alias.value='';
        report(w.loadHabits(1660,1),new Uint8Array(w.memory.buffer,w.demoProfile(),1660));
    };
    file.onchange=alias.oninput=clear;
    $('habitApply').onclick=async()=>{
        clear();
        const id=revision, input=file.files[0], writer=alias.value;
        if(!input || input.size!==1660 || !/^[a-zA-Z0-9_-]{1,40}$/.test(writer))return report(0);
        try{
            const [bytes,hash]=await Promise.all([input.arrayBuffer(),
                crypto.subtle.digest('SHA-256',new TextEncoder().encode(writer))]);
            if(id!==revision || !panel.isConnected || !$('modal').open)return;
            const buf=new Uint8Array(w.memory.buffer,w.habitBuffer(),1692);
            buf.set(new Uint8Array(bytes));
            buf.set(new Uint8Array(hash),1660);
            report(w.loadHabits(bytes.byteLength,0),new Uint8Array(bytes));
        }catch{
            if(id===revision && panel.isConnected){clear();report(0)}
        }
    };
    $('modal').addEventListener('close',()=>{
        revision++;
        file.value=alias.value='';
        panel.binding=null;
        if(panel.isConnected){
            $('feedback').replaceChildren();
            w.clearHabits();
        }
    },{once:true});
}

// Ground truth is available only to the review UI after classification.
// Context suggestions and the draft are deliberately separate from training.
function feedbackHex(bytes){
    return Array.from(bytes,b=>b.toString(16).padStart(2,'0')).join('');
}
function offerFeedback(segments,keys){
    const panel=$('habitPanel'),binding=panel.binding,box=$('feedback');
    if(!binding || segments.length!==keys.length)return;
    const errors=segments.map((s,i)=>({...s,i,label:keys[i]})).filter(s=>s.ch!==s.label);
    if(!errors.length)return;
    box.innerHTML=`<strong>오인식 자모 확인</strong>
      <p>입력하려던 자모와 일치하는 수정만 선택하세요. 선택한 구간의 특징과 판정을 Mac 학습용으로 저장합니다. 초안은 그대로 유지됩니다.</p>
      <div id="feedbackRows"></div>
      <button id="saveFeedback" disabled>수정 파일 저장</button>
      <small id="feedbackState" role="status"></small>`;
    box.oninput=e=>e.stopPropagation();
    const save=$('saveFeedback'),status=$('feedbackState');
    const selected=new Set();
    const session=crypto.randomUUID();
    for(const error of errors){
        const label=document.createElement('label'),check=document.createElement('input');
        check.type='checkbox';
        check.onchange=()=>{
            if(check.checked)selected.add(error);else selected.delete(error);
            save.disabled=!selected.size;
            status.textContent=selected.size+'개 선택';
        };
        label.append(check,' '+(error.i+1)+'번째 · '+error.ch+' → '+error.label);
        $('feedbackRows').append(label);
    }
    save.onclick=async()=>{
        if(!selected.size)return;
        const hash=await binding.profile;
        if(!save.isConnected || panel.binding!==binding || !selected.size || !$('modal').open)return;
        const lines=errors.filter(s=>selected.has(s)).map(({record,label,ch})=>JSON.stringify({
            schema:'glass5ide.feedback.1',source:'mock',session,writer:binding.writer,
            profile:feedbackHex(new Uint8Array(hash)),confirmed:true,prediction:ch,label,
            start_us:record[0],end_us:record[1],features:record.slice(2)
        }));
        const url=URL.createObjectURL(new Blob([lines.join('\n')+'\n'],{type:'application/x-ndjson'}));
        const link=document.createElement('a');
        link.href=url;link.download='feedback-'+session+'.jsonl';link.click();
        setTimeout(()=>URL.revokeObjectURL(url),1000);
        status.textContent='Mac 연속 필기 학습에서 수정 파일을 선택하세요.';
    };
}
