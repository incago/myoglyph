// Deterministic checks of the exported ABI without a browser, Bluetooth or a clock.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const mod = new WebAssembly.Module(fs.readFileSync('.build/simulator.wasm'));
assert.deepEqual(WebAssembly.Module.imports(mod), []);
const w = new WebAssembly.Instance(mod).exports;
w._initialize();
w.reset();
function send(ch) {
    return w.writeKey(ch.codePointAt(0));
}
function drain() {
    const n=w.reports();
    return Array.from(new Uint8Array(w.memory.buffer,w.consume(),n*10));
}
assert.equal(send('ㄱ'),0);
assert.equal(w.arm(1),1);
assert.equal(send('ㅎ'),1);
assert.deepEqual(drain(),[1,8,0,0,10,0,0,0,0,0, 1,8,0,0,0,0,0,0,0,0]);
assert.equal(send('ㅘ'),1);
assert.equal(drain().length,40);
w.tick(30000,0);
assert.equal(w.state(1),0);
assert.equal(send('ㅏ'),0);
assert.equal(w.tick(30100,1),1);
assert.equal(w.state(10),0);
w.arm(1);
w.drop();
w.tick(31099,0);
assert.equal(w.state(3),6);
w.tick(31100,0);
assert.equal(w.state(3),5);
assert.equal(send('ㄱ'),0);
for (const mode of [0,3,4]) {
    w.mode(mode);
    assert.equal(w.arm(1),0);
    assert.equal(w.gesture(0,0),0);
    assert.equal(send('ㄴ'),0);
}
assert.deepEqual(drain(),[]);
assert.equal(w.infer(-1),-1);
w.mode(1);
w.arm(1);
assert.equal(w.gesture(0,201),0);
assert.equal(w.gesture(0,0),1);
assert.equal(w.gesture(0,0),0);
w.reset();
assert.equal(w.state(4),0);
assert.deepEqual(drain(),[]);
assert.equal(w.state(12),1);
assert.equal(w.infer(31),-1);
assert.equal(w.state(12),64);
assert.equal(w.state(13),1);
assert.equal(w.rejectSubscription(),1);
assert.equal(w.state(3),7);
assert.equal(w.arm(1),0);
w.link(0,1);
assert.equal(w.state(3),5);
assert.equal(w.state(1),0);
console.log('PASS · WASM ABI, 30s lock, wake, reconnect, duplicate, missing signal and safe modes');

w.reset();
w.mode(5);
assert.equal(w.button(0,1),1);
assert.equal(w.button(0,0),1);
assert.equal(w.button(1,0),1);
assert.equal(w.state(0),5);
assert.equal(w.state(1),0);
assert.equal(w.state(8),0);
assert.equal(drain().length,20);
assert.equal(w.button(0,1),1);
w.tick(29999,0);
for(const usage of [10,14,22,21,16,9]) {
    assert.equal(w.button(0,0),1);
    assert.deepEqual(drain(),[1,8,0,0,usage,0,0,0,0,0, 1,8,0,0,0,0,0,0,0,0]);
}
w.tick(30000,0);
assert.equal(w.state(8),6);
assert.equal(w.state(1),0);
assert.equal(w.button(0,0),0);
assert.deepEqual(drain(),[]);
console.log('PASS · Key test stop, Korean restart, six pairs and automatic lock');

