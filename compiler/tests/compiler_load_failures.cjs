'use strict';

// An isolated compiler must fail loudly when its certified exits cannot load.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const names = ['rxc','rxas','vm','library','exits','work'];
const {values} = parseArgs({options:Object.fromEntries(names.map(key=>[key,{type:'string'}]))});
for (const name of names) values[name] = path.resolve(values[name]);
fs.mkdirSync(values.work,{recursive:true});
const cwd = fs.mkdtempSync(path.join(values.work,'isolated-'));
const file = name=>path.join(cwd,name);
const exe = file(path.basename(values.rxc));
const source = file('main.crexx');
function invoke(command,args,success=true,diagnostic,optional) {
    const env = {...process.env};
    delete env.RXCP_EXIT_MODULE;
    if (optional) env.RXCP_EXIT_MODULE = optional;
    const result = spawnSync(command,args,{cwd,env,encoding:'utf8'});
    if (result.error) throw result.error;
    const details = command+' '+args.join(' ')+'\n'+result.stdout+result.stderr;
    assert(result.status !== null && (result.status === 0) === success,details);
    if (diagnostic) assert(result.stderr.includes(diagnostic),details);
    return result.stdout.replaceAll('\r\n','\n');
}
function compile(stem,success,diagnostic,optional) {
    invoke(exe,['-i',cwd,'-o',file(stem),source],success,diagnostic,optional);
    if (!success) assert(!fs.existsSync(file(stem+'.rxas')),'failed compilation emitted output');
}
try {
    fs.copyFileSync(values.rxc,exe);
    fs.writeFileSync(source,'options levelb\nsay "before"\nparse "hello" word\nsay word\nsay "after"\n');
    compile('missing_library',false,'EXIT_MODULE_LOAD_ERROR');
    fs.writeFileSync(file('library.rxbin'),'not an RXBIN file');
    compile('invalid_library',false,'EXIT_MODULE_LOAD_ERROR');
    fs.copyFileSync(values.library,file('library.rxbin'));
    compile('missing_exits',false,'Failed to load certified exit');
    fs.copyFileSync(values.exits,file('rxcexits.rxbin'));
    compile('working',true);
    compile('optional_missing',true,'continuing with certified exits only','absent_optional');
    for (const stem of ['working','optional_missing']) {
        invoke(values.rxas,['-o',file(stem),file(stem+'.rxas')]);
        assert.deepEqual(invoke(values.vm,[file(stem+'.rxbin')]).replace(/\n$/,'').split('\n'),['before','hello','after']);
    }
    fs.writeFileSync(source,'options levelb\nimport broken\nsay unknown()\n');
    fs.writeFileSync(file('broken.rxbin'),'bad import bytes');
    invoke(exe,['-x','-i',cwd,'-o',file('broken'),source],false,'RXBIN_IMPORT_READ_ERROR');
    assert(!fs.existsSync(file('broken.rxas')));
} finally { fs.rmSync(cwd,{recursive:true}); }
console.log('PASS mandatory and optional exit loads, real PARSE and malformed imports');
