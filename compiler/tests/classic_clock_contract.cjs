'use strict';

const {args,exercise,win} = require('./contract_fixture.cjs');
const pause = win ? 'powershell -NoProfile -NonInteractive -Command "Start-Sleep -Milliseconds 1100"' : 'sleep 1';
const source = `options levelc
start=time('E')
if start <> 0 then exit 81
pair=time('L') || '|' || time('L')
parse var pair first '|' second
if first \\== second then exit 82
before=time('L')
address SYSTEM 'PAUSE'
if rc <> 0 then exit 83
if before == time('L') then exit 84
if time('E') < 0.5 then exit 85
if shared() < 0.5 then exit 86
if private() < 0.5 then exit 87
pair=time('L') || '|' || delayed() || '|' || time('L')
parse var pair first '|' middle '|' last
if first \\== last | first == middle then exit 88
pair=date('B') || '|' || time('L') || '|' || date('B')
parse var pair first '|' middle '|' last
if first \\== last then exit 89
pair=time('R') || '|' || time('E')
parse var pair elapsed '|' restarted
if elapsed < 0.5 | restarted <> 0 then exit 90
/* Condition sampling repeats for an empty loop body. */
start=time('E')
do while time('E') < 0.05
end
say 'PASS: compiled Classic clock lifetime'
exit
shared:
return time('E')
private: procedure
return time('E')
delayed: procedure
address SYSTEM 'PAUSE'
if rc <> 0 then exit 91
return time('L')
`.replaceAll('PAUSE', pause);
exercise(args(),[__filename],fixture=>{
    const expected = Buffer.from('PASS: compiled Classic clock lifetime'+(win?'\r\n':'\n'));
    fixture.case('clock',source,expected,{name:'clock.rexx'});
});
console.log('PASS clock contract');
