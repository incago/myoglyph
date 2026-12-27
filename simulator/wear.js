// This page only calls the isolated mock evaluator. Never load a personal model,
// start the band, edit a draft or dispatch a key from the wear experiment.
$('wear').onclick=()=>{
    const factors=['착용 위치 이동','채널 간섭','후반 신호 약화','접촉 불량','배경 잡음','필기 외 동작'];
    const presets=['기본','위치 이동','채널 간섭','피로 가정','접촉 불량','잡음','다른 동작','복합'];
    show('가상 EMG 착용 실험',`
    <div id="wearLab">
      <p>별도로 합성한 ‘한글’ 6자모를 기준으로 착용 위치를 추정하고 같은 신호의 보정 전후를 비교합니다.</p>
      <div id="wearPresets">${presets.map(name=>'<button>'+name+'</button>').join('')}</div>
      <div class="wearSliders">${factors.map((name,i)=>`<label>${name}<output id="lv${i}">0</output>
        <input aria-label="${name}" id="factor${i}" type="range" min="0" max="100" value="0"></label>`).join('')}</div>
      <details id="wearSettings"><summary>동작 길이 · 채널 · 전원 잡음 · 재현 번호</summary>
        <div class="wearSetup">
          <label>자모<select id="wearKeys"><option value="all">기본 24개</option><option value="six">한글 6자모</option></select></label>
          <label>동작 길이<select id="wearDuration"><option value="32">250 ms</option><option selected value="55">430 ms</option><option value="82">641 ms</option></select></label>
          <label>접촉 불량 채널<select id="wearChannel">${Array.from({length:8},(_,i)=>'<option value="'+i+'">CH '+(i+1)+'</option>').join('')}</select></label>
          <label>전원 잡음<select id="wearHum"><option value="60">60 Hz</option><option value="50">50 Hz</option><option value="0">끄기</option></select></label>
          <label>노치 필터<select id="wearNotch"><option value="60">60 Hz</option><option value="50">50 Hz</option><option value="0">끄기</option></select></label>
          <label>재현 번호<input id="wearSeed" type="number" min="0" max="4294967295" required value="750"></label>
        </div>
      </details>
      <div id="wearProblem" role="alert"></div>
      <div id="wearResult">
        <div id="alignmentStatus" role="status"></div>
        <table class="guardScores">
          <thead><tr><th>같은 신호</th><th>정답</th><th>오인식</th><th>거부</th><th>놓침</th><th>추가 채택</th></tr></thead>
          <tbody>
            <tr><th>보정 전</th><td id="testScore"></td><td id="wearWrong"></td><td id="wearReject"></td><td id="wearMiss"></td><td id="extraBefore"></td></tr>
            <tr><th>보정 후</th><td id="guardScore"></td><td id="guardWrong"></td><td id="guardReject"></td><td id="guardMiss"></td><td id="extraAfter"></td></tr>
          </tbody>
        </table>
        <div id="guardInfo"></div>
        <div class="wearLegend"><b>8채널 신호 세기</b><span>기본</span><span>시험 조건</span></div>
        <canvas id="wearChart" aria-label="시간에 따른 8채널의 필터 출력 RMS 비교"></canvas>
        <div class="wearDetail"><label>자모별 판정 <select id="decisionMode"><option value="after">보정 후</option><option value="before">보정 전</option></select></label>
        <span>기본 조건 정답 <strong id="cleanScore"></strong></span></div>
        <div id="wearLetters"></div>
        <div id="wearSummary"></div>
        <details><summary>같은 조건으로 Mac에서 재현</summary>
          <small>./ 폴더에서 실행할 명령입니다. 같은 합성 모델을 사용하세요.</small>
          <code id="wearCommand"></code>
        </details>
      </div>
      <small>0~100은 실험 강도입니다. 위치 이동 100은 가상의 이웃 채널 한 칸입니다. 잡음은 배경과 전원 간섭을 함께 조절합니다. 합성 모델만 사용하며 키를 보내지 않습니다.</small>
    </div>`);
    const sliders=factors.map((_,i)=>$('factor'+i));
    const buttons=[...$('wearPresets').children];
    function plot(a,b,duration){
        const canvas=$('wearChart'),ctx=canvas.getContext('2d');
        const width=canvas.clientWidth,height=canvas.clientHeight,dpr=devicePixelRatio||1;
        canvas.width=width*dpr;canvas.height=height*dpr;ctx.scale(dpr,dpr);
        ctx.font='10px system-ui';
        const left=37,span=width-left-8,row=(height-19)/8;
        const peak=Math.max(100,...a,...b);
        for(let c=0;c<8;c++){
            const base=row*(c+1)-2;
            ctx.fillStyle='#506278';ctx.fillText('CH '+(c+1),5,base-row*.3);
            ctx.fillStyle='#d9e4e7';ctx.fillRect(left,base,span,1);
            for(const [series,color] of [[a,'#96a5be'],[b,'#00785f']]){
                ctx.beginPath();
                for(let t=0;t<256;t++){
                    const x=left+span*t/255,y=base-series[t*8+c]*(row-4)/peak;
                    if(!t)ctx.moveTo(x,y);else ctx.lineTo(x,y);
                }
                ctx.strokeStyle=color;ctx.lineWidth=1.35;ctx.stroke();
            }
        }
        ctx.fillStyle='#53637a';
        for(let i=0;i<=4;i++){
            ctx.textAlign=i===0?'left':i===4?'right':'center';
            ctx.fillText((duration*i/4).toFixed(1)+'초',left+span*i/4,height-5);
        }
    }
    function update(){
        const levels=sliders.map((el,i)=>{const n=Number(el.value);$('lv'+i).value=n;return n});
        buttons.forEach((button,k)=>button.setAttribute('aria-pressed',levels.every((v,i)=>v===(k===i+1||k===7?50:0))));
        const seed=$('wearSeed');
        $('wearProblem').textContent=seed.validity.valid?'':'재현 번호는 0~4294967295 사이의 정수입니다.';
        $('wearResult').hidden=!seed.validity.valid;
        if(!seed.validity.valid)return;
        const labels=$('wearKeys').value==='all'?basic:'ㅎㅏㄴㄱㅡㄹ';
        const ids=Array.from(labels,ch=>basic.indexOf(ch)),n=ids.length;
        new Uint32Array(w.memory.buffer,w.wearLabels(),24).set(ids);
        const duration=+$('wearDuration').value;
        function run(values){
            const addr=w.wearRun(n,...values,+$('wearHum').value,+$('wearNotch').value,duration,
                +$('wearChannel').value,+seed.value);
            if(!addr)return null;
            // Copy before the next call reuses WASM output storage.
            return new Uint32Array(w.memory.buffer,addr,56+8*256+59).slice();
        }
        const clean=run([0,0,0,0,0,0]),test=run(levels);
        if(!clean||!test){
            $('wearProblem').textContent='합성 설정을 확인하세요.';$('wearResult').hidden=true;return;
        }
        $('wearCommand').textContent='.venv/bin/python tools/lab.py stress --mix '+levels.join(' ')+
            ' --seed '+Number(seed.value)+' --duration '+duration+' --hum '+$('wearHum').value+
            ' --notch '+$('wearNotch').value+' --channel '+(Number($('wearChannel').value)+1)+' --labels '+labels;
        $('cleanScore').textContent=clean[1]+' / '+n;
        $('testScore').textContent=test[1]+' / '+n;
        $('wearWrong').textContent=test[2];$('wearReject').textContent=test[3];$('wearMiss').textContent=test[4];
        const offset=56+8*256,g=test.subarray(offset);
        const ready=g[0]===4,shift=(g[1]-32)/8;
        const reason=['기준 동작 부족','불분명한 동작','위치 구분 불가','동작 간 불일치'];
        $('alignmentStatus').textContent=ready?
            '자동 보정 완료 · 추정 이동 '+(shift>0?'+':'')+shift+'칸 · 필기 외 동작 차단 중':
            '입력 차단 · '+reason[g[0]]+' · 착용 상태를 확인하고 다시 보정하세요.';
        $('alignmentStatus').classList.toggle('locked',!ready);
        $('guardScore').textContent=g[2]+' / '+n;
        $('guardWrong').textContent=g[3];$('guardReject').textContent=g[4];$('guardMiss').textContent=g[8];
        $('extraBefore').textContent=test[6]+'건';$('extraAfter').textContent=g[6]+'건';
        $('guardInfo').textContent=ready?
            '보정 후 추가 검출 '+g[9]+'건 중 '+g[7]+'건을 분류 전에 차단했습니다. 목표 자모 중 차단은 '+g[5]+'건입니다.':
            '보정 실패로 모든 검출 구간을 거부했습니다. 이 결과는 동작 차단 성능을 나타내지 않습니다.';
        plot(clean.subarray(56,offset),test.subarray(56,offset),(80+(duration+56)*n)/128);
        $('wearLetters').replaceChildren();
        const after=$('decisionMode').value==='after';
        ids.forEach((id,i)=>{
            const pred=(after?g[11+2*i]:test[8+2*i])-2;
            const gate=after?g[12+2*i]:0;
            const cell=document.createElement('span');
            cell.textContent=basic[id]+' → '+(pred===-2?'놓침':gate?'차단':pred===-1?'거부':basic[pred]);
            cell.className=pred===id?'match':'mismatch';
            cell.title=after?['모델 판정','미보정','신호 부족','동시 활성','채널 변화 부족'][gate]:
                '상위 두 점수 차이 '+test[9+2*i]+'%';
            $('wearLetters').append(cell);
        });
        $('wearSummary').textContent='추가 검출 '+test[5]+' → '+g[9]+'건 · 구간 오류 '+test[7]+' → '+g[10]+
            '건 · 신호 ID '+test[0].toString(16).padStart(8,'0');
    }
    buttons.forEach((button,k)=>button.onclick=()=>{
        sliders.forEach((slider,i)=>slider.value=k===i+1||k===7?50:0);update();
    });
    $('wearLab').oninput=update;
    const resize=new ResizeObserver(()=>{if($('wearLab') && $('modal').open)update()});
    resize.observe($('wearLab'));
    $('modal').addEventListener('close',()=>resize.disconnect(),{once:true});
    buttons[1].click();
};
