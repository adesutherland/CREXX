'use strict';

// Follow the receiver and field references in prepared-reader RXAS. The
// handwritten windows exercise the checker independently of built register
// numbers. Functional recognition and reference expiry have their own tests.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {isDeepStrictEqual: same} = require('node:util');
const clean = name => name?.replace(/^§+/, '');
function instruction(line) {
    const m = /^\s*([a-z][a-z0-9]*)\s+(.+)$/.exec(line);
    return m && [m[1], ...m[2].split(',').map(s => s.trim())];
}
const ops = body => body.map(instruction).filter(Boolean);
const calls = body => new Set(ops(body).filter(([op]) => /^(?:setflags)?(?:swap)?call[1-4]?$/.test(op))
    .flatMap(row => row.slice(1).filter(arg => arg.endsWith('()')).map(arg => clean(arg).slice(0, -2))));
const reads = (row, owner, index) => row.length === 4 && row[0] === 'attrlink' && row[2] === owner && row[3] === index;
const addresses = (rows, field) => new Set(rows.filter(row => reads(row, 'a1', field)).map(row => row[1]));

function bindsOwner(rows, owner, index) {
    let instance;
    const handles = new Set(['a1']);
    for (const [i, row] of rows.entries()) {
        const [op, dest, src] = row;
        if (op === 'objtype' && row.length === 3 && src === '"' + owner + '"') instance = dest;
        if (reads(row, instance, index)) {
            const next = rows[i+1];
            return next?.[0] === 'copy' && next.length === 3 && next[1] === dest && handles.has(next[2]);
        }
        if (op === 'copy' && row.length === 3 && handles.has(src)) handles.add(dest);
        else handles.delete(dest);
    }
    return false;
}

// A reference handle may be copied. A copy of its dereferenced owner is
// a whole-value snapshot, including when reached via an anchored field.
function copiesOwner(rows, field) {
    const owners = new Set(field ? [] : ['a1']), refs = new Set();
    for (const row of rows) {
        const [op, dest, src] = row;
        const owner = owners.has(src), ref = refs.has(src);
        if (op === 'copy' && row.length === 3) {
            if (owner) return true;
            if (field) owners.delete(dest);
            if (ref) refs.add(dest);
            else refs.delete(dest);
        } else if (op === 'unlink' || op === 'unlinkbr') {
            owners.delete(dest);
            refs.delete(dest);
        } else if (field && op === 'attrlink' && row.length === 4) {
            owners.delete(dest);
            refs.delete(dest);
            if (reads(row, 'a1', field)) owners.add(dest);
        } else if (op === 'refmake' && row.length === 3) {
            if (field) owners.delete(dest);
            refs.delete(dest);
            if (owner) refs.add(dest);
        } else if (op === 'reflink' && row.length === 3) {
            owners.delete(dest);
            if (field) refs.delete(dest);
            if (ref) owners.add(dest);
        }
    }
    return false;
}

function regions(body, field, cold = false) {
    const result = [];
    for (const [i, line] of body.entries()) {
        const row = instruction(line);
        if (!row || !/^r\d+$/.test(row[1]) || (!reads(row, 'a1', field) &&
            !same(row, ['attrgeti', row[1], field, 'a1']))) continue;
        const flag = row[1];
        let predicate = flag, zero = '0', compared = false;
        for (let j = i + 1; j < body.length; j++) {
            const step = instruction(body[j]);
            if (!step) continue;
            const [op, dest] = step;
            if (cold && !compared) {
                if (same(step, ['load', dest, '0']) && zero === '0' && dest !== flag) {
                    zero = dest;
                    continue;
                }
                if (same(step, ['ieq', dest, flag, zero])) {
                    predicate = dest;
                    compared = true;
                    continue;
                }
                if (!same(step, ['bne', dest, flag, zero])) break;
            } else {
                if (same(step, ['itob', predicate])) continue;
                if (same(step, ['icopy', dest, predicate])) {
                    predicate = dest;
                    continue;
                }
                if (compared && predicate !== flag && same(step, ['unlink', flag])) continue;
                if (!same(step, ['brf', dest, predicate])) break;
            }
            const end = body.indexOf(dest + ':', j + 1);
            if (end !== -1) result.push(body.slice(j+1, end));
            break;
        }
    }
    return result;
}
function safe(body) {
    return !copiesOwner(ops(body)) && ![...calls(body)].some(name =>
        /^llir\.schema_data\.(arity|fieldid|fieldname|fieldtype|manifest)$/.test(name));
}
function bucket(body, index) {
    const rows = ops(body), heads = addresses(rows, index);
    return !copiesOwner(rows) && !calls(body).has('llir.table.size')
        && rows.some(row => row.length === 4 && row[0] === 'bgetu32' && heads.has(row[2]))
        && rows.some(row => row.length === 4 && row[0] === 'bsetu32' && heads.has(row[1]));
}

