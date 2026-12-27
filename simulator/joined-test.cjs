// Separate synthetic evaluation. The simulator creates the ADC stream from
// these prompts; no label, duration or reference clock goes to the decoder.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const w=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync('.build/simulator.wasm'))).exports;
w._initialize();
w.reset();
const extended=process.argv.includes('--extended');
const sessions=extended?1200:120, size=12;
const seed=extended?952318:79173,firstSignal=extended?3200000:1500000;
function evaluate(mode,shape,state,base){
    function draw(n){
        state=(Math.imul(state,1664525)+1013904223)>>>0;
        return Math.floor(state*n/4294967296);
    }

    let correct=0, wrong=0, timing=0, stopped=0;
    for(let s=0;s<sessions;s++){
        const plan=Array.from({length:size},(_,i)=>({
            id:draw(24),duration:28+draw(69),seed:base+s*size+i
        }));
        assert.equal(w.strokeBegin(mode),1);
        let seq=0,active=true;
        const events=[];
        function packet(id,pos,n,seed){
            const ptr=w.strokeStep(id,pos,n,seed,0,shape);
            assert.ok(ptr);
            const [,event,prediction,,start,end,live]=new Float32Array(w.memory.buffer,ptr,7);
            seq++;
            if(event===3)events.push({prediction,start,end});
            active=!!live && !(event===3 && prediction<0);
        }
        for(let i=0;i<80;i++)packet(24,0,0,0);
        for(const item of plan){
            item.start=seq;
            for(let i=0;i<item.duration && active;i++)packet(item.id,i,item.duration,item.seed);
        }
        for(let i=0;i<40 && active;i++)packet(24,0,0,0);
        if(!active || events.length!==size)stopped++;
        else if(events.some((e,i)=>e.prediction!==plan[i].id))wrong++;
        else if(events.every(({start,end},i)=>{
            const p=plan[i];
            return Math.abs(start-p.start*1000/128)<0.01 &&
                Math.abs(end-(p.start+p.duration)*1000/128)<0.01;
        }))correct++;
        else timing++;
        assert.equal(w.reports(),0);
    }
    return {correct,wrong,timing,stopped};
}
const original=evaluate(2,0,extended?371984:88207,extended?2900000:900000);
console.log('Joined WASM, 12 mixed-speed jamo per session',original);
assert.equal(original.wrong+original.timing,0);
assert.ok(original.correct>=sessions*0.95);
const results=[];
for(const [index,name] of ['skew','overlap','mixed','noFade'].entries()){
    // Reset the plan and ADC seeds for a paired comparison. Development
    // runs used 321 / 220000, separate from both test sets.
    const compare=mode=>evaluate(mode,index+1,seed,firstSignal);
    const before=compare(2),after=compare(3);
    results.push({name,before,after});
    console.log(name,{before,after});
    assert.equal(after.wrong,0);
    if(name==='noFade')assert.equal(after.stopped,sessions);
    else assert.ok(after.correct>=sessions*0.90 && after.correct>before.correct);
}
fs.writeFileSync(extended?'.build/irregular-extended.json':'.build/irregular-report.json',JSON.stringify({
    source:'mock',sessions,size,seed,firstSignal,results
},null,2)+'\n');
