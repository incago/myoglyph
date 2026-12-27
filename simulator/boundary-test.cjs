// Paired, held-out synthetic streams. Only the evaluator knows whether
// successive letters use the same channel at the join.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const w=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync('.build/simulator.wasm'))).exports;
w._initialize();
w.reset();
const extended=process.argv.includes('--extended');
const sessions=extended?1200:120;
const firstSeed=extended?5600000:5500000;
let state=extended?6957:2357;
function draw(n){
    state=(Math.imul(state,1664525)+1013904223)>>>0;
    return Math.floor(state*n/4294967296);
}
function shared(a,b){return (a%8+1+Math.floor(a/8))%8===b%8}
function replay(mode,shape,plan,metrics){
    assert.equal(w.strokeBegin(mode),1);
    const events=[];
    let active=true,seq=0;
    function push(id,i,length,seed){
        const ptr=w.strokeStep(id,i,length,seed,0,shape);
        assert.ok(ptr);
        const [,event,prediction,,start,end,live,,delay]=new Float32Array(w.memory.buffer,ptr,9);
        if(event===3)events.push({prediction,start,end,delay,at:seq});
        seq++;
        active=!!live && !(event===3 && prediction<0);
    }
    for(let i=0;i<80;i++)push(24,0,0,0);
    for(const {id,length,seed} of plan){
        for(let i=0;i<length && active;i++)push(id,i,length,seed);
    }
    for(let i=0;i<40 && active;i++)push(24,0,0,0);
    assert.equal(w.reports(),0);
    if(!active || events.length!==plan.length)return 'stopped';
    if(events.some((e,i)=>e.prediction!==plan[i].id))return 'wrong';
    let elapsed=80,exact=true;
    for(let i=0;i<plan.length;i++){
        const {start,end}=events[i];
        const begin=elapsed*1000/128;
        elapsed+=plan[i].length;
        if(Math.abs(start-begin)>0.01 || Math.abs(end-elapsed*1000/128)>0.01)exact=false;
        if(events[i].delay){
            metrics.estimated++;
            metrics.errorMs+=Math.abs(end-elapsed*1000/128);
            metrics.waitMs+=(events[i].at-elapsed)*1000/128;
        }
    }
    return exact?'correct':'timing';
}
const groups={},metrics={};
function test(name,shape,plan){
    if(!groups[name])groups[name]=[3,4,5].map(()=>({correct:0,wrong:0,timing:0,stopped:0}));
    metrics[name]??={estimated:0,errorMs:0,waitMs:0};
    for(const mode of [3,4,5])groups[name][mode-3][replay(mode,shape,plan,metrics[name])]++;
}
for(let i=0;i<576;i++){
    const a=Math.floor(i/24),b=i%24;
    test(shared(a,b)?'shared':'different',4,[a,b].map((id,j)=>({
        id,length:28+draw(69),seed:firstSeed+2*i+j
    })));
}
for(let i=0;i<sessions;i++){
    const plan=Array.from({length:12},(_,j)=>({
        id:draw(24),length:28+draw(69),seed:firstSeed+2000+i*12+j
    }));
    test('mixed',3,plan);
    test('noFade',4,plan);
}
for(const m of Object.values(metrics)){
    if(m.estimated){
        m.meanAbsoluteErrorMs=m.errorMs/m.estimated;
        m.meanWaitMs=m.waitMs/m.estimated;
    }
}
console.log(groups,metrics);
const hits=g=>g.correct+g.timing;
for(const [, ,candidate] of Object.values(groups))assert.equal(candidate.wrong,0);
assert.ok(hits(groups.shared[2])>=65 && metrics.shared.estimated>=65);
assert.ok(metrics.shared.meanAbsoluteErrorMs<120 && metrics.shared.meanWaitMs<600);
assert.ok(groups.different[2].correct>=490);
assert.ok(hits(groups.mixed[2])>=sessions*0.90);
assert.ok(hits(groups.noFade[2])>=sessions*0.90);
assert.ok(hits(groups.noFade[2])>hits(groups.noFade[1]));
for(const [,learned] of Object.values(groups))assert.equal(learned.wrong,0);
assert.equal(groups.noFade[0].correct,0);
assert.ok(groups.different[1].correct>=490);
assert.ok(groups.noFade[1].correct>=sessions*0.10);
assert.ok(groups.mixed[1].correct>=sessions*0.90);
fs.writeFileSync(extended?'.build/boundary-extended.json':'.build/boundary-report.json',
    JSON.stringify({source:'mock',firstSeed,sessions,modes:['irregular','learned','shared'],groups,metrics},null,2)+'\n');