// Reconstruct from HID bytes using the independent virtual phone keyboard.
const phone=require('./hangul.js');
function preview(){
    const chars=new Uint32Array(w.memory.buffer,w.preview(),w.state(17)+1);
    return String.fromCodePoint(...chars.subarray(0,chars.indexOf(0)));
}
let clock=0;
function transmit(input,expected){
    w.reset();
    w.tick(clock,1);
    assert.equal(w.arm(1),1);
    for(const glyph of input)assert.equal(w.edit(glyph.codePointAt(0)),1);
    assert.equal(preview(),expected);
    assert.deepEqual(drain(),[]);
    assert.equal(w.confirmDraft(),1);
    const received=[];
    while(w.state(15)){
        assert.equal(w.advance(),1);
        const pair=drain();
        assert.equal(pair.length,20);
        assert.equal(pair[0],1);
        assert.equal(pair[10],1);
        assert.ok(pair.slice(12).every(n=>n===0));
        const k=String.fromCharCode(97+pair[4]-4);
        const symbol=(pair[2]&2)?phone.shifted[k]:phone.keys[k];
        assert.ok(symbol);
        received.push(symbol);
        clock+=30;
        w.tick(clock,1);
    }
    assert.equal(phone.compose(received),expected);
    assert.equal(preview(),'');
}
for(let cp=0xac00;cp<=0xd7a3;cp++){
    const glyph=String.fromCodePoint(cp);
    transmit(glyph,glyph);
}
transmit('ㅇㅏㄴㄴㅕㅇㅎㅏㅅㅓㅣㅇㅛ','안녕하세요');
transmit('ㅎㅏㄱㄱㅛ','학교');
transmit('ㅇㅏ|ㄱㄱㅏ','아까');
transmit('값이괜찮아요','값이괜찮아요');
w.edit('한'.codePointAt(0));
assert.equal(w.confirmDraft(),1);
w.failNext(1);
assert.equal(w.advance(),0);
assert.equal(w.state(1),0);
assert.equal(w.state(15),0);
assert.equal(preview(),'');
console.log('PASS · 11,172 Hangul syllables through WASM → HID → virtual phone, continuous text and cancellation');
assert.equal(w.experiment(0,80,60),0);
for(const [mode,count] of [[0,3],[1,0],[2,2],[3,2],[4,2],[5,0]]){
    const ptr=w.experiment(mode,60,60);
    assert.ok(ptr);
    const rows=new Float32Array(w.memory.buffer,ptr,512*11);
    assert.ok(rows.every(Number.isFinite));
    assert.equal(rows.filter((x,i)=>i%11===6&&x===3).length,count);
}
w.reset();
const idle=new Uint16Array(w.memory.buffer,w.samples(),8192);
for(let i=0;i<idle.length;i++)idle[i]=32768+(i%7);
assert.equal(w.infer(-1),-1);
assert.equal(w.reports(),0);
console.log('PASS · EMG activity, rest, interruptions, clipping, stuck channel, prolonged activation');

const session=fs.readFileSync('.build/fixture/test.jsonl','utf8').trim().split('\n').map(JSON.parse);
const alphabet="ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣ";
w.reset();
for(const name of ['model','tcn']){
    const framesBeforeReplay=w.state(12);
    const bytes=fs.readFileSync('.build/fixture/'+name+'.g5m');
    function load(bytes){
        new Uint8Array(w.memory.buffer,w.modelBuffer(),bytes.length).set(bytes);
        return w.loadModel(bytes.length);
    }
    assert.equal(load(bytes),1);
    for(const row of session){
        idle.set(row.packets.flatMap(p=>p[2]));
        assert.equal(w.replayModel(1),alphabet.indexOf(row.label));
        assert.equal(w.replayModel(0),-1);
    }
    assert.equal(w.state(4),0);
    assert.equal(w.reports(),0);
    assert.equal(w.state(12),framesBeforeReplay);
    for(const idx of [0,4,5,6,7,9,64]){
        const invalid=Buffer.from(bytes);
        invalid[idx]=idx===9?invalid[8]:128;
        assert.equal(load(invalid),0);
        assert.equal(w.replayModel(1),-1);
    }
    const guarded=Buffer.concat([bytes,Buffer.alloc(2+24*64)]);
    guarded[3]=50; // G5M2, zero distance required to an all-zero prototype
    assert.equal(load(guarded),1);
    assert.equal(w.replayModel(1),-1);
    guarded.writeUInt16LE(64*127,bytes.length);
    assert.equal(load(guarded),1);
    assert.equal(w.replayModel(1),alphabet.indexOf(session.at(-1).label));
    guarded[guarded.length-1]=128;
    assert.equal(load(guarded),0);
    assert.equal(load(bytes.subarray(0,-1)),0);
    assert.equal(load(bytes),1);
    w.reset();
    assert.equal(w.replayModel(1),-1);
}
console.log('PASS · CNN and TCN portable replay, malformed models, source isolation, no HID');

