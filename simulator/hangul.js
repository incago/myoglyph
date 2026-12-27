// Each event represents a single accepted symbol, whether from a key or a future recognizer.
(function (root) {
  'use strict';
  const consonants = 'ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎ';
  const vowels = 'ㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣ';
  const first = 'ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ';
  const middle = 'ㅏㅐㅑㅒㅓㅔㅕㅖㅗㅘㅙㅚㅛㅜㅝㅞㅟㅠㅡㅢㅣ';
  const last = ' ㄱㄲㄳㄴㄵㄶㄷㄹㄺㄻㄼㄽㄾㄿㅀㅁㅂㅄㅅㅆㅇㅈㅊㅋㅌㅍㅎ';
  const initialPairs = {ㄱㄱ:'ㄲ', ㄷㄷ:'ㄸ', ㅂㅂ:'ㅃ', ㅅㅅ:'ㅆ', ㅈㅈ:'ㅉ'};
  const vowelPairs = {
    ㅏㅣ:'ㅐ', ㅑㅣ:'ㅒ', ㅓㅣ:'ㅔ', ㅕㅣ:'ㅖ', ㅗㅏ:'ㅘ', ㅗㅐ:'ㅙ', ㅘㅣ:'ㅙ',
    ㅗㅣ:'ㅚ', ㅜㅓ:'ㅝ', ㅜㅔ:'ㅞ', ㅝㅣ:'ㅞ', ㅜㅣ:'ㅟ', ㅡㅣ:'ㅢ'
  };
  const finalPairs = {
    ㄱㄱ:'ㄲ', ㄱㅅ:'ㄳ', ㄴㅈ:'ㄵ', ㄴㅎ:'ㄶ', ㄹㄱ:'ㄺ', ㄹㅁ:'ㄻ', ㄹㅂ:'ㄼ',
    ㄹㅅ:'ㄽ', ㄹㅌ:'ㄾ', ㄹㅍ:'ㄿ', ㄹㅎ:'ㅀ', ㅂㅅ:'ㅄ', ㅅㅅ:'ㅆ'
  };
  const split = Object.fromEntries(Object.entries(finalPairs).map(([pair, c]) => [c, pair]));
  // Keep the original keystrokes to distinguish ㄱ+ㄱ (학교) from a single ㄲ (아까).
  function compose(events) {
    let out = '', lead = '', vowel = '', tail = '', tailKeys = '';
    function flush() {
      if (lead && vowel) {
        out += String.fromCharCode(0xac00 + (first.indexOf(lead)*21 + middle.indexOf(vowel))*28 + last.indexOf(tail));
      } else out += lead || vowel;
      lead = vowel = tail = tailKeys = '';
    }
    for (const c of events) {
      if (middle.includes(c)) {
        if (tail) {
          const pair = tailKeys.length === 2 ? tailKeys : (split[tail] && !'ㄲㅆ'.includes(tail) ? split[tail] : tail);
          tail = pair.slice(0, -1);
          flush();
          lead = pair.at(-1);
        } else if (vowel) {
          if (vowelPairs[vowel + c]) { vowel = vowelPairs[vowel + c]; continue; }
          flush();
        }
        vowel = c;
      } else if (first.includes(c)) {
        if (lead && vowel && !tail && last.includes(c)) {
          tail = tailKeys = c;
        } else if (tail && finalPairs[tail + c]) {
          tailKeys = tail + c;
          tail = finalPairs[tailKeys];
        } else if (lead && !vowel && initialPairs[lead + c]) {
          lead = initialPairs[lead + c];
        } else {
          flush();
          lead = c;
        }
      } else {
        // An explicit boundary disambiguates double initials after a vowel.
        flush();
        if (c !== '|') out += c;
      }
    }
    flush();
    return out;
  }
  const keys = Object.fromEntries(Array.from('qwertyuiopasdfghjklzxcvbnm', (k,i) => [k,'ㅂㅈㄷㄱㅅㅛㅕㅑㅐㅔㅁㄴㅇㄹㅎㅗㅓㅏㅣㅋㅌㅊㅍㅠㅜㅡ'[i]]));
  const shifted = {q:'ㅃ', w:'ㅉ', e:'ㄸ', r:'ㄲ', t:'ㅆ', o:'ㅒ', p:'ㅖ'};
  const examples = ['ㅎㅏㄴㄱㅡㄹ', 'ㅇㅏㄴㄴㅕㅇㅎㅏㅅㅓㅣㅇㅛ', 'ㄱㅗㅁㅏㅇㅜㅓ', 'ㅈㅗㅎㅇㅡㄴ ㅎㅏㄹㅜ'];
  function sequence(random = Math.random) {
    const list = Array.from(consonants + vowels);
    for (let i=list.length-1; i>0; i--) {
      const j = Math.floor(random() * (i+1));
      [list[i],list[j]] = [list[j],list[i]];
    }
    return list;
  }
  const api = {compose, consonants, vowels, keys, shifted, examples, sequence};
  if (typeof module !== 'undefined') module.exports = api;
  else root.Hangul = api;
})(globalThis);
