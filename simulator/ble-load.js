function openBleLoad(){
    const options=(id,label,values,unit=' ms')=>`<label>${label}<select id="${id}">${values.map(v=>
        `<option value="${v}">${v}${unit}</option>`).join('')}</select></label>`;
    show('BLE 동시 연결 부하 시험',`<section id="bleLab">
        <p>가상 12초 동안 밴드에서 초당 128개 EMG 패킷을 받고 키보드와 마우스 동작을 번갈아 보냅니다. 현재 입력과 분리된 합성 시험입니다.</p>
        <label class="setting">시험 조건<select id="loadCase">
        <option>시점 분리</option><option>동시 시작</option><option>CPU 과부하</option>
        <option>휴대폰 일시 정지</option><option>밴드 전송량 제한</option><option>직접 설정</option></select></label>
        <div class="loadGrid">
        ${options('rxPeriod','밴드 연결 간격',[15,7.5,10,20,30])}
        ${options('txPeriod','휴대폰 연결 간격',[15,7.5,10,20,30])}
        ${options('txPhase','휴대폰 시작 지연',[5,0,1,2,3,4,6,7])}
        ${options('rxCount','밴드 한 회 전송량',[2,1,3,4],'개')}
        ${options('processMs','패킷당 처리 시간',[2,1,5,8,10,15])}
        ${options('pauseMs','4초 후 휴대폰 정지',[0,100,250,500,1000])}
        </div>
        <div id="loadStats" aria-live="polite"></div>
        <p>연결 시점이 겹치면 대기 중인 휴대폰 전송을 우선합니다. 동작 한 건은 누름과 해제 한 쌍입니다. 실제 무선 측정값은 아닙니다.</p>
        <button id="loadBack" class="wide">시뮬레이션 설정으로</button>
    </section>`);
    $('modal').scrollTop=0;
    const controls=[...$('bleLab').querySelectorAll('.loadGrid select')];
    const cases=[[15,15,5,2,2,0],[15,15,0,2,2,0],[15,15,5,2,10,0],
        [15,15,5,2,2,500],[15,15,5,1,2,0]];
    function refreshLoad(){
        const [rx,tx,phase,count,cpu,pause]=controls.map(el=>Number(el.value));
        const ptr=w.bleLoad(phase*2,cpu*2,count,pause*2,rx*2,tx*2,240);
        if(!ptr){$('loadStats').textContent='시험 설정을 확인하세요.';return}
        const [total,source,overflow,done,windows,peak,queued,missRx,missTx,
            attempts,keys,mouse,p95,max,emg,gaps,blocked]=new Uint32Array(w.memory.buffer,ptr,17);
        const row=(label,value)=>`<div class="loadRow"><span>${label}</span><b>${value}</b></div>`;
        const bar=(title,n,d)=>`<div>${row(title,n+' / '+d)}<meter min="0" max="${d}" value="${n}"></meter></div>`;
        const message=blocked?'HID 지연으로 시험 입력 잠금':source+overflow?'EMG 패킷 유실':'유실 없이 처리 완료';
        $('loadStats').innerHTML=`<strong class="${blocked||source+overflow?'loadWarn':''}">${message}</strong>
            ${bar('EMG 처리 패킷',done,total)}${bar('HID 전달 동작',keys+mouse,attempts)}
            ${row('밴드 대기열 유실 / CPU 대기열 유실',source+' / '+overflow)}
            ${row('EMG 순번 누락 구간',gaps)}
            ${row('유효한 500 ms 구간',windows+' / 24')}
            ${row('놓친 연결 기회 · 밴드 / 휴대폰',missRx+' / '+missTx)}
            ${row('최대 대기 · EMG / HID',peak+'개 / '+queued+'쌍')}
            ${row('키보드 / 마우스',keys+' / '+mouse)}
            ${row('HID 지연 95백분위 / 최대',keys+mouse?p95/2+' / '+max/2+' ms':'전달 없음')}
            ${row('EMG 최대 처리 지연',emg/2+' ms')}`;
    }
    $('loadCase').onchange=e=>{
        const preset=cases[e.target.selectedIndex];
        if(preset)controls.forEach((el,i)=>el.value=preset[i]);
        refreshLoad();
    };
    controls.forEach(el=>el.onchange=()=>{$('loadCase').selectedIndex=5;refreshLoad()});
    $('loadBack').onclick=()=>{settings();$('modal').scrollTop=0};
    refreshLoad();
}