// Review is local only. Stale suggestions, over-budget replacements and
// changes after confirmation must not overwrite a draft or produce reports.
{
    const proofBuffer=()=>new Uint32Array(w.memory.buffer,w.proofBuffer(),97);
    const read=i=>{
        assert.ok(w.proofRead(i)>=0);
        const buffer=proofBuffer();
        return String.fromCodePoint(...buffer.slice(0,buffer.indexOf(0)));
    };
    const run=value=>{
        proofBuffer().set(Array.from(value,c=>c.codePointAt(0)));
        return w.proofRun(0,value.length);
    };
    w.reset();w.arm(1);
    assert.equal(w.proofRun(0,97),-1);
    for(const [input,corrected] of [
        ['오눌 날씨가 졸아요!', '오늘 날씨가 좋아요!'],
        ['내일 학교 에 갈께요.', '내일 학교에 갈게요.'],
        ['오눌날씨가졸아요','오늘 날씨가 좋아요'],
        ['남은 시잔, 전통 시잔!', '남은 시간, 전통 시장!']
    ]){
        assert.ok(run(input));
        assert.equal(read(0),corrected);
        assert.equal(read(-1),input);
        assert.equal(w.reports(),0);
    }
    assert.equal(run('한글 학교'),0);
    assert.equal(w.proofRemember(-1),1);
    assert.ok(run('한글학교'));
    assert.equal(read(0),'한글 학교');
    w.proofReset();
    assert.equal(run('한글학교'),0);
    assert.ok(run('오늘날씨가좋다!'));
    assert.equal(read(0),'오늘 날씨가 좋다!');
    assert.equal(read(-1),'오늘날씨가좋다!');
    assert.equal(w.proofApply(9),0);
    assert.equal(w.state(14),0);
    assert.equal(w.proofApply(0),1);
    assert.equal(w.proofApply(0),0);
    assert.equal(w.proofRun(2,0),0);
    assert.equal(read(-1),'오늘 날씨가 좋다!');
    assert.deepEqual(drain(),[]);
    w.cancelDraft();
    assert.equal(run('한'.repeat(33)),0);
    assert.equal(w.proofApply(-1),0);
    assert.equal(w.state(14),0);
    for(const ch of '전통 시잔')assert.equal(w.edit(ch.codePointAt(0)),1);
    assert.ok(w.proofRun(2,0));
    assert.equal(read(0),'전통 시장');
    w.edit(33);
    assert.equal(w.proofApply(0),0);
    assert.ok(w.proofRun(2,0));
    assert.equal(read(-1),'전통 시잔!');
    assert.equal(w.confirmDraft(),1);
    assert.equal(w.proofApply(0),0);
    w.cancelDraft();
    assert.ok(run('감사합니디'));
    w.tick(30001,0);w.arm(1);
    assert.equal(w.proofApply(0),0);
    assert.equal(w.state(14),0);
    assert.deepEqual(drain(),[]);
}
console.log('PASS · local Korean context review, spacing, atomic draft import and stale selection guards');
// ㄲ + ㅙ + ㄳ expands across the six-label chunk boundary.
{
    const cp=0xac00+(1*21+10)*28+3;
    const ids=[];
    for(let offset of [0,6]){
        let chunk=w.strokeKeys(cp,offset);
        while(chunk){ids.push((chunk&31)-1);chunk>>>=5}
    }
    assert.deepEqual(ids,[0,0,18,14,23,0,6]);
    assert.equal(w.strokeKeys(cp,7),0);
}

