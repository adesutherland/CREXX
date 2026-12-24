'use strict';

// Enforce the production, research and disposable-output boundaries.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {parseArgs} = require('node:util');
const {values} = parseArgs({options: {'research-compilers': {type: 'boolean'}}});
const research = values['research-compilers'];
const root = path.resolve(__dirname, '../..');
const file = name => path.join(root, name);
const isFile = name => !!fs.statSync(file(name), {throwIfNoEntry: false})?.isFile();
const read = name => fs.readFileSync(file(name), 'utf8');
const files = (dir, recursive) => fs.existsSync(file(dir)) ? fs.readdirSync(file(dir), {recursive})
    .map(rel => dir + '/' + rel.split(path.sep).join('/')).filter(isFile) : [];

for (const name of ['langtools/rxlang.crexx', 'langtools/doc/user-guide.md',
    'langtools/examples/settings.levell', 'langtools/tests/library/ts_llir.crexx']) assert(isFile(name), name);
for (const name of ['langtools/level-l', 'langtools/cli']) assert(!fs.existsSync(file(name)), name);
assert(!read('lib/rxfnsl/rexx/CMakeLists.txt').includes('tinyexpr'));
for (const name of ['tools', 'bootstrap', 'compilers', 'grammar', 'doc', 'examples', 'tests_functional']) {
    const old = file('lib/rxfnsl/' + name);
    assert(!fs.existsSync(old) || fs.readdirSync(old).length === 0, old);
}
for (const owner of ['lib/rxfnsl/rexx', 'langtools/common', 'langtools/rexx']) {
    for (const name of files(owner, false).filter(name => name.endsWith('.crexx')))
        assert(!/^import\s+ll(?:ccompiler|gcompiler|cfrontend|tfrontend|cparse|tparse|test)/m.test(read(name)), name);
}
const owners = [
    ['langtools/compilers/common', /^(?:ll(?:b(?!inmeta$).*|c(?!ore$|omments$).*|g.*|tparse|tfrontend|tir|trxas|test.*)|rxcontract|rxcexits)$/],
    ['langtools/compilers/levelb', /^(?:ll(?:c(?!ore$|omments$).*|g.*|tparse|tfrontend|tir|trxas|test.*)|rxcontract|rxcexits)$/],
    ['langtools/compilers/levelc', /^(?:ll(?:bcompiler|bfront|bgrammar|tparse|tfrontend|tir|trxas|gcompiler|ggrammar|test)|rxcontract|rxcexits)$/],
];
if (research) owners.push(
    ['research/level-l/compilers/typed', /^ll(?:bcompiler|bfront|bgrammar|cparse|cfrontend|cir|crxas|ccompiler|cgrammar|ctarget|test)$/],
    ['research/level-l/compilers/levelg', /^ll(?:bcompiler|bfront|bgrammar|cparse|cfrontend|cir|crxas|ccompiler|cgrammar|test)$/]);
for (const [owner, forbidden] of owners) {
    for (const name of files(owner, owner.startsWith('langtools/')).filter(name => name.endsWith('.crexx'))) {
        const source = read(name);
        for (const [, symbol] of source.toLowerCase().matchAll(/^\s*import\s+(\w+)/gm))
            assert(!forbidden.test(symbol), name + ' imports ' + symbol);
        assert(source.includes('options levelb'), name);
        if (/\/(?:common|levelb)$/.test(owner)) assert(!/\bwordpos\s*\(/i.test(source), name);
    }
}
for (const owner of ['langtools', 'lib/rxfnsl', ...(research ? ['research/level-l'] : [])]) {
    for (const name of files(owner, true)) {
        if (name.split('/').includes('__pycache__')) continue;
        assert(!fs.lstatSync(file(name)).isSymbolicLink(), name);
        assert(!name.split('/').includes('evidence'), name);
        if (/^research\/level-l\/toolchain\/tests\/(?:inliner2-[^/]*|bounded-read\/expected)\.stdout$/.test(name))
            assert(isFile(name.replace(/\.stdout$/, '.rxas')), name);
        else assert(!/\.(?:log|stdout|stderr|timing)$/.test(name), name);
        assert(!['receipt.json', 'manifest.json', 'hashes.json'].includes(path.basename(name)), name);
    }
}
console.log('LEVEL_L_LAYOUT|PASS');
