'use strict';

// Exercise the relocated install outside both source and build trees.
const fs = require('node:fs');
const path = require('node:path');
const {tmpdir} = require('node:os');
const {spawnSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const ROOT = path.resolve(__dirname, '..');
const BOOK = path.join(ROOT, 'docs/books/crexx_programming_guide');
const normalize = text => text.replaceAll('\r\n', '\n');
const read = name => normalize(fs.readFileSync(name, 'utf8'));

function tutorial() {
    const guide = read(path.join(BOOK, 'levelb_tutorial.md'));
    const listings = [...guide.matchAll(/^\x60{3}rexx <!--levelbtut1\.crexx-->\n(.*?)^\x60{3}$/gms)];
    if (listings.length !== 1) throw Error('expected exactly one first runnable Level B tutorial listing');
    return listings[0][1];
}

function verify(prefix, work, {bootstrap, booksOnly}, execute = spawnSync) {
    const tools = path.join(prefix, 'bin');
    const env = {...process.env, CREXX_HOME: prefix, PATH: tools + path.delimiter + process.env.PATH};
    const file = name => path.join(work, name);
    const write = (name, data) => fs.writeFileSync(file(name + '.crexx'), data);
    function run(tool, args, expected, status = 0) {
        const executable = path.join(tools, tool + (process.platform === 'win32' ? '.exe' : ''));
        const result = execute(executable, args, {cwd: work, env, encoding: 'utf8'});
        if (result.error) throw result.error;
        const stdout = normalize(result.stdout);
        const stderr = normalize(result.stderr);
        if (result.status !== status || (expected !== undefined && (stdout !== expected || stderr)))
            throw Error(tool + ' ' + args.join(' ') + ' returned ' + result.status + ', expected ' + status +
                        ' and ' + JSON.stringify(expected) + '\n' + stdout + stderr);
        return stdout + stderr;
    }
    function program(name, source, expected, flags = []) {
        write(name, source);
        run('rxc', [...flags, '--no-exe-import', '-i', tools, '-o', name, name + '.crexx']);
        if (!fs.statSync(file(name + '.rxas'), {throwIfNoEntry: false})?.isFile() || fs.existsSync(file(name + '.rxbin')))
            throw Error('rxc must produce only the compiler stage for ' + name);
        run('rxas', ['-o', name, name]);
        run('rxlink', ['-o', name + '-linked', name + '.rxbin', path.join(tools, 'library.rxbin')]);
        run(bootstrap ? 'rxbvm' : 'rxvm', [name + '-linked.rxbin'], expected);
    }

    program('hello', read(path.join(BOOK, 'examples/hello.crexx')), 'hello cRexx world!\n');
    if (!run('rxc', ['-h']).startsWith('cREXX Compiler')) throw Error('installed rxc is not the public C compiler');
    program('public_level_g', 'options levelg\nsay 6 * 7\n', '42\n');
    if (bootstrap) return;
    // Keep both import calls observable. Ordinary optimisation can fold
    // this entire expression and legitimately omit the autoload records.
    program('library_import', "options levelb\nimport rxfnsb\nsay upper(substr('abcde',2,3))\n", 'BCD\n', ['-n']);
    const imports = read(file('library_import.rxas'));
    for (const symbol of ['upper', 'substr']) if (!imports.includes('"rxfnsb.' + symbol + '"=".autoload" "library"'))
        throw Error('wrong packaged provider for rxfnsb.' + symbol);
    write('driver_level_g', 'options levelg\nsay 7 * 6\n');
    run('crexx', ['driver_level_g.crexx'], '42\n');
    write('levelbtut1', tutorial());
    run('crexx', ['levelbtut1.crexx'], 'Hello Level B\nlength=4\n');
    write('broken', 'options levelb\nsay (\n');
    const diagnostic = run('rxc', ['-x', '--no-exe-import', '-o', 'broken', 'broken.crexx'], undefined, 2);
    if (!diagnostic.includes('#SYNTAX_ERROR') || fs.existsSync(file('broken.rxas')))
        throw Error('expected syntax failure without output, got ' + diagnostic);
    if (booksOnly) return;

    const examples = path.join(prefix, 'examples');
    program('gcd', read(path.join(examples, 'gcd.crexx')), '21\n8\n');
    const directory = path.join(examples, 'functions/array-formatting');
    run('rxc', ['-x', '--no-exe-import', '-i', tools, '-i', directory,
        '-o', 'format', path.join(directory, 'array_formatting_example.crexx')]);
    run('rxas', ['-o', 'format', 'format']);
    run('rxvm', ['format.rxbin', path.join(directory, 'arrayformatdemo.rxbin'), path.join(tools, 'library.rxbin')],
        read(path.join(ROOT, 'examples/functions/array-formatting/array_formatting_example.out')));
}

module.exports = {verify, tutorial};
if (require.main === module) {
    const {values, positionals} = parseArgs({allowPositionals: true, options: {
        'books-only': {type: 'boolean'}, bootstrap: {type: 'boolean'}}});
    if (positionals.length !== 1 || (values.bootstrap && values['books-only']))
        throw Error('expected PREFIX [--books-only | --bootstrap]');
    const work = fs.mkdtempSync(path.join(tmpdir(), 'crexx-installed-'));
    try { verify(path.resolve(positionals[0]), work, {bootstrap: values.bootstrap, booksOnly: values['books-only']}); }
    finally { fs.rmSync(work, {recursive: true}); }
    console.log('Installed consumer checks passed');
}
