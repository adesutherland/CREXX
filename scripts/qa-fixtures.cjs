'use strict';

// Ordinary VM-only QA replays the linked images with the exact four Release
// libraries. The registry authenticates archives independently of this check.
const fs = require('node:fs');
const {dirname, join} = require('node:path');
const {isDeepStrictEqual, parseArgs} = require('node:util');
const {sourceKey, digest} = require('./qa-package.cjs');

const files = [
    'bin/library.rxbin', 'bin/rxcexits.rxbin',
    'interpreter/test_rxvml_spans.rxbin', 'interpreter/test_context_output.rxbin',
    'interpreter/test_initializer_lineage.rxbin', 'interpreter/test_persistent_worker_executor.rxbin',
    ...['values', 'providers'].flatMap(name => ['.rxas', '.rxbin', '-linked.rxbin']
        .map(ext => 'langtools/tests/sustained-vm/' + name + ext))
];
const libraries = ['bin/library.rxbin', 'bin/rxcexits.rxbin', 'bin/classlib.rxbin', 'bin/rxfnsg.rxbin'];
const G_MEMBERS = 'lib/rxfnsg/rexx/stage-g/work/members';

function gMembers() {
    // The controller publishes one cohort. Stale paths in a reused build tree
    // cannot silently add or replace the byproducts declared by its owner.
    const text = fs.readFileSync(join(__dirname, '../lib/rxfnsg/rexx/CMakeLists.txt'), 'utf8');
    const match = text.match(/set\(RXFNSG_REXX_MODULES\s+([a-z0-9_\s]+)\)/);
    if (!match) throw Error('review Level G selector grammar');
    return match[1].trim().split(/\s+/).flatMap(name =>
        ['rxas', 'rxbin'].map(ext => [G_MEMBERS, name, name + '.' + ext].join('/')));
}

function hashes(root, names) {
    const base = fs.realpathSync(root);
    return Object.fromEntries(names.map(name => {
        const src = join(base, name);
        const stat = fs.lstatSync(src);
        if (!stat.isFile() || !stat.size || fs.realpathSync(src) !== src)
            throw Error('missing or invalid ordinary fixture ' + name);
        return [name, digest(src)];
    }));
}

function collect(build, output) {
    const cfg = JSON.parse(fs.readFileSync(join(build, 'qa-fixture-config.json')));
    const flags = ['CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS', 'CMAKE_C_FLAGS_RELEASE', 'CMAKE_CXX_FLAGS_RELEASE'];
    if (cfg.CMAKE_BUILD_TYPE !== 'Release' || cfg.CREXX_QA_FIXTURE_TREE ||
        flags.some(key => cfg[key]?.includes('-fsanitize=')))
        throw Error('VM fixture collection requires ordinary Release producers');
    const record = {schema: 1, configuration: 'Release', key: sourceKey('fixtures'),
        files: hashes(build, files), libraries: hashes(build, libraries)};
    fs.mkdirSync(dirname(output), {recursive: true});
    fs.mkdirSync(output);
    for (const name of files) {
        const target = join(output, name);
        fs.mkdirSync(dirname(target), {recursive: true});
        fs.copyFileSync(join(build, name), target);
    }
    if (!isDeepStrictEqual(record.files, hashes(output, files))) throw Error('ordinary fixtures changed during transfer');
    fs.writeFileSync(join(output, 'fixtures.json'), JSON.stringify(record) + '\n');
}

module.exports = {files, libraries, collect, hashes, gMembers, G_MEMBERS};
if (require.main === module) {
    if (process.argv[2] !== 'collect') throw Error('expected collect --build DIR --output DIR');
    const {values} = parseArgs({args: process.argv.slice(3), options: {build: {type: 'string'}, output: {type: 'string'}}});
    collect(values.build, values.output);
}
