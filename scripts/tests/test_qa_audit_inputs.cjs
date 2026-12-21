'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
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
