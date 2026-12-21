'use strict';

// Level C byte ordinals, explicit Unicode algorithms and encoded streams.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {args,run,tool} = require('./contract_fixture.cjs');
const options = args({vm:{type:'string',default:'rxvm'}});
assert(['rxvm','rxbvm','rxtvm'].includes(options.vm));
const bin = path.resolve(options.bindir);
const work = fs.mkdtempSync(path.join(os.tmpdir(),'crexx-unicode-contract-'));
const file = (...names)=>path.join(work,...names);
const literal = text=>"'"+text.replaceAll("'","''")+"'";
const flags = options.noopt ? ['-n'] : [];
let count = 0;
function invoke(name,argv,settings) {
    count++;
    return run([tool(bin,name),...argv],work,settings);
}
function execute(stem,source,{status=0,input,classic=true,raw=false,extra=[]}={}) {
    const dir = file(stem);
    fs.mkdirSync(dir);
    const output = path.join(dir,'program');
    const script = output+(classic?'.rexx':'.crexx');
    fs.writeFileSync(script,source);
    invoke('rxc',[...flags,'-s',work,'-i',bin,'-o',output,script]);
    let image = output+'.rxbin';
    invoke('rxas',['-o',image,output]);
    let libraries = ['library','classlib','rxfnsc','rxfnsg'].map(name=>path.join(bin,name+'.rxbin')).concat(extra);
    if (options.linked) {
        const linked = output+'_image.rxbin';
        invoke('rxlink',['-o',linked,image,...libraries]);
        image = linked;
        libraries = [];
    }
    const bytes = invoke(options.vm,[image,...libraries],{status,input});
    return raw ? bytes : new TextDecoder('utf-8',{fatal:true}).decode(bytes).replaceAll('\r\n','\n');
}
function check(stem,source,expected,settings) {
    const actual = execute(stem,source,settings);
    assert.deepEqual(actual,expected,stem+' unexpected output\n'+actual);
}

