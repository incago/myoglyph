// Hand-authored Korean regression cases, not a model accuracy benchmark.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const w=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync('.build/simulator.wasm'))).exports;
w._initialize();
w.reset();
function inspect(text){
    const buffer=new Uint32Array(w.memory.buffer,w.proofBuffer(),97);
    buffer.set(Array.from(text,c=>c.codePointAt(0)));
    const n=w.proofRun(0,text.length);
    assert.ok(n>=0 && n<=3);
    const choices=[];
    for(let i=-1;i<n;i++){
        assert.ok(w.proofRead(i)>=0);
        const value=String.fromCodePoint(...buffer.slice(0,buffer.indexOf(0)));
        if(i<0)assert.equal(value,text);
        else choices.push(value);
    }
    assert.equal(new Set([text,...choices]).size,n+1);
    assert.equal(w.reports(),0);
    return choices;
}

const examples=[
    ['오눌 날씨가 졸아요!', '오늘 날씨가 좋아요!'],
    ['감사합니디. 지굼어디야?', '감사합니다. 지금 어디야?'],
    ['지금 어다야? 내일 만나오!', '지금 어디야? 내일 만나요!'],
    ['안녕하새요! 감사합니디.', '안녕하세요! 감사합니다.'],
    ['한근 연습 정말 좋아오!', '한글 연습 정말 좋아요!'],
    ['전통 시잔 구겅', '전통 시장 구경'],
    ['회의 시잔 학인', '회의 시간 확인'],
    ['남은 시잔, 전통 시잔!', '남은 시간, 전통 시장!'],
    ['내일 학교 에 갈께요.', '내일 학교에 갈게요.'],
    ['커피을 마실께요', '커피를 마실게요'],
    ['한글 를 입력합니디', '한글을 입력합니다'],
    ['점심 을 먹었어오.', '점심을 먹었어요.'],
    ['오눌날씨가졸아요','오늘 날씨가 좋아요'],
    ['오늘낤시가정말좋아요','오늘 날씨가 정말 좋아요'],
    ['전통시잔구겅','전통 시장 구경'],
    ['내일학교에갈께요','내일 학교에 갈게요'],
];
const clean=[
    '나는 오늘 학교에 가요.','다음 주에 봐요.','그는 좋은 사람이에요.','언제 시간이 있어요?',
    '저는 지금 집에 가고 있어요.','오늘 저녁에 만나요.','한글을 쓰고 있어요.',
    '내일 같이 점심 먹어요.','여기 앉아도 돼요?','아이들이 공원에서 놀아요.',
    '주말에 뭐 해요?','하늘이 정말 맑아요.','회의 자료를 보내 주세요.',
    '커피 한 잔 마실까요?','어제 날씨가 좋았어요.','우리 가족','학교 가','오늘  날씨가 좋아요.',
    '친구와 커피를 마셔요.','지금 뭐 하세요?','이따 전화할게요.','다음 주말에 봐요.',
    '저녁 메뉴는 뭐야?','누가 먼저 왔어요?'
];
for(const [input,expected] of examples)assert.equal(inspect(input)[0],expected,input);
for(const text of clean)assert.deepEqual(inspect(text),[],text);
console.log('PASS · sentence first choices',examples.length,'protected inputs',clean.length);
// Combine independent clauses so the scorer must recover both without
// bleeding bigram preferences through punctuation.
const clauses=[
    ['지굼어디야','지금 어디야'],['한근입력','한글 입력'],
    ['감사합니디','감사합니다'],['안녕하새요','안녕하세요'],
    ['전통 시잔','전통 시장'],['남은 시잔','남은 시간'],
    ['오눌날씨가졸아요','오늘 날씨가 좋아요'],['한글 를 입력합니디','한글을 입력합니다'],
    ['내일 학교 에 갈께요','내일 학교에 갈게요']
];
let combinations=0;
for(const a of clauses)for(const b of clauses){
    if(a===b)continue;
    const input=a[0]+'. '+b[0]+'!';
    assert.equal(inspect(input)[0],a[1]+'. '+b[1]+'!',input);
    combinations++;
}
assert.equal(inspect('시잔 구겅')[0],'시장 구경');
console.log('PASS · cross-token context and paired clauses',combinations);
