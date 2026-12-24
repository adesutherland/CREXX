'use strict';

// Resolve the two analysis lattices and the scratch row from instruction
// dataflow. Cross-check typed metadata when emitted by the producer.
const assert = require('node:assert/strict');
const fs = require('node:fs');

function storage(ops) {
    function result(i) {
        const register = ops[i][1];
        const next = ops[i+1];
        return next?.[0] === 'icopy' && next.length === 3 && next[2] === register ? next[1] : register;
    }
    function operand(i, reg) {
        for (let j = i - 1; j >= 0; j--) {
            const [op, dst, src] = ops[j];
            if (!['icopy', 'load', 'setflags'].includes(op)) break;
            if (op !== 'setflags' && ops[j].length === 3 && dst === reg) reg = src;
        }
        return reg;
    }
    let blocks, slots, cells, checked = false;
    for (const [i, [op, , lhs, rhs, field]] of ops.entries()) {
        const target = lhs?.replace(/^§+/, '');
        if (op === 'call1' && ops[i].length === 4 && target === 'llir.module.blocks()') blocks = result(i);
        else if (op === 'call2' && ops[i].length === 5 && target === 'llir.arena.count()' && operand(i, field) === '5')
            slots = result(i);
        else if (op === 'idiv' && ops[i].length === 4 && operand(i, rhs) === slots) checked = true;
        else if (op === 'imult' && ops[i].length === 4 && blocks && slots &&
            [operand(i, lhs), operand(i, rhs)].sort().join(',') === [blocks, slots].sort().join(',')) {
            assert(checked, 'missing division check before lattice-size multiplication');
            cells = result(i);
            break;
        }
    }
    assert(cells, 'cells must be formed from blocks * slots');
    const lattices = new Set(ops.filter(row => row[0] === 'bresize' && row.length === 3 && row[2] === cells).map(row => row[1]));
    assert.equal(lattices.size, 2);
    const transfer = ops.find(row => row[0] === 'bcopy' && row.length === 4 && lattices.has(row[2]));
    assert(transfer, 'missing lattice row transfer');
    const [, temp, before] = transfer;
    const after = [...lattices].find(reg => reg !== before);
    return {blocks, slots, cells, before, after, temp};
}

function check(text) {
    const lines = text.split(/\r?\n/);
    const starts = lines.flatMap((line, i) => /\s\.expose=llirservices\.analyse\s*$/.test(line) ? [i] : []);
    assert.equal(starts.length, 1);
    const local = new Map(), ops = [];
    for (const line of lines.slice(starts[0] + 1)) {
        if (/^\S+\(.*\s\.expose=/.test(line)) break;
        const meta = /^\s*\.meta "llirservices\.analyse\.(\w+)"="b" "(\.[^"]+)" ([ra]\d+)\s*$/.exec(line);
        if (meta) local.set(meta[1], [meta[2], meta[3]]);
        const m = /^\s*([a-z][a-z0-9]*)\s+(.+)$/.exec(line);
        if (m) ops.push([m[1], ...m[2].split(',').map(s => s.trim())]);
    }
    const reg = storage(ops);
    assert.equal(new Set(Object.values(reg)).size, Object.keys(reg).length);
    if (local.size) for (const [name, register] of Object.entries(reg))
        assert.deepEqual(local.get(name), [['before', 'after', 'temp'].includes(name) ? '.binary' : '.int', register]);
    const sizes = name => ops.filter(row => row[0] === 'bresize' && row[1] === reg[name]).map(row => row.slice(2));
    for (const name of ['before', 'after']) assert.deepEqual(sizes(name), [[reg.cells]]);
    assert(sizes('temp').length && sizes('temp').every(size => size.length === 1 && size[0] === reg.slots));
    for (const name of ['after', 'temp']) assert(ops.some(row => row[0] === 'bgetu8' && row.length === 4 && row[2] === reg[name]));
    for (const name of ['before', 'after', 'temp']) assert(ops.some(row => row[0] === 'bsetu8' && row.length === 4 && row[1] === reg[name]));

    const lattices = [reg.before, reg.after];
    const initialising = new Set(lattices);
    let rows = 0;
    for (const [i, row] of ops.entries()) {
        const [op, dest, src] = row;
        assert(!row.some(arg => arg.replace(/^§+/, '') === 'rxfnsb.bincopy()'), 'bincopy clones the full source');
        if (op === 'bresize') initialising.delete(dest);
        if (['copy', 'bcopy'].includes(op) && row.length === 3) {
            if (op === 'bcopy' && initialising.has(dest) && !lattices.includes(src)
                && ops[i-1]?.join(',') === 'load,' + src + ',0x') {
                initialising.delete(dest);
                continue;
            }
            assert(!lattices.includes(dest) && !lattices.includes(src), 'whole-value lattice copy');
        }
        if (op === 'bcopy' && row.length === 4 && (lattices.includes(dest) || lattices.includes(src))) {
            assert(dest === reg.temp && src === reg.before, 'wrong lattice row transfer');
            rows++;
        }
    }
    assert(rows >= 1 && rows <= 2);
}

const witness = `analyse() .locals=14 .expose=llirservices.analyse
.meta "llirservices.analyse"="b" ".llirservices..analysis" analyse() "owner=reference .llir..module"
call1 r0,§llir.module.blocks(),r11
load r1,5
call2 r2,§llir.arena.count(),r12,r1
idiv r3,r13,r2
icopy r4,r0
imult r5,r4,r2
icopy r6,r5
load r7,0x
bcopy r8,r7
bresize r8,r6
bresize r9,r6
bresize r10,r2
bgetu8 r1,r9,r3
bsetu8 r8,r3,r1
bcopy r10,r8,r3
bgetu8 r1,r10,r3
bsetu8 r10,r3,r1
bsetu8 r9,r3,r1
`;
check(witness);
for (const [old, change] of [['load r1,5', 'load r1,4'], ['idiv r3,r13,r2', 'idiv r3,r13,r0'],
    ['imult r5,r4,r2', 'imult r5,r2,r2'], ['load r7,0x', 'load r7,0x01'],
    ['bresize r10,r2', 'bresize r10,r6'], ['bcopy r10,r8,r3', 'bcopy r10,r8'],
    ['bgetu8 r1,r9,r3', 'bgetu8 r1,r8,r3'], ['', 'copy r13,r8'], ['', 'call4 r1,§rxfnsb.bincopy(),r10,r8,r3,r2']])
    assert.throws(() => check(old ? witness.replace(old, change) : witness + change), assert.AssertionError);
check(fs.readFileSync(process.argv[2], 'utf8'));
console.log('IR_FLOW_RXAS|PASS');