try {
    const fixture = name=>fs.readFileSync(path.join(__dirname,'rexx_src',name),'utf8').replaceAll('\r\n','\n');
    for (const name of ['levelc_unicode_symbols','levelc_unicode_services'])
        check(name,fixture(name+'.rexx'),fixture(name+'.expected'));
    const all = Buffer.from(Array.from({length:256},(_,i)=>i));
    const hex = all.toString('hex').toUpperCase();
    check('ordinals',`options levelc
all=xrange()
copy=reverse(reverse(all))
parse value copy with 1 whole 257 tail
say length(all) length(whole) length(tail)
say c2x(whole)
say c2x(bitand(all,copies('FF'x,256)))=c2x(all)
say c2x(bitor(all,copies('00'x,256)))=c2x(all)
say c2x(bitxor(all,copies('00'x,256)))=c2x(all)
say c2x(substr(all,129,128))
do n=0 to 255
 if c2d(d2c(n))<>n then exit 90
end
say 'ordinals'
say length('00FF'x || '🙂')
say translate('🙂é漢','漢🙂é','🙂é漢')
say substr('a🙂漢é',2,2) pos('é','a🙂漢é') reverse('a🙂漢é')
say 'é' == 'é'
exit
`,'256 256 0\n'+hex+'\n1\n1\n1\n'+hex.slice(256)+'\nordinals\n3\n漢🙂é\n🙂漢 4 é漢🙂a\n0\n');
    check('case_width',`options levelc
ſ=11
ı=12
ɐ=13
say s i Ɐ
say value('ſ') value('ı') value('ɐ')
say symbol('ɐ') datatype('ɐ','S')
signal value 'ſTOP'
exit 99
stop:
say 'width'
call ɐlabel
exit
ⱯLABEL:
say 'call'
return
`,'11 12 13\n11 12 13\nVAR 1\nwidth\ncall\n');
    const provider = file('变量');
    fs.writeFileSync(provider+'.rexx',"options levelc\nɐ='provider'\nsay value('ɐ') symbol('ɐ') length('🙂')\nreturn\n");
    invoke('rxc',[...flags,'--levelc-routine','-i',bin,'-o',provider,provider+'.rexx']);
    invoke('rxas',['-o',provider+'.rxbin',provider]);
    check('unicode_import',"options levelc\ncall 变量\nsay 'imported'\nexit\n",'provider VAR 1\nimported\n',{extra:[provider+'.rxbin']});
    const calls = ["c2x('€')","c2d('€')","bitand('a','€')","bitor('€')","bitxor('a','b','€')","xrange('€','€')",
        "decode('€')","encode('€','Latin1')","decode('FF'x,'UTF-8')"];
    for (const [i,call] of calls.entries())
        check('byte_error_'+i,"options levelc\nsignal on syntax name caught\nsay "+call+"\nexit 99\ncaught:\nsay rc sigl condition('E')\nexit\n",'23 3 23.1\n');
    const output = execute('untrapped',"options levelc\nsay c2x('€')\n",{status:28});
    assert(output.includes('RXC-LC-23.1') && output.includes('program.rexx:2:'),output);
    check('replacement_omission',`options levelc
say c2x(encode('€','ASCII','?' ))
say decode('FF41'x,'UTF-8','?')
say graphemesubstr('a',1,3,'🙂')
say graphemesubstr('a',1,, '🙂')
say isencodingsupported('not-an-encoding')
exit
`,'3F\n?A\na🙂🙂\na\n0\n');

    const raw = file('raw.dat'), encoded = file('encoded.dat'), malformed = file('malformed.dat');
    fs.writeFileSync(malformed,Buffer.from([255]));
    // Exercise a forward-slash spelling on both Windows hosts. QUALIFY must return a native path.
    const rawInput = raw.split(path.sep).join('/');
    check('streams',`options levelc
raw=${literal(rawInput)}
encoded=${literal(encoded)}
say stream(raw,'C','OPEN WRITE REPLACE')
say charout(raw,xrange())
say stream(raw,'C','QUERY WRITE POSITION')
say stream(raw,'C','CLOSE')
say stream(raw,'C','OPEN BOTH')
say chars(raw)
say c2x(charin(raw,1,256))
say chars(raw)
say stream(raw,'C','QUERY READ POSITION')
say charout(raw,'AB',2)
say c2x(charin(raw,1,4))
say length(charin(raw,9223372036854775807,0))
say charout(raw,,9223372036854775807)
say stream(raw,'C','QUERY WRITE POSITION')
say charout(raw)
say stream(encoded,'C','OPEN WRITE REPLACE ENCODING CP1252 CODEPOINTS')
say stream(encoded,'C','QUERY ENCODING NAME')
say lineout(encoded,'€é')
say charout(encoded)
say stream(encoded,'C','OPEN READ ENCODING Windows-1252')
say chars(encoded) lines(encoded)
say linein(encoded)
say chars(encoded) lines(encoded)
say stream(encoded,'C','CLOSE')
say qualify(raw)
exit
`,'READY:\n0\n257\nREADY:\nREADY:\n256\n'+hex+
        '\n0\n257\n0\n00414203\n0\n0\n9223372036854775807\n0\nREADY:\nWindows-1252\n0\n0\nREADY:\n3 1\n€é\n0 0\nREADY:\n'+raw+'\n');
    assert.deepEqual(fs.readFileSync(raw),Buffer.concat([Buffer.from([0,65,66,3]),all.subarray(4)]));
    assert.deepEqual(fs.readFileSync(encoded),Buffer.from([128,233,10]));
    for (const codec of ['UTF-8','UTF-16LE','UTF-16BE','UTF-32LE','UTF-32BE','ASCII','Latin1','Windows-1252','IBM437','IBM850','IBM1047']) {
        const filename = file(codec+'.dat');
        const text = codec === 'ASCII' ? 'A\0B' : 'é\0B';
        check('codec_'+codec,`options levelc
file=${literal(filename)}
say stream(file,'C','OPEN WRITE REPLACE ENCODING ${codec}')
say charout(file,${literal(text)})
say lineout(file,'Z')
say charout(file)
say stream(file,'C','OPEN READ ENCODING ${codec}')
say length(linein(file))
say charin(file,1,3) == ${literal(text)}
say stream(file,'C','QUERY READ POSITION')
say stream(file,'C','CLOSE')
exit
`,'READY:\n0\n0\n0\nREADY:\n4\n1\n4\nREADY:\n');
    }
    // The read, after a successful OPEN, performs strict validation.
    check('strict_stream',`options levelc
signal on syntax name caught
say stream(${literal(malformed)},'C','OPEN READ ENCODING UTF-8')
say linein(${literal(malformed)})
exit 99
caught:
say rc condition('E')
exit
`,'READY:\n23 23.1\n');
    check('replacement_stream',`options levelc
say stream(${literal(malformed)},'C','OPEN READ ENCODING UTF-8 ERROR REPLACE')
say linein(${literal(malformed)})
say stream(${literal(malformed)},'C','QUERY ENCODING ERROR')
exit
`,'READY:\n�\nREPLACE\n');
    check('default_transport',`options levelc
say stream('','C','OPEN READ ENCODING UTF-16LE')
say charin(,,1)
say linein()
say linein()
say chars()
exit
`,'READY:\n🙂\ntail\n漢\n1\n',{input:Buffer.from('🙂tail\r\n漢\n','utf16le')});
    check('notready',`options levelc
signal on notready name caught
say linein(${literal(file('missing','absent.dat'))})
exit 99
caught:
say condition('C') (condition('D') == ${literal(file('missing','absent.dat'))}) sigl
exit
`,'NOTREADY 1 3\n');
    check('parse_linein',`options levelc
say stream('','C','OPEN READ ENCODING UTF-8')
parse linein value
say value length(value)
exit
`,'READY:\né🙂 2\n',{input:Buffer.from('é🙂\n')});
    check('call_notready',`options levelc
handled=0
call on notready name caught
say '[' || linein(${literal(file('missing','absent.dat'))}) || ']'
say handled
exit
caught:
handled=handled+1
say condition('C') condition('I') sigl
return
`,'[]\nNOTREADY CALL 4\n1\n');
    check('console_default',`options levelc
parse linein value
say value length(value)
exit
`,'é🙂 2\n',{input:Buffer.from('é🙂\n')});
    check('console_raw',`options levelc
say stream('','C','OPEN READ ENCODING BYTE')
say c2x(charin(,,256))
exit
`,'READY:\n'+hex+'\n',{input:all});
    const consoleOutput = execute('console_output',`options levelc
say stream('','C','OPEN WRITE ENCODING CP1252')
say stream('','C','QUERY ENCODING')
say charout(,'€')
say stream('','C','QUERY WRITE POSITION')
say stream('','C','CLOSE')
say stream('')
exit
`,{raw:true});
    assert.equal(consoleOutput.toString('latin1').replaceAll('\r\n','\n'),'READY:\nWindows-1252\n\x800\n2\nREADY:\nUNKNOWN\n');
    const lines_file = file('lines.dat');
    fs.writeFileSync(lines_file,'a\r\nb\rc\nlast');
    check('line_edges',`options levelc
file=${literal(lines_file)}
say stream(file,'C','OPEN BOTH')
say lines(file) chars(file)
say lines(file,'C') chars(file,'I') (qualify() == '')
say '[' || linein(file,,0) || ']'
say linein(file) c2x(linein(file)) linein(file)
say lines(file) chars(file)
say '[' || linein(file) || ']'
say stream(file)
say linein(file,2) stream(file,'C','QUERY READ POSITION')
say stream(file,'C','QUERY EXISTS') == qualify(file)
say stream(${literal(file('absent.dat'))},'C','QUERY EXISTS') == ''
say charout(file,,5) stream(file,'C','QUERY WRITE POSITION')
say lineout(file,,2) stream(file,'C','QUERY WRITE POSITION')
say lineout(file,'Z',2)
say c2x(charin(file,1,11))
exit
`,'READY:\n3 11\n3 1 1\n[]\na 620D63 last\n0 0\n[]\nNOTREADY\nb\rc 8\n1\n1\n0 5\n0 4\n0\n610D0A5A0A630A6C617374\n');
    const commands = ['BOGUS','QUERY BOGUS','OPEN ENCODING BOGUS','OPEN ERROR BOGUS'];
    for (const [i,command] of commands.entries())
        check('command_error_'+i,`options levelc\nsignal on syntax name caught\nsay stream('unopened','C',${literal(command)})\nexit 99\ncaught:\nsay rc sigl\nexit\n`,'40 3\n');
    check('nul_name',"options levelc\nsignal on syntax name caught\nsay charin('a' || '00'x || 'b')\nexit 99\ncaught:\nsay rc sigl\nexit\n",'40 3\n');
    for (const [stem,call,code,input] of [['transient_position',"charin('',1)",'40.42',Buffer.from('a\n')],
        ['line_count_error',"linein('',,2)",'40.39'],['unicode_option_error',"encode('a','BOGUS')",'40']])
        check(stem,"options levelc\nsignal on syntax name caught\nsay "+call+"\nexit 99\ncaught:\nsay rc sigl condition('E')\nexit\n",'40 3 '+code+'\n',{input});
    for (const encoding of ['ASCII','BYTE']) {
        const filename = file('atomic-'+encoding+'.dat');
        fs.writeFileSync(filename,'AB');
        check('atomic_'+encoding,`options levelc
signal on syntax name caught
file=${literal(filename)}
say stream(file,'C','OPEN BOTH ENCODING ${encoding}')
say charout(file,'€',1)
exit 99
caught:
say rc sigl condition('E')
say stream(file,'C','QUERY WRITE POSITION')
exit
`,'READY:\n23 5 23.1\n3\n');
        assert.deepEqual(fs.readFileSync(filename),Buffer.from('AB'));
    }
    const bom = file('bom.dat');
    fs.writeFileSync(bom,'\uFEFFA');
    check('bom',`options levelc\nsay stream(${literal(bom)},'C','OPEN READ ENCODING UTF-8')\nsay length(charin(${literal(bom)},,2))\nsay charin(${literal(bom)},1,1) == '\uFEFF'\nexit\n`,'READY:\n2\n1\n');
    check('radix_validator_parity',`options levelb
import rexxvalue
import rexxclassicconfig
import rexxclassicbifs
import rexxclassicdatatype
import rexxclassicencoding
import rexxclassicbifx2c
import rexxclassicbifx2b
import rexxclassicbifx2d
import rexxclassicbifb2x
config = .RexxClassicConfig('UTF8')
call config.setTextDatatypeDigits('٠١٢٣٤٥٦٧٨٩')
call config.setTextOtherBlanks('·')
args = .RexxValue[]
exists = .int[]
exists[1] = 1
args[1] = .RexxValue('٠١·٠٢')
context = .RexxBifCallContext('X2C')
call context.setConfig(reference config)
call context.setArguments(args,exists)
result = rexxclassicbif_x2c(reference context)
say rexxclassic_bytes_to_hex(result.asBinary()) context.hasError()
context = .RexxBifCallContext('X2B')
call context.setConfig(reference config)
call context.setArguments(args,exists)
result = rexxclassicbif_x2b(reference context)
say result.asString() context.hasError()
args[1] = .RexxValue('٠١')
context = .RexxBifCallContext('X2D')
call context.setConfig(reference config)
call context.setArguments(args,exists)
result = rexxclassicbif_x2d(reference context)
say result.asString() context.hasError()
args[1] = .RexxValue('٠٠٠١·٠٠١٠')
context = .RexxBifCallContext('B2X')
call context.setConfig(reference config)
call context.setArguments(args,exists)
result = rexxclassicbif_b2x(reference context)
say result.asString() context.hasError()
byte_config = .RexxClassicConfig()
call byte_config.setByteDatatypeDigits('80818283848586878889'x as .binary)
call byte_config.setByteOtherBlanks('09'x as .binary)
args[1] = .RexxValue.fromBinary('8081098082'x as .binary)
context = .RexxBifCallContext('X2C')
call context.setConfig(reference byte_config)
call context.setArguments(args,exists)
result = rexxclassicbif_x2c(reference context)
say rexxclassic_bytes_to_hex(result.asBinary()) context.hasError()
return 0
`,'0102 0\n0000000100000010 0\n1 0\n12 0\n0102 0\n',{classic:false});
    check('ownership_byte_policy',`options levelb
import rexxpool
import rexxclassicstream
old = .RexxVariablePool()
modern = .RexxVariablePool(1)
say old.normalizeName('ſ') modern.normalizeName('ſ')
first = .RexxClassicStream(${literal(encoded)},'READ','Windows-1252')
second = .RexxClassicStream(${literal(encoded)},'READ','Windows-1252')
say first.readCharacters(-1,1) second.readCharacters(-1,1)
say first.readCharacters(-1,1)
say first.readPosition() second.readPosition()
alias = first
call alias.close()
say first.ready() second.ready()
say second.readCharacters(-1,1)
return 0
`,'ſ S\n€ €\né\n3 2\n0 1\né\n',{classic:false});
    const invalid = file('invalid_import');
    fs.mkdirSync(invalid);
    fs.writeFileSync(path.join(invalid,'bad.crexx'),"options levelb\nnamespace bad expose letter\nconstant data='00'x\nletter: procedure=.int\nreturn 1\n");
    fs.writeFileSync(path.join(invalid,'main.crexx'),"options levelb\nimport bad\nsay letter()\n");
    const diagnostic = invoke('rxc',['--no-exe-import','-i',bin,'-o',path.join(invalid,'main'),path.join(invalid,'main.crexx')],{status:2}).toString();
    assert(diagnostic.includes('CONSTANT_OUTSIDE_ROUTINE') && diagnostic.includes('bad.crexx @ 3:1'),diagnostic);
} finally { fs.rmSync(work,{recursive:true}); }
console.log('PASS Classic Unicode contract ('+count+' commands)');
