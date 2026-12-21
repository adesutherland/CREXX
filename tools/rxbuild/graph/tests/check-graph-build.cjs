'use strict';

// Run the canonical graph executor on independently authored plans. The
// copied inputs and every generated output live in the private fixture.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {tmpdir} = require('node:os');
const {spawnSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const posix = file => file.replaceAll('\\', '/');
const win = process.platform === 'win32';

function exercise(exe, repository, root) {
    const source = 'tools/rxbuild/build_demo.crexx';
    const example = 'tools/rxbuild/graph/example.graph.build';
    const readme = 'tools/rxbuild/graph/README.md';
    for (const name of [source, example, readme]) {
        fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true});
        fs.copyFileSync(path.join(repository, name), path.join(root, name));
    }
    const base = '.crexx-build/graph-test';
    const file = name => path.join(root, base, name);
    const exists = name => fs.statSync(file(name), {throwIfNoEntry: false})?.isFile();
    function write(name, content) {
        const target = file(name);
        fs.mkdirSync(path.dirname(target), {recursive: true});
        fs.writeFileSync(target, content);
        return target;
    }
    function plan(name, content) { return write(name + '.graph.build', content); }
    function invoke(plan, args = [], expected = [], status = 0) {
        const argv = [plan, ...args];
        if (!args.includes('--toolchain-dir')) argv.push('--toolchain-dir', path.dirname(exe));
        const child = spawnSync(exe, argv, {cwd: root, encoding: 'utf8'});
        if (child.error) throw child.error;
        const output = (child.stdout + child.stderr).replaceAll('\r\n', '\n');
        const context = argv.join(' ') + '\n' + output;
        assert(child.status !== null && (status === 'error' ? child.status !== 0 : child.status === status), context);
        for (const text of expected) assert(output.includes(text), 'Missing ' + text + ' from ' + context);
        return output;
    }
    function count(output, token, expected) {
        assert.equal(output.split(token).length - 1, expected, output);
    }
    const rule = 'RULE compile_program\n  ACTION = "COMPILE PROGRAM"\nEND RULE;\n';
    function build(output, fields = '', input = source, name = '') {
        return `BUILD "${base}/${output}"
${name ? '  BUILD_NAME = ' + name + '\n' : ''}  RULE = compile_program
  INPUT = "${input}"
${fields}END BUILD;
`;
    }
    const select = output => `DEFAULT "${base}/${output}";\n`;
    const single = (output, fields, input) => rule + build(output, fields, input) + select(output);
    const main = plan('default', `BUILD_DIR = "${base}";
SOURCE = "${source}";
${rule}BUILD "\${BUILD_DIR}/prepare.rxbin"
  RULE = compile_program
  INPUT = "\${SOURCE}"
END BUILD;
BUILD "\${BUILD_DIR}/final.rxbin"
  RULE = compile_program
  INPUT = "\${SOURCE}"
  DEPENDS_ON = "\${BUILD_DIR}/prepare.rxbin"
END BUILD;
DEFAULT "\${BUILD_DIR}/final.rxbin";
`);
    count(invoke(main, ['--toolchain-dir', path.dirname(exe), '--verbose', '--jobs', '4'],
        ['RXBUILD TOOLCHAIN: root=']), 'RXBUILD: built ', 2);
    invoke(main, ['--clean'], ['RXBUILD CLEAN: removed=']);
    count(invoke(main, ['--rebuild']), 'RXBUILD: built ', 2);

    const compact = plan('compact.steps', `\uFEFF#!rxbuild steps\r\nBUILD_DIR = "${base}/compact"\r\n
prepare: sTeP\r\n    cOmPiLe pRoGrAm "${source}"\r\n    oUtPuT "prepare.rxbin"\r\n\r\n
final: STEP\r\n    COMPILE PROGRAM "${source}"\r\n    OUTPUT "final.rxbin"\r\n    aFtEr prepare\r\n\r\ndEfAuLt final\r\n`);
    count(invoke(compact), 'RXBUILD: built ', 2);
    assert(exists('compact/final.rxbin'));
    invoke(plan('unknown.steps', '#!rxbuild future\n'), [], ['unknown #!rxbuild format or version in line 1'], 4);
    invoke(plan('old-header.steps', '#!rxbuild steps\nSTEP old:\n    OUTPUT "old.stamp"\n'), [],
           ['old step header', 'name: STEP'], 4);
    const stamp = plan('default-stamp.steps', `#!rxbuild steps
BUILD_DIR = "${base}/default-stamp"
run: STEP
  INPUT "${source}"
  COMMAND "cmake"
  ARGS -E echo "__RXBUILD_META__:literal" "end"
  EXPECT_RC 0
  STAMP
consumer: STEP
  INPUT run.OUTPUT
  COMMAND "${win ? 'cmd.exe' : 'sh'}"
  ARGS ${win ? '/d /c exit 0' : '-c "exit 0"'}
  EXPECT_RC 0
  STAMP
DEFAULT consumer
`);
    assert(invoke(stamp, ['--verbose'], ['depends=']).split('\n').includes('__RXBUILD_META__:literal end'));
    assert(exists('default-stamp/run.stamp') && exists('default-stamp/consumer.stamp'));
    invoke(plan('rebuild-setting', 'REBUILD = "true";\n' + single('rebuild-setting.rxbin')), [],
           ['RXBUILD: built ' + base + '/rebuild-setting.rxbin']);
    const final = base + '/final.rxbin';
    const verbose = 'RXBUILD VERBOSE: action=COMPILE PROGRAM';
    invoke(main, ['--verbose', final], [verbose, 'input=', 'output=', 'depends=', 'up to date']);
    invoke(main, ['-keep', '-verbose3', final], [verbose]);
    const noop = invoke(main, ['--explain']);
    count(noop, 'RXBUILD: up to date', 2);
    count(noop, 'reason=up to date', 2);

    const program = text => "options levelb\nmain: procedure = .int\n  say 'content-" + text + "'\n  return 0\n";
    const content = write('content-source.crexx', program('one'));
    const state = plan('content-state', single('content-state.rxbin', '', posix(content)));
    invoke(state, [], ['built']);
    invoke(state, ['--explain'], ['reason=up to date']);
    const marker = write('content-state.rxbin.rxbuild-state.in-progress', 'RXBUILD IN PROGRESS');
    invoke(state, ['--explain'], ['reason=interrupted previous action', 'built']);
    assert(!fs.existsSync(marker));
    const time = 1700000000;
    fs.utimesSync(content, time, time);
    invoke(state, ['--explain'], ['reason=up to date']);
    fs.writeFileSync(content, program('two'));
    fs.utimesSync(content, time, time);
    const changed = ['reason=content or action changed', 'built'];
    invoke(state, ['--explain'], changed);
    for (const value of ['one', 'two']) invoke(state, ['--env', 'RXBUILD_PHASE93=' + value, '--explain'], changed);
    fs.unlinkSync(file('final.rxbin'));
    invoke(main, ['--explain', final], ['up to date ' + base + '/prepare.rxbin', 'reason=output missing', 'built ' + final]);

    const logical = plan('logical', `BUILD_DIR = "${base}/logical";
SOURCE = "${source}";
${rule}BUILD "\${BUILD_DIR}/prepare.rxbin"
  BUILD_NAME = prepare
  RULE = compile_program
  INPUT = "\${SOURCE}"
END BUILD;
BUILD "\${BUILD_DIR}/final.rxbin"
  BUILD_NAME = final_program
  RULE = compile_program
  INPUT = "\${SOURCE}"
  DEPENDS_ON_BUILD = prepare
END BUILD;
DEFAULT_BUILD = final_program;
`);
    count(invoke(logical), 'RXBUILD: built ', 2);
    invoke(logical, ['prepare'], ['up to date']);
    plan('nested/included', `BUILD_DIR = "${base}/included";
SOURCE = "${source}";
${rule}BUILD "\${BUILD_DIR}/child.rxbin"
  BUILD_NAME = child
  RULE = compile_program
  INPUT = "\${SOURCE}"
END BUILD;
DEFAULT_BUILD = child;
`);
    const composed = plan('composed', 'INCLUDE_GRAPH "nested/included.graph.build"\n' + rule +
        build('parent.rxbin', '  DEPENDS_ON_BUILD = child\n', source, 'parent') + 'DEFAULT_BUILD = parent;\n');
    count(invoke(composed), 'RXBUILD: built ', 2);
    invoke(composed, ['child'], ['up to date']);
    const queries = [
        [['--dump-graph'], ['RXBUILD GRAPH BEGIN', 'source_graph=', 'name=child', 'name=parent',
            'depends_build=child -> output=', 'RXBUILD GRAPH END']],
        [['--list-targets'], ['TARGET output=', 'name=child', 'name=parent']],
        [['--show-dependencies', 'parent'], ['TARGET ', 'depends_build=child -> target=']],
        [['--reverse-dependencies', 'child'], ['TARGET ', 'dependent=', 'parent.rxbin']],
        [['--show-graph', 'parent'], ['TARGET ', 'child', 'input ']],
    ];
    for (const [args, expected] of queries) assert.doesNotMatch(invoke(composed, args, expected), /RXBUILD: (?:built|ran)/);
    const graph = JSON.parse(invoke(composed, ['--dump-graph=json']));
    assert(Array.isArray(graph.targets));
    for (const name of ['parent', 'child']) assert(graph.targets.some(target => target.name === name));
    const diagnostic = invoke(composed, ['--dump-graph=json', '--env', 'RXBUILD_DIAGNOSTIC=hidden',
        '--unset-env', 'RXBUILD_DIAGNOSTIC_UNUSED']);
    const info = JSON.parse(diagnostic);
    assert(Object.hasOwn(info, 'toolchain_dir') && !diagnostic.includes('hidden'));
    assert.deepEqual(info.environment.overrides, ['RXBUILD_DIAGNOSTIC']);
    assert.deepEqual(info.environment.unset, ['RXBUILD_DIAGNOSTIC_UNUSED']);

    plan('php', rule + build('php-reader.rxbin', '', source, 'reader'));
    plan('fortran_iv', rule + build('fortran-reader.rxbin', '', source, 'reader'));
    const namespaced = plan('namespaced', 'INCLUDE_GRAPH "php.graph.build" AS php\n' +
        'INCLUDE_GRAPH "fortran_iv.graph.build" AS fortran_iv\n' + rule + build('namespaced.rxbin',
        '  DEPENDS_ON_BUILD = php.reader\n  DEPENDS_ON_BUILD = fortran_iv.reader\n', source, 'all_readers') +
        'DEFAULT_BUILD = all_readers;\n');
    count(invoke(namespaced), 'RXBUILD: built ', 3);
    invoke(namespaced, ['php.reader'], ['up to date']);
    invoke(namespaced, ['--dump-graph'], ['source_graph=php', 'source_graph=fortran_iv',
        'depends_build=php.reader -> output=', 'depends_build=fortran_iv.reader -> output=']);

    const multiple = plan('multi-output', single('multi-output.rxbin', '  OUTPUT = "' + source + '"\n'));
    const targets = JSON.parse(invoke(multiple, ['--dump-graph=json'])).targets;
    assert.deepEqual(targets[0].outputs.map(posix), [posix(path.resolve(root, source))]);
    const dup = plan('duplicate-output', single('duplicate-output.rxbin', ('  OUTPUT = "' + base + '/duplicate.map"\n').repeat(2)));
    assert(posix(invoke(dup, [], ['duplicate output'], 'error')).includes(posix(dup)));
    const physical = name => '  DEPENDS_ON = "' + base + '/' + name + '"\n';
    const logicalEdge = name => '  DEPENDS_ON_BUILD = ' + name + '\n';
    plan('include-cycle-b', 'INCLUDE_GRAPH "include-cycle-a.graph.build"\n');
    const invalid = [
        ['missing-output', single('missing-output.rxbin', '  OUTPUT = "' + base + '/not-produced.rxbin"\n'),
            'action did not produce', 'not-produced.rxbin'],
        ['include-cycle-a', 'INCLUDE_GRAPH "include-cycle-b.graph.build"\n', 'graph include cycle detected'],
        ['unknown-build-name', single('unknown-name.rxbin', logicalEdge('not_declared')), 'Unknown build target name: not_declared'],
        ['ambiguous-default', build('ambiguous.rxbin', '', source, 'ambiguous') + select('ambiguous.rxbin') +
            'DEFAULT_BUILD = ambiguous;\n', 'both DEFAULT and DEFAULT_BUILD are defined'],
        ['missing', single('missing.rxbin', '', 'does/not/exist.crexx'), 'missing input'],
        ['unknown', build('unknown.rxbin').replace('compile_program', 'no_such_rule') + select('unknown.rxbin'), 'unknown rule'],
        ['cycle', rule + build('a.rxbin', physical('b.rxbin')) + build('b.rxbin', physical('a.rxbin')) +
            select('a.rxbin'), 'dependency cycle'],
        ['recursive-logical', rule + build('logical-a.rxbin', logicalEdge('logical_b'), source, 'logical_a') +
            build('logical-b.rxbin', logicalEdge('logical_a'), source, 'logical_b') +
            'DEFAULT_BUILD = logical_a;\n', 'dependency cycle'],
        ['duplicate-physical', single('duplicate-physical.rxbin', ('  DEPENDS_ON = "' + source + '"\n').repeat(2)),
            'duplicate dependency'],
        ['duplicate-logical', rule + build('duplicate-logical-dependency.rxbin', '', source, 'duplicate_source') +
            build('duplicate-logical.rxbin', logicalEdge('duplicate_source').repeat(2)) + select('duplicate-logical.rxbin'),
            'duplicate dependency'],
        ['duplicate', rule + build('same.rxbin').repeat(2) + select('same.rxbin'), 'duplicate target'],
    ];
    for (const [name, text, ...diagnostics] of invalid) invoke(plan(name, text), [], diagnostics, 'error');

    const executable = plan('create-exe', single('demo').replaceAll('compile_program', 'create_exe')
        .replace('COMPILE PROGRAM', 'CREATE EXE'));
    invoke(executable, [], ['CREATE EXE:']);
    assert(exists(win ? 'demo.exe' : 'demo'));
    const run = plan('run', `${rule}RULE run_program
  ACTION = "RUN"
END RULE;
${build('run-program.rxbin')}BUILD "run-demo"
  RULE = run_program
  INPUT = "${base}/run-program.rxbin"
  DEPENDS_ON = "${base}/run-program.rxbin"
  WORK_DIR = "."
  ARGUMENT = "-a" "${example}"
  RUNTIME_ARGUMENT = "${example}"
  RUNTIME_ARGUMENT = "${readme}"
  STDIN = ""
END BUILD;
DEFAULT "run-demo";
`);
    const result = invoke(run, ['--verbose', '--env', 'RXBUILD_PHASE92=enabled', '--unset-env', 'RXBUILD_PHASE92_UNUSED'],
        ['RXBUILD: ran', 'RXBUILD DEMO: generated program executed', 'RXBUILD ENVIRONMENT: overrides=1 unset=1']);
    count(result, 'runtime_argument=', 2);
    const dry = plan('dry-run', single('dry-run.rxbin'));
    assert(!invoke(dry, ['--dry-run', '--verbose'], ['state=dry-run', 'RXBUILD: would build']).includes('RXBUILD: built'));
    assert(!exists('dry-run.rxbin'));
}

const {values} = parseArgs({options: {source: {type: 'string'}, rxbuild: {type: 'string'}}});
const work = fs.mkdtempSync(path.join(tmpdir(), 'rxbuild-graph-'));
try {
    exercise(path.resolve(values.rxbuild), path.resolve(values.source), fs.realpathSync(work));
    console.log('RXBUILD_TEST|PASS');
} catch (error) {
    console.error('RXBUILD_TEST|FAIL|' + error.message);
    process.exitCode = 1;
} finally { fs.rmSync(work, {recursive: true}); }
