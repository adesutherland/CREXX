'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {groups} = require('../qa-plan.cjs');
const {audit,roots} = require('../qa-audit-inputs.cjs');

function sample() {
    const root = path.resolve(__dirname,'../..');
    const build = path.join(root,'generated-fixture');
    const name = 'bin/librxbin.a';
    const unit = 'objects/rxcore.o';
    const generated = 'generated/catalog.h';
    const edges = new Map([
        [name,{main:name,inputs:[unit]}],
        [unit,{main:unit,inputs:[path.join(root,'binutils/rxcore_bindings.c'),generated]}],
        [generated,{main:generated,inputs:[path.join(root,'binutils/include/rxops.h')]}]
    ]);
    const headers = new Map([[unit,[path.join(root,'interpreter/rxvminvoke.h'),
        path.join(root,'interpreter/rxvmparse_bindings.h'),generated,
        path.join(build,'configured.h'),path.resolve(root,'../host-sdk/include.h')]]]);
    return {root,build,data:{edges,headers},targets:{foundation:[name]}};
}

test('native audit follows generated inputs and declared and discovered dependencies',()=>{
    const request = sample();
    assert.deepEqual(audit(request),{foundation:{edges:3,sources:2,dependencies:2}});
    for (const missing of ['binutils/rxcore_bindings.c','interpreter/rxvminvoke.h','binutils/include/rxops.h']) {
        const owners = name=>name===missing?new Set(['vm']):groups(name);
        assert.throws(()=>audit({...request,owners}),error=>error.message.includes('foundation does not key '+missing));
    }
});
test('admitted native objects retain their recorded headers when Ninja did no work',()=>{
    const request = sample();
    const imported = Object.fromEntries([...request.data.headers].map(([name,headers])=>[name,{headers}]));
    request.data.headers.clear();
    assert.throws(()=>audit(request),/no compiler dependency records/);
    assert.equal(audit({...request,sourcesOnly:true}).foundation.dependencies,0);
    assert.equal(audit({...request,imported}).foundation.dependencies,2);
    imported['objects/rxcore.o'].headers.push(path.join(request.root,'driver/unknown.h'));
    assert.throws(()=>audit({...request,imported}),/foundation does not key driver\/unknown\.h/);
});
test('relocated cached headers still require the owning package to key each source',()=>{
    const request = sample();
    request.data.headers.clear();
    const headers = ['<SOURCE>/interpreter/rxvminvoke.h','<SOURCE>/rxpa/crexxpa.h','generated/catalog.h'];
    const imported = {'objects/rxcore.o':{headers}};
    assert.deepEqual(audit({...request,imported}).foundation,{edges:3,sources:2,dependencies:2});
    assert.ok(!groups('rxpa/RXPluginFunction.cmake').has('foundation'));
    headers.push('<SOURCE>/driver/unknown.h');
    assert.throws(()=>audit({...request,imported}),/foundation does not key driver\/unknown\.h/);
});
test('replayed custom recipe metadata is distinct from compiler dependencies',()=>{
    const request = sample();
    request.data.edges.get('generated/catalog.h').rule = 'CUSTOM_COMMAND';
    const headers = ['<SOURCE>/scripts/qa-forge.cjs'];
    const imported = {'generated/catalog.h':{headers}};
    assert.deepEqual(audit({...request,imported}),audit(request));
    headers.push('<SOURCE>/driver/unknown.h');
    assert.throws(()=>audit({...request,imported}),/does not key driver\/unknown.h/);
    headers.pop();
    request.data.headers.get('objects/rxcore.o').push('<SOURCE>/driver/missing');
    assert.throws(()=>audit({...request,imported}),/does not key driver\/missing/);
});
test('missing selections fail, restored library copy boundaries have no native owner',()=>{
    const request = sample();
    assert.throws(()=>audit({...request,targets:{}}),/no package roots/);
    assert.throws(()=>audit({...request,targets:{foundation:['unknown']}}),/no native inputs/);
    request.data.edges.set('bin/classlib.rxbin',{main:'bin/classlib.rxbin',inputs:['restored/classlib.rxbin']});
    request.targets.libraries = ['bin/classlib.rxbin'];
    assert.equal(audit(request).libraries.sources,0);
});
test('MSVC, MinGW and Unix tool and archive spellings stay distinct',()=>{
    assert.deepEqual(roots('windows-msvc').foundation,['bin/platform.lib','bin/rxbin.lib']);
    assert(!roots('windows-msvc').vm.includes('bin/rxtvm.exe'));
    assert(roots('windows-mingw').vm.includes('bin/rxtvm.exe'));
    assert(roots('windows-mingw').foundation.includes('bin/librxbin.a'));
    assert(roots('macos-arm64').vm.includes('bin/rxtvm'));
});
test('symlinked and physical source/build aliases (/var vs /private/var) resolve consistently',t=>{
    const scratch = fs.mkdtempSync(path.join(os.tmpdir(),'crexx-audit-realpath-'));
    t.after(()=>fs.rmSync(scratch,{recursive:true}));
    const physicalRoot = path.join(fs.realpathSync.native(scratch),'physical-src');
    const aliasRoot = path.join(scratch,'alias-src');
    const buildDir = path.join(scratch,'build');
    fs.mkdirSync(path.join(physicalRoot,'binutils/include'),{recursive:true});
    fs.mkdirSync(path.join(physicalRoot,'interpreter'),{recursive:true});
    fs.mkdirSync(buildDir,{recursive:true});
    fs.writeFileSync(path.join(physicalRoot,'binutils/rxcore_bindings.c'),'int x;\n');
    fs.writeFileSync(path.join(physicalRoot,'binutils/include/rxops.h'),'/* ops */\n');
    fs.writeFileSync(path.join(physicalRoot,'interpreter/rxvminvoke.h'),'/* invoke */\n');
    fs.symlinkSync(physicalRoot,aliasRoot,'dir');

    const name = 'bin/librxbin.a', unit = 'objects/rxcore.o';
    const edges = new Map([
        [name,{main:name,inputs:[unit]}],
        [unit,{main:unit,inputs:[path.join(aliasRoot,'binutils/rxcore_bindings.c')]}]
    ]);
    const headers = new Map([[unit,[
        path.join(aliasRoot,'binutils/include/rxops.h'),
        path.join(aliasRoot,'interpreter/rxvminvoke.h')
    ]]]);
    assert.deepEqual(audit({root:physicalRoot,build:buildDir,data:{edges,headers},targets:{foundation:[name]}}),
        {foundation:{edges:2,sources:1,dependencies:2}});
    assert.deepEqual(audit({root:aliasRoot,build:fs.realpathSync.native(buildDir),data:{edges,headers},targets:{foundation:[name]}}),
        {foundation:{edges:2,sources:1,dependencies:2}});
});
