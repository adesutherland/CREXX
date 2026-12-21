'use strict';

// Compile only the affected private-header harnesses. Preserve the original
// Windows command line except for a private object destination. The negative
// control differs from the positive one only in its atomics flag.
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');

function compile(command, directory, log) {
    const [, token, tail] = /^("[^"]+"|\S+)\s+(.+)$/.exec(command);
    const fd = fs.openSync(log, 'w');
    try {
        const result = spawnSync(token.replaceAll('"', ''), [tail], {cwd: directory, argv0: token,
            windowsVerbatimArguments: true, stdio: ['ignore', fd, fd]});
        if (result.error) throw result.error;
        return result.status;
    } finally { fs.closeSync(fd); }
}

function isolateObject(command, output) {
    // CMake may quote the filename, or the entire option. Keep all other
    // arguments verbatim. A missing or ambiguous destination cannot be safe
    // to execute ahead of restoring authenticated objects into this tree.
    const flag = /(^|\s)(?:"([/-]Fo)[^"]+"|([/-]Fo)\s*(?:"[^"]+"|[^\s"]+))(?=\s|$)/g;
    const matches = [...command.matchAll(flag)];
    if (matches.length !== 1) throw Error('expected one generated /Fo object destination');
    return command.replace(flag, (_, prefix, quoted, option) => prefix + (quoted || option) + '"' + output + '"');
}

function check(build, run = compile) {
    const folder = path.join(build, 'atomics-preflight');
    fs.mkdirSync(folder, {recursive: true});
    const expected = {'cri17_attached_provider_control.c': 2, 'test_sustained_vm.c': 1};
    const rows = JSON.parse(fs.readFileSync(path.join(build, 'compile_commands.json'), 'utf8'))
        .filter(row => Object.hasOwn(expected, path.basename(row.file)));
    for (const [name, count] of Object.entries(expected)) {
        if (rows.filter(row => path.basename(row.file) === name).length !== count)
            throw Error('expected ' + count + ' compile commands for ' + name);
    }
    fs.writeFileSync(path.join(folder, 'compile-commands.json'), JSON.stringify(rows, null, 2) + '\n');
    const results = [];
    for (const [number, {command, directory}] of rows.entries()) {
        const index = number + 1;
        if (!/[/-]std:c11/.test(command) || command.split('/experimental:c11atomics').length !== 2)
            throw Error('generated command must declare both C11 and MSVC atomics');
        const isolated = isolateObject(command, path.resolve(folder, index + '.obj'));
        for (const mode of ['negative', 'positive']) {
            const actual = mode === 'negative' ? isolated.replace('/experimental:c11atomics', '') : isolated;
            const log = path.join(folder, index + '-' + mode + '.log');
            const start = performance.now();
            const returncode = run(actual, directory, log);
            const passed = mode === 'negative'
                ? returncode !== null && returncode !== 0 && fs.readFileSync(log, 'utf8').includes('C atomic support is not enabled')
                : returncode === 0;
            results.push({index, mode, returncode, elapsed_seconds: (performance.now() - start) / 1000, passed});
            fs.writeFileSync(path.join(folder, 'summary.json'), JSON.stringify(results, null, 2) + '\n');
            if (!passed) throw Error(index + '-' + mode + ' failed; inspect ' + log);
            console.log('PASS: target', index, mode, 'MSVC atomics control');
        }
    }
}

module.exports = {check, isolateObject};
if (require.main === module) {
    if (process.platform !== 'win32') throw Error('MSVC preflight requires Windows');
    check(path.resolve(process.argv[2]));
}