// A malformed replacement must invalidate the previous writer, including
// structurally invalid files with a recomputed checksum.
{
    const original=fs.readFileSync('.build/fixture/demo-fast.g5p');
    const hash=Buffer.from(original.subarray(40,72));
    function load(data,writer=hash) {
        const input=new Uint8Array(w.memory.buffer,w.habitBuffer(),1692);
        input.set(data);input.set(writer,1660);
        const result=w.loadHabits(data.length,0);
        assert.ok(input.every(n=>n===0));
        return result;
    }
    w.reset();
    assert.equal(load(original),24);
    const scores=Array.from(new Uint32Array(w.memory.buffer,w.habitScores(),6));
    assert.equal(scores[0],96);
    assert.equal(scores[1]+scores[3]-scores[4],scores[2]);
    assert.ok(scores[3]>0 && scores[4]===0);
    for(const index of [0,4,8,40,72,74,1659]) {
        const data=Buffer.from(original);
        if(index===72)data.writeUInt16LE(1,index);
        else data[index]^=128;
        if(index!==1659)data.writeUInt32LE(require('node:zlib').crc32(data.subarray(0,-4)),1656);
        assert.equal(load(original),24);
        assert.equal(load(data),0);
        assert.equal(w.habitScores(),0);
    }
    assert.equal(load(original,Buffer.alloc(32)),0);
    assert.equal(load(original.subarray(0,-1)),0);
    assert.equal(load(original),24);
    w.reset();
    assert.equal(w.habitScores(),0);
    assert.equal(w.reports(),0);
    console.log('PASS · G5P1 binding, corruptions, reset, synthetic comparison',scores);
}

{
    w.reset();
    assert.equal(w.liveTrial(4,150,0),0);
    assert.equal(w.loadHabits(1660,1),24);
    for(const q of [-8,-4,0,4,8]){
        assert.equal(w.liveTrial(q,150,1),0);
        for(const duration of [75,100,150]){
            const ptr=w.liveTrial(q,duration,0);
            assert.ok(ptr);
            const [shift,total,fixed,aligned,live,harmed,rejected,scale,updates]=new Int32Array(w.memory.buffer,ptr,9);
            assert.equal(total,48);
            assert.ok(live>=32 && live>=fixed && harmed<=2 && rejected<=10);
            if(Math.abs(q)===8)assert.equal(shift,q);
            if(duration!==100)assert.ok(updates && (duration<100?scale<1000:scale>1000));
        }
    }
    assert.equal(w.liveTrial(17,100,0),0);
    assert.equal(w.liveTrial(8,200,0),0);
    assert.equal(w.strokeBegin(0,1),1);
    for(let i=0;i<80;i++)w.strokeStep(24,0,0,0,0,0);
    let n=0;
    for(const id of [13,14,1,0,22,3,13,14,1,0,22,3]){
        for(let i=0;i<95;i++)w.strokeStep(i<55?id:24,i,55,113+n,0,0);
        n++;
    }
    assert.ok(w.durationScale()>1000);
    w.clearHabits();
    assert.equal(w.durationScale(),1000);
    assert.equal(w.liveTrial(4,150,0),0);
    assert.equal(w.reports(),0);
    console.log('PASS · live tempo, alignment, prompt conflicts, session reset and no HID');
}

// A failed scan never grants trust or replays the previous draft.
for(const misses of [0,2,5]){
    w.reset();
    assert.equal(w.arm(1),1);
    assert.equal(w.drop(misses),1);
    let elapsed=0;
    for(let n=0;n<=misses && n<5;n++){
        assert.equal(w.state(18),n+1);
        assert.equal(w.state(19),1000<<n);
        elapsed+=1000<<n;
        w.tick(elapsed-1,1);
        assert.equal(w.state(3),6);
        w.tick(elapsed,1);
        assert.equal(w.state(1),0);
        assert.equal(send('ㄱ'),0);
    }
    w.tick(elapsed+30000,1);
    assert.equal(w.state(3),misses===5?7:5);
    assert.equal(w.state(18),misses===5?5:0);
    assert.deepEqual(drain(),[]);
    w.link(0,1);
    assert.equal(w.state(3),5);
    assert.equal(w.state(1),0);
}
console.log('PASS · bounded recovery and locked manual restart');

