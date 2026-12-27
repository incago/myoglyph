// Compare the Mac/Linux CLI to the independent WASM build on identical seeds.
// Both use the same synthetic TCN. No browser state or real profiles involved.
const fs=require('node:fs');
const assert=require('node:assert/strict');
const report=JSON.parse(fs.readFileSync('.build/wear-report.json','utf8'));
const w=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync('.build/simulator.wasm'))).exports;
w._initialize();
w.reset();
assert.equal(report.source,'mock');
const labels='ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣ';
assert.equal(report.labels,labels);
const inputs=new Uint32Array(w.memory.buffer,w.wearLabels(),24);
inputs.set([...Array(24).keys()]);
const factors=['rotation','spill','fatigue','contact','noise','motion'];
assert.deepEqual(Object.keys(report.profiles),['baseline',...factors,'mixed']);
let trials=0;
for(const [name,profile] of Object.entries(report.profiles)){
    assert.equal(profile.sessions.length,report.repeat);
    const levels=factors.map(k=>name===k||name==='mixed'?report.level:0);
    for(const s of profile.sessions){
        const ptr=w.wearRun(24,...levels,report.hum,report.notch,report.duration,report.channel-1,s.seed);
        assert.ok(ptr);
        const row=new Uint32Array(w.memory.buffer,ptr,56);
        assert.equal(row[0].toString(16).padStart(8,'0'),s.adc_tag);
        assert.deepEqual(Array.from(row.slice(1,8)),[s.correct,s.wrong,s.rejected,s.missed,s.extra,s.accepted_extra,s.faults]);
        const g=new Uint32Array(w.memory.buffer,ptr+4*(56+8*256),59);
        const guarded=s.guarded;
        assert.equal(['missing','weak','ambiguous','inconsistent','ready'][g[0]],guarded.fit);
        assert.equal(g[0]===4?g[1]-32:null,guarded.offset_eighths);
        assert.deepEqual(Array.from(g.slice(2,11)),[guarded.correct,guarded.wrong,guarded.rejected,
            guarded.blocked,guarded.accepted_extra,guarded.blocked_extra,guarded.missed,guarded.extra,guarded.faults]);
        assert.equal(s.results.length,24);
        s.results.forEach((r,i)=>{
            const id=r.outcome==='missed'?-2:r.outcome==='rejected'?-1:labels.indexOf(r.prediction);
            assert.equal(row[8+i*2],id+2);
            assert.equal(row[9+i*2],r.gap);
            const actual=g[11+i*2]-2;
            assert.equal(actual>=0?labels[actual]:null,r.guarded_prediction);
            assert.equal(actual===-2?'missed':['pass','uncalibrated','weak','diffuse','stationary'][g[12+i*2]],r.gate);
        });
        trials++;
    }
}
const invalid=(n,rotation=0)=>w.wearRun(n,rotation,0,0,0,0,0,60,60,55,0,750);
assert.equal(invalid(25),0);
assert.equal(invalid(24,101),0);
inputs[0]=24;
assert.equal(invalid(24),0);
assert.equal(w.reports(),0);
assert.equal(w.state(14),0);
console.log('PASS · '+trials+' native vs WASM synthetic sessions, ADC tags, alignment, gate, predictions, gaps, no HID');