// Exact receiver linkage and cleanup for fixed, direct and counted calls.
function query(window, cfg, method) {
    const target = 'llcfg.productions.' + method + '()';
    const fixed = same(window[0], ['setflags', cfg, '256']) ? 1 : 0;
    const direct = window[fixed];
    if (direct?.[0] === 'call2') return direct.length === 5 && clean(direct[2]) === target && direct[3] === cfg
        && same(window[fixed+1], ['unlink', cfg]);
    const copy = window[0]?.[0] === 'icopy';
    const load = window[copy ? 1 : 0];
    if (!load || !same(load, ['load', load[1], '2']) || !/^r\d+$/.test(load[1])) return false;
    const base = load[1], n = Number(base.slice(1)), recv = 'r' + (n+1), operand = 'r' + (n+2);
    if (!same(window[copy ? 2 : 1], ['link', recv, cfg])) return false;
    if (copy) {
        if (window[0].length !== 3 || window[0][1] !== operand) return false;
    } else if (!same(window[2], ['setflags', recv, '256'])) return false;
    const linked = !copy && window[3]?.[0] === 'link';
    if (linked && (window[3].length !== 3 || window[3][1] !== operand)) return false;
    const site = linked ? 4 : 3;
    const call = window[site];
    return call?.[0] === 'call' && call.length === 4 && clean(call[2]) === target && call[3] === base &&
        same(window[site+1], ['unlink', recv]) && (!linked || same(window[site+2], ['unlink', operand])) &&
        same(window[site + (linked ? 3 : 2)], ['unlink', cfg]);
}

