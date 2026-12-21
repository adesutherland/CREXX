'use strict';

// Check Ninja's actual transitive prerequisites. A warm bin directory can
// conceal missing dependencies on the exit VM's two runtime images.
const path = require('node:path');
const {execFileSync} = require('node:child_process');

function* compilerRoots(command) {
    for (const part of command.replaceAll('\\;', ';').replaceAll('\\', '/').split(' && ')) {
        const args = /\/bin\/rxc(?:\.exe)?"?\s+(.+)/i.exec(part)?.[1];
        if (!args || !/(?:^|\s)-o\s/.test(args) || /(?:^|\s)-x(?:\s|$)/.test(args)) continue;
        yield [...args.matchAll(/(?:^|\s)-i\s+("[^"]+"|\S+)/g)]
            .flatMap(m => m[1].replaceAll('"', '').split(';')).filter(Boolean);
    }
}

function checkGraph(graph, consumers) {
    const normalize = name => process.platform === 'win32' ? path.normalize(name).toLowerCase() : name;
    const labels = new Map();
    const parents = new Map();
    for (const line of graph.split(/\r?\n/)) {
        if (!line.startsWith('"')) continue;
        const [, from, op, to] = line.split('"');
        if (op === ' [label=') labels.set(normalize(to), from);
        if (op === ' -> ') {
            if (!parents.has(to)) parents.set(to, new Set());
            parents.get(to).add(from);
        }
    }
    const errors = [];
    for (const [target, calls] of consumers) {
        const output = labels.get(normalize(target));
        if (!output) throw Error('Ninja graph lacks compiler output ' + target);
        const runtime = ['library.rxbin', 'rxcexits.rxbin'];
        const lookup = (root, name) => labels.get(normalize(path.join(root, name)));
        const wanted = new Set(calls.flat().flatMap(root => runtime.map(name => lookup(root, name))).filter(Boolean));
        const pending = [output];
        const seen = new Set();
        while (pending.length && wanted.size) {
            const node = pending.pop();
            if (seen.has(node)) continue;
            seen.add(node);
            wanted.delete(node);
            for (const parent of parents.get(node) || []) if (!seen.has(parent)) pending.push(parent);
        }
        for (const roots of calls) for (const name of runtime)
            if (!roots.some(root => seen.has(lookup(root, name))))
                errors.push(target + ': no dependency on ' + name + ' in -i roots ' + roots.join(', '));
    }
    return errors;
}

function check(build) {
    function ninja(...args) {
        return execFileSync('ninja', ['-C', build, '-t', ...args], {encoding: 'utf8', maxBuffer: 256 * 1024 * 1024});
    }
    const consumers = new Map();
    let count = 0;
    for (const {command, output} of JSON.parse(ninja('compdb', 'CUSTOM_COMMAND'))) {
        for (const roots of compilerRoots(command)) {
            if (!consumers.has(output)) consumers.set(output, []);
            consumers.get(output).push(roots.filter(root => path.isAbsolute(root)).map(root => path.relative(build, root)));
            count++;
        }
    }
    if (!count) throw Error('No exit-enabled compiler rules found in the core build');
    const errors = [];
    const batch = new Map();
    let length = 0;
    function flush() {
        errors.push(...checkGraph(ninja('graph', ...batch.keys()), batch));
        batch.clear();
        length = 0;
    }
    // Bound the command line on Windows, including non-default targets.
    for (const [target, calls] of consumers) {
        if (length + target.length > 24000 && batch.size) flush();
        batch.set(target, calls);
        length += target.length + 3;
    }
    flush();
    if (errors.length) throw Error(errors.length + ' missing inputs in ' + count + ' compiler invocations\n' + errors.join('\n'));
    console.log('Verified library and exit dependencies for', count, 'compiler invocations in', consumers.size, 'rules');
}

module.exports = {check, compilerRoots};
if (require.main === module) check(path.resolve(process.argv[2]));
