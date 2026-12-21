'use strict';

// Source bytes survive scanning, literals, imports and source metadata.
const assert = require('node:assert/strict');
const {args,exercise,win} = require('./contract_fixture.cjs');
const options = args({level:{type:'string'}});
const {level} = options;
assert(['b','c','g','l'].includes(level));
const header = 'options level'+level+'\n';
const classic = level === 'c';
exercise(options,[__filename],fixture=>{
    function check(stem,source,expected,providers=[]) {
        const bytes = Buffer.from(win ? expected.replaceAll('\n','\r\n') : expected);
        fixture.case(stem,Buffer.from(source),bytes,{classic,name:stem+(classic?'.rexx':'.crexx'),providers});
    }
    check('literal','/* header\0comment */\n'+header+"/* nested /* \0 */ comment */\nsay 'a\0bé'\nsay 'DONE'\nreturn 0\n",
        'a\0bé\nDONE\n');
    if (!classic) {
        check('unicode',header+"值 = '漢🙂'\nsay 值\nreturn 0\n",'漢🙂\n');
        // L routine consumers import a B provider. Authored L sources are reserved for grammars.
        const provider = {filename:'source_provider.crexx', source:(level==='l'?'options levelb\n':header)+
            "namespace source_provider expose get_text\n/* provider\0comment */\nget_text: procedure = .string\nreturn 'i\0m'\n"};
        check('imported',header+'import source_provider\nsay get_text()\nreturn 0\n','i\0m\n',[provider]);
    } else {
        check('lines',header+'/* \0 */\nsay sourceline()\nsay sourceline(2)\nreturn 0\n','5\n/* \0 */\n');
        const provider = {filename:'source_provider.rexx',source:header+"/* provider\0comment */\nreturn 'i\0m'\n",
            flags:['--levelc-routine']};
        check('imported',header+'call source_provider\nsay result\nexit\n','i\0m\n',[provider]);
    }
    for (const [index,eol] of ['\r\n','\r','\n'].entries())
        check('newline'+index,[header.trimEnd(),'/* \0 */',"say 'TAIL'",'/* trailing\0comment */'].join(eol),'TAIL\n');
    fixture.invalid('bad',header+"say 'BEFORE'\n\0\nsay 'AFTER'\n",['bad.crexx:3:','bad.crexx @ 3:'],'bad.crexx');
});
console.log('PASS source data level '+level);