function controls() {
    const bind = rows => bindsOwner(ops(rows), 'wrapper', '7');
    const setup = 'objtype r0,"wrapper"', store = 'attrlink r2,r0,7';
    assert(bind([setup, store, 'copy r2,a1']));
    const copied = [setup, 'copy r1,a1', 'copy r3,r1', store, 'copy r2,r3'];
    assert(bind(copied));
    for (const op of ['copy r3,a2', 'reflink r3,r1', 'null r3']) assert(!bind(copied.with(2, op)));
    assert(!bindsOwner(ops(copied), 'other', '7') && !bindsOwner(ops(copied), 'wrapper', '8'));

    const copies = (body, field) => copiesOwner(ops(body), field);
    const scalar = ['attrlink r2,a1,7', 'load r3,8', 'bgetu32 r4,r2,r3', 'unlink r2'];
    assert(!copies(scalar) && copies(['copy r5,a1', ...scalar]));
    const alias = ['refmake r8,a1', 'reflink r9,r8'];
    assert(!copies([...alias, 'copy r10,r8']) && copies([...alias, 'copy r10,r9']));
    const material = [alias[0], 'copy r5,r8', 'reflink r9,r5'];
    assert(!copies(material) && copies([...material, 'copy r10,r9']));
    assert(!copies(['refmake r8,a2', alias[1], 'copy r10,r9']) && !copies([...alias, 'unlink r9', 'copy r10,r9']));
    const anchor = 'attrlink r2,a1,7';
    const borrowed = [anchor, 'refmake r3,r2', 'unlink r2', 'reflink r4,r3'];
    const handle = [anchor, 'refmake r3,r2', 'copy r6,r3', 'reflink r4,r6'];
    for (const window of [borrowed, handle]) assert(!copies(window, '7') && copies([...window, 'copy r8,r4'], '7'));
    assert(copies([anchor, 'copy r8,r2'], '7') && !copies([anchor, 'copy r8,r2'], '8'));
    assert(!copies([...borrowed, 'unlink r4', 'copy r8,r4'], '7') && !copies(['attrlink r2,a2,7', 'copy r8,r2'], '7'));

    const tail = ['bgetu32 r4,r3,r5', 'ret r4', 'mutable:', 'copy r8,a1', 'call2 r9,§llir.schema_data.fieldid(),r8,r6'];
    const guard = (steps, cold) => regions([...steps, ...tail], '7', cold);
    const flag = 'attrgeti r2,7,a1', branch = 'brf mutable,r2';
    const expected = guard([anchor, branch]);
    assert.equal(expected.length, 1);
    assert(safe(expected[0]));
    for (const steps of [[flag, branch], [flag, 'itob r2', branch],
        [flag, 'icopy r3,r2', 'itob r3', 'icopy r4,r3', 'brf mutable,r4']]) assert.deepEqual(guard(steps), expected);
    const cold = [flag, 'load r3,0', 'ieq r4,r2,r3', 'icopy r5,r4', 'brf mutable,r5'];
    for (const steps of [cold, [flag, 'bne mutable,r2,0'], [flag, 'ieq r3,r2,0', 'brf mutable,r3'],
        [anchor, 'ieq r3,r2,0', 'unlink r2', 'brf mutable,r3']]) assert.deepEqual(guard(steps, true), expected);
    for (const [i, change] of [[1,'load r3,1'], [1,'load r2,0'], [2,'ieq r4,r2,r5'], [3,'icopy r5,r2'], [4,branch]])
        assert.equal(guard(cold.with(i, change), true).length, 0);
    for (const op of ['itob r3', 'load r2,1', 'copy r4,a1']) assert.equal(guard([flag, op, branch]).length, 0);
    assert.equal(guard([flag, 'beq mutable,r2,0'], true).length, 0);
    for (const op of ['attrgeti r2,7,a2', 'attrgeti r2,8,a1', 'attrgeti r3,7,a1']) assert.equal(guard([op, branch]).length, 0);
    for (const op of ['copy r6,a1', 'call2 r9,§llir.schema_data.fieldid(),a1,r6']) assert(!safe([tail[0], op, tail[1]]));
    const mutable = [anchor, 'bgetu32 r3,r2,r4', 'call3 r5,§llir.table.get(),r6,r3,r8', 'bsetu32 r2,r4,r9'];
    assert(bucket(mutable, '7') && !bucket(mutable, '8') && !bucket(mutable.slice(0, -1), '7'));
    for (const op of ['copy r6,a1', 'call1 r5,§llir.table.size(),r6']) assert(!bucket([op, ...mutable], '7'));

    const valid = rows => query(ops(rows), 'r2', 'length');
    const fixed = ['setflags r2,256', 'call2 r0,§llcfg.productions.length(),r2,r8', 'unlink r2'];
    assert(valid(fixed) && !valid(fixed.with(2, 'unlink r7')));
    const call = 'call r0,§llcfg.productions.length(),r4';
    const direct = ['icopy r6,r8', 'load r4,2', 'link r5,r2', call, 'unlink r5', 'unlink r2'];
    const counted = ['load r4,2', 'link r5,r2', 'setflags r5,256', call, 'unlink r5', 'unlink r2'];
    const linked = [...counted.slice(0,3), 'link r6,r7', call, 'unlink r5', 'unlink r6', 'unlink r2'];
    assert(valid(direct) && valid(counted) && valid(linked) && valid([...counted, 'icopy r9,r0']));
    assert(!valid(counted.slice(0,-1)) && !valid(linked.with(3, 'link r9,r7').with(6, 'unlink r9')));
    for (const [i, change] of [[0,'icopy r5,r8'], [2,'copy r5,r2'], [3,'call r0,§llcfg.productions.lhs(),r4'], [5,'unlink r7']])
        assert(!valid(direct.with(i, change)));
    for (const window of [counted, linked]) {
        const i = window.indexOf(call);
        for (const [at, change] of [[0,'load r4,1'], [1,'copy r5,r2'], [1,'link r5,r3'], [2,'setflags r5,0'],
            [i,'call r0,§foreign.length(),r4'], [i,call.replace('r4','r7')], [i+1,'unlink r3'], [i+2,'unlink r9'],
            [window.length-1,'unlink r3']]) assert(!valid(window.with(at, change)));
    }
}

