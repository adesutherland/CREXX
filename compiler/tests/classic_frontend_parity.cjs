'use strict';

// Standalone Classic compiler/import/assembly/link/runtime preservation.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const {args,tool} = require('./contract_fixture.cjs');
const options = args({source:{type:'string'},work:{type:'string'}});
const bin = path.resolve(options.bindir);
const source = path.resolve(options.source,'compiler/tests/rexx_src');
fs.mkdirSync(options.work,{recursive:true});
const work = fs.mkdtempSync(path.resolve(options.work,'parity-'));
let count = 0;
function directory(...parts) {
    const dir = path.join(work,...parts);
    fs.mkdirSync(dir,{recursive:true});
    return dir;
}
function run(cwd,name,argv,status=0) {
    count++;
    const legacy = tool(bin,name+'-legacy');
    const exe = ['rxc','rxc-c'].includes(name) && fs.existsSync(legacy) ? legacy : tool(bin,name);
    const result = spawnSync(exe,argv,{cwd,maxBuffer:32<<20});
    if (result.error) throw result.error;
    const all = Buffer.concat([result.stdout,result.stderr]);
    assert(result.status === status && (status || !result.stderr.length), exe+' '+argv.join(' ')+'\n'+all.subarray(-1800));
    return status ? all : all.toString('latin1').replaceAll('\r\n','\n');
}
const drivers = ['rxc','rxc-c'];
const fixtures = directory('sources É');
const runtime = ['library','classlib','rxfnsc'].map(name=>path.join(bin,name+'.rxbin'));
function compile(root,name,flags) {
    const lanes = drivers.map(compiler=>{
        const dir = directory(root,compiler);
        run(dir,compiler,[...flags,'-o',path.join(dir,'program'),path.join(fixtures,name+'.rexx')]);
        return dir;
    });
    // Only identical assembly permits sharing the remainder of the pipeline.
    const images = lanes.map(dir=>fs.readFileSync(path.join(dir,'program.rxas')));
    return images[0].equals(images[1]) ? lanes.slice(0,1) : lanes;
}
function execute(dir,flags,libraries) {
    run(dir,'rxas',[...flags,path.join(dir,'program.rxas')]);
    const image = path.join(dir,'linked.rxbin');
    run(dir,'rxlink',['-o',image,path.join(dir,'program.rxbin'),...libraries,...runtime]);
    return run(dir,'rxvm',[image]);
}
try {
    const providers = directory('providers É'), gProviders = directory('G providers É');
    const alias = fs.readFileSync(path.join(source,'levelc_call_alias_provider.crexx'),'utf8');
    const gAlias = alias.replace('options levelb','options levelg');
    for (const [dir,content] of [[providers,alias],[gProviders,gAlias]]) {
        fs.writeFileSync(path.join(dir,'alias.crexx'),content);
        run(dir,'rxc',['-i',bin,'-o',path.join(dir,'alias'),path.join(dir,'alias.crexx')]);
        run(dir,'rxas',[path.join(dir,'alias.rxas')]);
    }
    fs.writeFileSync(path.join(fixtures,'exact.rexx'),"options levelc\nx=1\ns.='base'\ns.x='v'\nsay c2x('a\0b') || ':' || s.x\n");
    for (const name of ['typed','typed_g'])
        fs.writeFileSync(path.join(fixtures,name+'.rexx'),'options levelc\ncall typedentry\nsay result\n');
    for (const name of ['levelc_procedure_unicode.rexx','levelc_expression_precedence.rexx'])
        fs.copyFileSync(path.join(source,name),path.join(fixtures,name));
    const targets = {exact:'610062:v\n',typed:'ALIAS-RESULT\n',typed_g:'ALIAS-RESULT\n',
        levelc_procedure_unicode:'unicode=after\n',levelc_expression_precedence:null};
    for (const [mode,flags] of [['opt',[]],['noopt',['-n']]]) {
        for (const [name,expected] of Object.entries(targets)) {
            const typed = name.startsWith('typed');
            const provider = name==='typed_g'?gProviders:providers;
            const imports = typed?['--import','levelc_call_alias','-s',provider]:[];
            const lanes = compile(path.join(mode,name),name,[...flags,'-i',bin,...imports]);
            const outputs = lanes.map(dir=>{
                const output = execute(dir,flags,typed?[path.join(provider,'alias.rxbin')]:[]);
                const threaded = tool(bin,'rxtvm');
                if ((lanes.length===1 || path.basename(dir)==='rxc-c') && fs.existsSync(threaded) &&
                    fs.realpathSync(threaded)!==fs.realpathSync(tool(bin,'rxvm')))
                    assert.equal(run(dir,'rxtvm',[path.join(dir,'linked.rxbin')]),output);
                if (expected!==null) assert.equal(output,expected);
                return output;
            });
            if (outputs.length===2) assert.equal(outputs[0],outputs[1]);
        }
    }
    // A G compiler materialising typed imports must preserve the parent's
    // explicit policy for finding source-only RXAS dependencies.
    const dir = directory('RXAS providers É');
    const helper = path.join(dir,'extrahelper.rxas');
    fs.writeFileSync(helper,'.globals=0\nhelper() .locals=0 .expose=extrahelper.helper\n'+
        ' .meta "extrahelper.helper"="b" ".string" helper() ""\n ret "RXAS-PROVIDER"\n');
    fs.writeFileSync(path.join(dir,'alias.crexx'),gAlias.replace('import rexxvalue','import rexxvalue\nimport extrahelper')
        .replace("'ALIAS-RESULT'",'helper()'));
    const flags = ['--no-exe-import','--import-rxas','-x','-i',bin,'-i',dir,'-s',dir];
    run(dir,'rxc',[...flags,'-o',path.join(dir,'alias'),path.join(dir,'alias.crexx')]);
    const lanes = compile('rxas-policy','typed_g',[...flags,'--import','levelc_call_alias']);
    run(dir,'rxas',[helper]);
    run(dir,'rxas',[path.join(dir,'alias.rxas')]);
    for (const lane of lanes)
        assert.equal(execute(lane,[],[path.join(dir,'alias.rxbin'),path.join(dir,'extrahelper.rxbin')]),'RXAS-PROVIDER\n');
    const bad = path.join(fixtures,'bad.rexx');
    for (const script of ["options levelc\nif 1 then\n","options levelc\ninterpret 'say 1'\n"]) {
        fs.writeFileSync(bad,script);
        const outputs = drivers.map(name=>run(directory(name),name,['--diagnostics','raw','-i',bin,bad],2));
        assert.deepEqual(outputs[0],outputs[1]);
    }
} finally { fs.rmSync(work,{recursive:true}); }
console.log('Classic standalone parity passes, '+count+' tool commands');
