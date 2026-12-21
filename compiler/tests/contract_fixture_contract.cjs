'use strict';

// Prepare and exercise isolated direct, linked and fresh consumers. Refuse
// stale or interrupted publication without silently falling back to a build.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {args,Fixture,win} = require('./contract_fixture.cjs');
const options = args({work:{type:'string'}});
fs.mkdirSync(options.work,{recursive:true});
const root = fs.mkdtempSync(path.resolve(options.work,'contract-fixture-'));
const provider = {filename:'fixture_provider.crexx',flags:['-x'],
    source:Buffer.from("options levelb\nnamespace fixture_provider expose get_text\n/* provider\0comment */\nget_text: procedure = .string\nreturn 'i\0m'\n")};

function bytes(fixture,auxiliary=provider) {
    const source = Buffer.from('/* header\0comment */\noptions levelb\nimport fixture_provider\nsay get_text()\nreturn 0\n');
    fixture.case('bytes',source,Buffer.from(win?'i\0m\r\n':'i\0m\n'),{classic:false,name:'bytes.crexx',providers:[auxiliary]});
}
function inventory(fixture) {
    fixture.case('string',"options levelc\nsay 'STRING'\nexit\n",'STRING\n');
    bytes(fixture);
}
function consume(extra={},cases=inventory) {
    const directory = extra.fresh ? path.join(root,'fresh') : root;
    fs.mkdirSync(directory,{recursive:true});
    new Fixture({...options,'fixture-dir':extra.fresh?null:root,...extra},directory,[__filename]).exercise(cases);
}
function refuse(name,replace) {
    const file = path.join(root,name);
    const contents = fs.readFileSync(file);
    if (replace) fs.writeFileSync(file,replace(contents));
    else fs.unlinkSync(file);
    assert.throws(()=>consume(),/Missing\/stale/);
    fs.writeFileSync(file,contents);
}
try {
    consume({prepare:true});
    consume();
    consume({linked:true});
    consume({linked:true,fresh:true});
    const image = path.join('noopt','bytes','program.rxbin');
    refuse(path.join('prepared',image));
    refuse('prepared/manifest.json');
    refuse('prepared/manifest.json',saved=>{
        const partial = JSON.parse(saved);
        delete partial.artifacts[image];
        return JSON.stringify(partial);
    });
    refuse('sources/bytes/fixture_provider.crexx',bytes=>Buffer.concat([bytes,Buffer.from('/* changed provider */\n')]));
    for (const auxiliary of [{...provider,flags:[]},{...provider,source:Buffer.concat([provider.source,Buffer.from('\n')])}])
        assert.throws(()=>consume({},fixture=>bytes(fixture,auxiliary)),/source\/mode mismatch/);
    consume();
    const obsolete = path.join(root,'sources/bytes/obsolete_provider.crexx');
    fs.writeFileSync(obsolete,provider.source);
    assert.throws(()=>consume(),/Missing\/stale/);
    consume({prepare:true});
    assert(!fs.existsSync(obsolete));
    consume();
} finally { fs.rmSync(root,{recursive:true}); }
console.log('CONTRACT_FIXTURE|PASS');