function check(directory) {
    const texts = new Map(), code = new Map();
    for (const module of ['lllanguage','llmunch','lllr','llcfg','llcheck','llcore','llcomments','llstage','llproject','llast','llir']) {
        const text = fs.readFileSync(path.join(directory, module + '.rxas'), 'utf8');
        texts.set(module, text);
        let body;
        for (const line of text.split(/\r?\n/)) {
            const match = /^\S+\(.*\s\.expose=(\S+)\s*$/.exec(line);
            if (match) {
                body = line.includes('.locals=') ? [] : null;
                if (body) code.set(match[1], body);
            } else if (body) body.push(line);
        }
    }
    function body(name) {
        assert(code.has(name), 'missing built routine ' + name);
        return code.get(name);
    }
    const escape = name => name.replaceAll('.', '\\.');
    function field(owner, key) {
        const text = texts.get(owner.split('.')[0]);
        const match = new RegExp('\\.meta "' + escape(owner + '.' + key) + '"="b" "[^"]+" \\.attr (\\d+)\\b').exec(text);
        assert(match, 'missing attribute ' + owner + '.' + key);
        return match[1];
    }
    const schema = 'llir.schema_data';
    assert(bucket(body(schema + '.field'), field(schema, '_fieldindex')));
    for (const name of ['addfamily', 'addtype', 'addop', 'effect', 'service', 'fieldname', 'fieldtype'])
        assert(!copiesOwner(ops(body(schema + '.' + name))), name);
    const store = field('llir.module', '_store');
    for (const method of ['error', 'identity', 'operations', 'operation']) {
        const rows = ops(body('llir.module.' + method));
        assert(addresses(rows, store).size && !copiesOwner(rows) && !copiesOwner(rows, store), method);
    }
    const indexed = field(schema, '_indexready');
    for (const name of ['arity', 'fieldid', 'manifest']) {
        const cached = name === 'manifest';
        const windows = regions(body(schema + '.' + name), cached ? field(schema, '_manifestready') : indexed);
        assert(windows.length === 1 && safe(windows[0]) && !calls(windows[0]).size &&
            ops(windows[0]).some(([op]) => op === (cached ? 'ret' : 'bgetu32')), name);
    }
    const rendered = regions(body(schema + '.manifest'), indexed);
    assert(rendered.length >= 2 && rendered.every(safe));
    for (const method of ['tokenname','tokenid','stageat','messagetext','messagemask','explain']) {
        const lines = body('lllanguage.definition.' + method);
        const rows = ops(lines);
        assert(!copiesOwner(rows) && rows.some(([op]) => op === 'bgetu32'), method);
        assert(![...calls(lines)].some(target => /^lllanguage\.definition\.(token|stage|message)count$/.test(target)), method);
    }

    function inline(name, method) {
        const lines = body(name);
        const match = new RegExp('\\.meta "' + escape(name) + '\\.tables"="b" "[^"]+" ([ra]\\d+)\\b').exec(lines.join('\n'));
        if (!match) return false;
        const cfg = field('lllr.tables', '_cfg');
        const array = field('llcfg.productions', '_' + method);
        const rows = ops(lines);
        const unlink = (row, reg) => ['unlink', 'unlinkn'].includes(row[0]) && row.includes(reg);
        for (const [i, row] of rows.entries()) {
            if (!reads(row, match[1], cfg)) continue;
            const reg = row[1];
            if (query(rows.slice(i+1, i+9), reg, method)) return true;
            for (let j = i+1; j < rows.length && !unlink(rows[j], reg); j++) {
                if (!reads(rows[j], reg, array)) continue;
                const arr = rows[j][1];
                for (let k = j+1; k < rows.length && !unlink(rows[k], arr); k++)
                    if (rows[k][0] === 'minlinkattr1' && rows[k].length === 5 && rows[k][2] === arr) return true;
            }
        }
        return false;
    }

    for (const name of ['lllanguage.compiled', ...['lllanguage.definition','llcore.grammar','llcfg.productions','lllr.tables',
        'llmunch.automaton','llcomments.rules','llstage.rules','llproject.schema','llast.schema'].map(name => name + '.§factory.compiled')]) {
        for (const target of calls(body(name))) {
            assert(!/^(?:llcheck\.analysis|llprepared\.(?:reader|writer|budget)|lllr\.imagecheck)\./.test(target), name);
            assert(!/\.(image|frozenimage|prepared|loaded|build|preparefacts)$/.test(target), name);
        }
        assert(!ops(body(name)).some(([op]) => op === 'minlinkattr1'), name);
    }
    const build = calls(body('llcfg.productions.build'));
    assert(build.has('llcheck.analysis.structure') && !build.has('llcheck.analysis.run'));
    assert(calls(body('llcheck.analysis.run')).has('llcheck.analysis.structure'));
    assert(calls(body('llcfg.productions.preparefacts')).has('llcheck.analysis.run'));
    const ready = field('llcfg.productions', '_factsready');
    for (const method of ['nullable', 'first']) {
        const lines = body('llcfg.productions.' + method);
        assert(regions(lines, ready, true).some(region => calls(region).has('llcfg.productions.preparefacts')), method);
        assert(!calls(lines).has('llcheck.analysis.run'), method);
    }
    for (const [key, wrapper, factory] of [['_dfa','borrowedscanner','llmunch.scanner'], ['_parser','borrowedparser','lllr.parser']]) {
        const lines = body('lllanguage.definition.' + wrapper);
        const rows = ops(lines);
        const targets = addresses(rows, field('lllanguage.definition', key));
        assert(targets.size && rows.some(row => row[0] === 'refmake' && row.length === 3 && targets.has(row[2])), wrapper);
        assert(!rows.some(row => ['copy','bcopy'].includes(row[0]) && targets.has(row[2])), wrapper);
        assert(calls(lines).has(factory + '.§factory.borrowed'), wrapper);
    }
    for (const owner of ['lllanguage.request','llmunch.scanner','lllr.parser']) {
        const name = owner + '.§factory.borrowed';
        const lines = body(name);
        const text = lines.join('\n').replaceAll('\\xC2\\xA7', '§');
        const sig = new RegExp('^\\s*\\.meta "' + escape(name) + '"="b" "[^"]+" \\S+ "(\\w+)=reference \\.[^"]*"', 'm').exec(text);
        assert(sig, name);
        const rows = ops(lines);
        if (text.includes('.meta "' + name + '.')) {
            const binding = new RegExp('\\.meta "' + escape(name + '.' + sig[1]) + '"="b" "reference \\.[^"]+" ([ar]\\d+)\\b').exec(text);
            assert(binding && (binding[1] === 'a1' || rows.some(row => ['copy','link','move'].includes(row[0]) &&
                same(row.slice(1), [binding[1], 'a1']))), name);
        }
        assert(bindsOwner(rows, owner, field(owner, '_owner')) && text.includes('LL_BORROW_OWNER:'), name);
        for (const target of calls(lines)) assert(!['lllanguage.definition.automaton', 'lllanguage.definition.tables',
            'lllr.tables.grammar', 'llcfg.productions.source'].includes(target) && !target.endsWith('.§factory.loaded'), name);
        assert(!ops(body(owner + '.§factory')).some(([op]) => op === 'refmake'), owner);
    }
    const run = body('lllr.parser.run');
    assert(calls(run).has('lllr.parser.runbody') && !copiesOwner(ops(run)));
    for (const name of ['llmunch.scanner.run','llmunch.scanner.prepare','lllr.parser.runbody','lllr.parser.accepts',
        'lllanguage.request.lex','lllanguage.request.classify_tokens','lllanguage.request.parse_tokens',
        'lllanguage.request.ast','lllanguage.request.projection']) {
        const lines = body(name);
        assert(ops(lines).some(([op]) => op === 'reflink') && lines.join('\n').includes('LL_BORROW_OWNER:'), name);
    }
    for (const name of ['lllr.parser.runbody','lllr.parser.accepts']) {
        const targets = calls(body(name));
        assert(!targets.has('lllr.tables.grammar') && !targets.has('llcfg.productions.source'), name);
        for (const method of ['length','lhs'])
            assert(targets.has('lllr.tables.production' + method) || inline(name, method), name);
    }
    for (const name of ['lllr.tables.productionlength','lllr.tables.productionlhs','lllr.tables.symbolkind',
        'lllr.tables.symbollabel','lllr.tables.terminalname','llcfg.productions.symbolkind','llcfg.productions.terminalname'])
        assert(![...calls(body(name))].some(target => /\.(grammar|source)$/.test(target)), name);
}

controls();
check(process.argv[2]);
console.log('BORROWED_RXAS|PASS');
