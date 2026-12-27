'use strict';
// Run a self-contained diagnostic. This does not consume replay data or call HID.
$('analyze').onclick=()=>{
    show('EMG 구간 분석',`
    <div id="analysis">
      <div class="analysisIntro">4초 합성 신호 · 8채널 · 2,048 Hz · 실제 입력 없음</div>
      <div class="analysisControls">
        <label>시험 조건<select id="pattern">
          <option value="0">연속 동작</option><option value="1">휴식</option>
          <option value="2">패킷 누락</option><option value="3">신호 포화</option>
          <option value="4">채널 고정</option><option value="5">장시간 활성</option>
        </select></label>
        <label>전원 잡음<select id="hum"><option value="60">60 Hz</option><option value="50">50 Hz</option><option value="0">없음</option></select></label>
        <label>노치 필터<select id="notch"><option value="60">60 Hz</option><option value="50">50 Hz</option><option value="0">끄기</option></select></label>
      </div>
      <div class="analysisSummary"><strong id="detected" aria-live="polite"></strong><span>녹색 영역은 감지된 활동 구간입니다.</span></div>
      <canvas id="timeline" aria-label="4초 동안의 원본, 필터 출력, 휴식 대비 최대 RMS 비율"></canvas>
      <div id="boundaries"></div>
      <p id="explanation"></p>
      <small>처음 0.5초는 휴식 기준을 측정합니다. 원본과 필터 출력은 채널별 표본을 합친 최솟값과 최댓값입니다. 화면 범위를 벗어난 값은 잘라 표시합니다.</small>
    </div>`);
    $('analysis').onchange=analyze;
    analyze();
};
function analyze(){
    const mode=+$('pattern').value, hum=+$('hum').value, notch=+$('notch').value;
    const addr=w.experiment(mode,notch,hum);
    if(!addr)return;
    const samples=new Float32Array(w.memory.buffer,addr,512*11);
    const segments=[], faults=[];
    const reasons={4:'짧은 동작',5:'활동 시간 초과',6:'패킷 누락',7:'신호 포화',8:'채널 고정'};
    const channels=mask=>Array.from({length:8},(_,c)=>mask&(1<<c)?c+1:0).filter(Boolean).join(' · ');
    for(let i=0;i<512;i++){
        const row=samples.subarray(i*11,i*11+11);
        if(row[6]===3)segments.push({start:row[7],end:row[8],mask:row[9]});
        if(reasons[row[6]])faults.push({i,reason:reasons[row[6]],mask:row[10]});
    }
    $('detected').textContent='활동 '+segments.length+'구간';
    $('boundaries').replaceChildren();
    const seconds=ms=>(ms/1000).toFixed(3);
    for(const [i,s] of segments.entries()){
        const el=document.createElement('div');
        el.innerHTML='<b>'+(i+1)+'</b><span>'+seconds(s.start)+' – '+seconds(s.end)+'초</span>'+
            '<span>'+Math.round(s.end-s.start)+' ms</span><span>CH '+channels(s.mask)+'</span>';
        $('boundaries').append(el);
    }
    let note=mode===1?'동작을 넣지 않은 휴식 신호입니다.':mode===5?
        '1.5초를 넘는 동작을 제외하고 휴식이 이어질 때까지 기다립니다.':
        '동작 3회에 짧은 잡음과 동작 중 잠깐의 멈춤을 넣었습니다.';
    if(faults.length)note+=' '+faults.map(f=>seconds(f.i*4000/512)+'초에 '+f.reason+
        (f.mask?' (CH '+channels(f.mask)+')':'')+' 감지.').join(' ');
    if(hum && hum!==notch)note+=' 전원 잡음과 필터 주파수가 다르면 휴식 기준이 높아져 동작을 놓칠 수 있습니다.';
    $('explanation').textContent=note;
    const canvas=$('timeline'),ctx=canvas.getContext('2d');
    const width=canvas.clientWidth,height=canvas.clientHeight,dpr=devicePixelRatio||1;
    canvas.width=width*dpr;canvas.height=height*dpr;
    ctx.scale(dpr,dpr);
    const left=54,span=width-left-11,x=i=>left+i*span/512;
    ctx.font='11px system-ui';ctx.textAlign='center';
    for(let t=0;t<=4;t++){
        ctx.fillStyle='#e0e7e8';ctx.fillRect(x(t*128),7,1,205);
        ctx.fillStyle='#526174';ctx.fillText(t+'초',x(t*128),229);
    }
    ctx.fillStyle='#e8edf2';
    for(let i=0;i<512;i++)if(samples[i*11+5]===1)ctx.fillRect(x(i),7,span/512+.4,205);
    ctx.fillStyle='#d9f5e9';
    for(const s of segments)ctx.fillRect(left+span*s.start/4000,7,span*(s.end-s.start)/4000,205);
    ctx.textAlign='right';
    for(let k=0;k<3;k++){
        const y=38+k*70;
        ctx.fillStyle='#526174';ctx.fillText(['원본','필터','활성비'][k],left-9,y+4);
        ctx.fillStyle='#ccd8dd';ctx.fillRect(left,k===2?y+29:y,span,1);
        ctx.strokeStyle=['#687d98','#00856c','#325db7'][k];ctx.lineWidth=1.1;
        ctx.beginPath();
        for(let i=0;i<512;i++){
            const idx=i*11;
            if(k<2){
                const pos=v=>y-Math.max(-30,Math.min(30,v/10));
                ctx.moveTo(x(i),pos(samples[idx+2*k]));
                ctx.lineTo(x(i),pos(samples[idx+2*k+1]));
            }else ctx.lineTo(x(i),y+29-Math.min(58,samples[idx+4]*1.45));
        }
        ctx.stroke();
    }
    ctx.save();ctx.setLineDash([3,3]);ctx.strokeStyle='#7488b0';
    ctx.beginPath();ctx.moveTo(left,207-4*1.45);ctx.lineTo(width-11,207-4*1.45);ctx.stroke();ctx.restore();
    ctx.fillStyle='#ad4027';
    for(const f of faults)ctx.fillRect(x(f.i),7,2,205);
}
window.addEventListener('resize',()=>{if($('modal').open && $('timeline'))analyze()});
