'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {test} = require('node:test');
const inputs = require('../qa-compiler-inputs.cjs');
const msvc = require('../ci-msvc-atomics-preflight.cjs');

function scratch(t) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(),'compiler inputs '));
    t.after(()=>fs.rmSync(root,{recursive:true}));
    return root;
}
test('Windows paths, multiple imports and an exit-free sibling',()=>{
    const command = String.raw`"D:\seed tools\bin\rxc.exe" -x -o first test.crexx && D:\stage\bin\rxc.exe -i "D:\imports;D:\other imports" -o second test.crexx`;
    assert.deepEqual([...inputs.compilerRoots(command)],[['D:/imports','D:/other imports']]);
});
test('warm files cannot hide missing transitive Ninja dependencies',t=>{
    const root = scratch(t);
    const imports = path.join(root,'private');
    fs.mkdirSync(imports);
    for (const name of ['library.rxbin','rxcexits.rxbin']) fs.writeFileSync(path.join(imports,name),'warm');
    fs.writeFileSync(path.join(root,'input.crexx'),'');
    const arg = '-i "'+imports.split(path.sep).join('/')+'"';
    const compiler = '"/seed tools/bin/rxc"';
    function verify(flags,deps) {
        fs.writeFileSync(path.join(root,'build.ninja'),`rule CUSTOM_COMMAND
  command = ${compiler} ${flags} -o result input.crexx
build exits: phony private/rxcexits.rxbin
build result.rxas: CUSTOM_COMMAND input.crexx ${deps}
`);
        inputs.check(root);
    }
    const both = 'private/library.rxbin || exits';
    verify(arg,both);
    assert.throws(()=>verify(arg,'private/library.rxbin'),/no dependency on rxcexits\.rxbin/);
    assert.throws(()=>verify(arg,'|| exits'),/no dependency on library\.rxbin/);
    assert.throws(()=>verify('',both),/2 missing inputs/);
    assert.throws(()=>verify(arg+' -o another input.crexx && '+compiler+' -n',both),/2 missing inputs/);
    assert.throws(()=>verify('-x',''),/No exit-enabled/);
});
test('MSVC preflight checks both generated targets and refuses an unrelated negative failure',t=>{
    const root = scratch(t);
    const database = path.join(root,'compile_commands.json');
    const rows = ['cri17_attached_provider_control.c','cri17_attached_provider_control.c','test_sustained_vm.c']
        .map((file,index)=>({file,directory:root,output:'obj/'+index+'.obj',
            command:'"C:/Program Files/compiler/cl.exe" /std:c11 /experimental:c11atomics /Foobj/'+index+'.obj /c '+file}));
    fs.writeFileSync(database,JSON.stringify(rows));
    const commands = [];
    msvc.check(root,(command,dir,log)=>{
        assert.equal(dir,root);
        commands.push(command);
        if (command.includes('/experimental:c11atomics')) return 0;
        fs.writeFileSync(log,'C atomic support is not enabled');
        return 1;
    });
    assert.deepEqual(commands,rows.flatMap(({command,output},i)=>{
        const isolated = command.replace(output,'"'+path.join(root,'atomics-preflight',(i+1)+'.obj')+'"');
        return [isolated.replace('/experimental:c11atomics',''),isolated];
    }));
    assert(!fs.existsSync(path.join(root,'obj')));
    assert.throws(()=>msvc.check(root,(_command,_dir,log)=>{
        fs.writeFileSync(log,'unrelated failure');
        return 1;
    }),/negative failed/);
    fs.writeFileSync(database,JSON.stringify(rows.slice(1)));
    assert.throws(()=>msvc.check(root),/expected 2 compile commands/);
    rows[0].command = rows[0].command.replace('/experimental:c11atomics','');
    fs.writeFileSync(database,JSON.stringify(rows));
    assert.throws(()=>msvc.check(root),/must declare both/);
});
test('MSVC private objects retain quoted paths, response arguments and all other switches',()=>{
    for (const arg of ['/Fo"src dir/a.obj"', '"/Fosrc dir/a.obj"', '/Fo "src dir/a.obj"', '-Foobj/a.obj']) {
        const command = 'cl /DVALUE=42 '+arg+' @more.rsp /c a.c';
        assert.equal(msvc.isolateObject(command,'private dir/a.obj'),
            'cl /DVALUE=42 '+(arg.startsWith('-')?'-':'/')+'Fo"private dir/a.obj" @more.rsp /c a.c');
    }
    for (const bad of ['cl /c a.c','cl /Foa /Fob /c a.c'])
        assert.throws(()=>msvc.isolateObject(bad,'other.obj'),/one generated/);
});
