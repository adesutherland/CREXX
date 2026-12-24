'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {tmpdir} = require('node:os');
const {execFileSync} = require('node:child_process');

const work = fs.mkdtempSync(path.join(tmpdir(), 'rxlang-tinyexpr-'));
try {
    const output = path.join(work, 'tinyexpr.rxas');
    execFileSync(process.argv[2], ['-o', output, process.argv[3]]);
    const assembly = fs.readFileSync(output, 'utf8');
    for (const instruction of ['bgetu8', 'bseti64', 'bcmpb']) assert(assembly.includes(instruction), instruction);
    assert(!assembly.includes('bslice'), 'unexpected buffer slice copying');
    console.log('TINYEXPR_BINARY_SURFACE|PASS');
} finally { fs.rmSync(work, {recursive: true}); }