w.reset();
assert.equal(w.arm(1),1);
assert.equal(w.edit('한'.codePointAt(0)),1);
const snapshot=()=>Array.from({length:21},(_,i)=>w.state(i));
const initial=snapshot();
function bleRun(phase=10,cpu=4,count=2,pause=0,rx=30,tx=30,gesture=240){
    const ptr=w.bleLoad(phase,cpu,count,pause,rx,tx,gesture);
    assert.ok(ptr);
    const r=Array.from(new Uint32Array(w.memory.buffer,ptr,17));
    assert.equal(r[0],1536);
    assert.equal(r[1]+r[2]+r[3],r[0]);
    assert.ok(r[5]<=8 && r[6]<=4 && r[12]<=r[13] && r[13]<=400);
    assert.deepEqual(snapshot(),initial);
    assert.equal(preview(),'한');
    assert.deepEqual(drain(),[]);
    return r;
}
const reference=bleRun();
assert.deepEqual(reference.slice(9,15),[100,50,50,12,12,37]);
assert.equal(bleRun(0)[1],121);
assert.equal(bleRun(10,20)[2],329);
assert.equal(bleRun(10,4,2,1000)[16],1);
assert.equal(bleRun(10,4,1)[1],720);
assert.equal(bleRun(2)[8],14);
assert.equal(bleRun(10,12,3,0,35,29,203)[12],41);
assert.equal(w.bleLoad(0,0,0,0,0,0,0),0);
assert.deepEqual(bleRun(),reference);
console.log('PASS · dual BLE workload, isolated draft, contention, overload and lock');

w.reset();
const slotModel=fs.readFileSync('.build/fixture/model.g5m');
const slotTcn=fs.readFileSync('.build/fixture/tcn.g5m');
function installSlot(bytes,cut=0) {
    new Uint8Array(w.memory.buffer,w.modelBuffer(),bytes.length).set(bytes);
    return w.bankInstall(bytes.length,cut);
}
assert.equal(w.arm(1),1);
assert.equal(installSlot(slotModel),1);
assert.equal(w.state(1),0);
assert.equal(w.bankState(0),0);
assert.equal(installSlot(slotTcn,1),-1);
assert.equal(w.bankRestart(0),1);
assert.equal(w.bankState(2),2);
assert.equal(w.bankState(1),1);
assert.equal(installSlot(slotTcn),1);
assert.equal(w.bankState(0),1);
assert.equal(w.bankState(1),2);
const other=Buffer.from(slotModel);
other[5]=0;
assert.equal(installSlot(other),0);
assert.equal(installSlot(slotTcn),2);
assert.equal(w.bankRestart(1),1);
assert.equal(w.bankState(0),0);
assert.equal(w.bankState(3),0);
for(const row of session){
    idle.set(row.packets.flatMap(p=>p[2]));
    assert.equal(w.replayModel(1),alphabet.indexOf(row.label));
}
assert.equal(w.bankRestart(1),0);
assert.equal(w.bankState(0),-1);
assert.equal(w.replayModel(1),-1);
assert.deepEqual(drain(),[]);
w.bankClear();
assert.equal(w.bankState(2),0);
console.log('PASS · model slot replacement, interrupted write, restart, fallback and replay');

// Only the generator sees the requested ID. The G5E classifier reads EMG features.
for(let i=0;i<46;i++){
    assert.equal(w.englishStroke(i,900+i,0),i);
    assert.equal(w.englishStroke(i,900+i,1),-1);
}
assert.equal(w.englishStroke(46,946,0),-1);
console.log('PASS · 46 synthetic G5E strokes, packet gaps and unknown IDs');
