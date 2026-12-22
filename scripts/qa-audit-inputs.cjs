'use strict';

// Compare actual producer input closures with the package key graph. A pin
// cuts a restore edge, but it must never hide a missing source dependency
// from the qualification of that package's next candidate.
const fs = require('node:fs');
const path = require('node:path');
const {parseArgs} = require('node:util');
const {graph} = require('./qa-actions.cjs');
const {groups,inputs,profile} = require('./qa-plan.cjs');
const {tools} = require('./qa-package.cjs');
const source = path.resolve(__dirname,'..');
const slash = value => value.replaceAll('\\','/');
const canonical = value => process.platform === 'win32' ? slash(value).toLowerCase() : slash(value);
const below = relative => relative && !path.isAbsolute(relative) && relative !== '..' && !relative.startsWith('../');
const nativeFile = /\.(?:c|cc|cpp|cxx|m|mm|s|h|hh|hpp|hxx|inc|def|inl|re|y|re2c)$/i;

function roots(host) {
    const suffix = host.startsWith('windows-') ? '.exe' : '';
    const archive = name => host==='windows-msvc' ? name+'.lib' : 'lib'+name+'.a';
    const executables = names => names.map(name=>name+suffix);
    const result = {
        foundation:['platform','rxbin'].map(archive),
        'boot-runtime':executables(tools['boot-runtime']),
        'bootstrap-tools':executables(tools['bootstrap-tools']),
        'public-rxc':[...executables(tools['public-rxc']),archive('rxclib'),archive('rxcc_lib')],
        vm:[...executables(host==='windows-msvc'?['rxbvm']:['rxbvm','rxtvm']),archive('rxvml')],
        bootstrap:[...executables(tools.bootstrap),'rxfs.rxplugin'],
        native:['rxsqlite.rxplugin','rxvector.rxplugin','rxglobalv.rxplugin'],
        'toolchain-g0':executables(tools['toolchain-g0']),
        libraries:['library.rxbin','rxcexits.rxbin','rxfnsg.rxbin','rxfnsc.rxbin','classlib.rxbin'],
        // The native G0 prerequisites exist in ordinary production trees.
        'compiler-g0':[...executables(['rxc','rxbvm','rxas-boot']),'rxfs.rxplugin']
    };
    return Object.fromEntries(Object.entries(result).map(([kind,names])=>[kind,names.map(n=>'bin/'+n)]));
}

function realPath(target) {
    const resolved = path.resolve(target);
    const trail = [];
    let current = resolved;
    while (!fs.existsSync(current)) {
        const parent = path.dirname(current);
        if (parent === current) return resolved;
        trail.unshift(path.basename(current));
        current = parent;
    }
    const physical = fs.realpathSync.native(current);
    return trail.length ? path.join(physical, ...trail) : physical;
}

function audit({build,root=source,host=profile(),targets=roots(host),data=graph(build),
                imported={},owners=groups,sourcesOnly=false}) {
    const physicalRoot = realPath(root);
    const physicalBuild = realPath(build);
    const edges = new Map(), headers = new Map();
    const relative = file => slash(path.relative(physicalBuild,realPath(path.resolve(physicalBuild,file))));
    for (const [name,edge] of data.edges) edges.set(canonical(relative(name)),edge);
    for (const [name,action] of Object.entries(imported)) headers.set(canonical(relative(name)),action.headers);
    for (const [name,files] of data.headers) headers.set(canonical(relative(name)),files);
    const errors = new Set();
    const results = {};
    for (const [kind,names] of Object.entries(targets)) {
        const {seen:closure} = inputs(kind,host,()=>null);
        const visited = new Set(), sources = new Set(), observed = new Set(), missing = new Map();
        function visit(edge) {
            if (visited.has(edge)) return;
            visited.add(edge);
            const deps = sourcesOnly ? [] : headers.get(canonical(relative(edge.main))) || [];
            function inspect(input,implicit) {
                // Cached source headers are relative to the publisher's
                // checkout. Resolve their portable names in this checkout.
                const file = realPath(input.startsWith('<SOURCE>/')
                    ? path.resolve(physicalRoot,input.slice('<SOURCE>/'.length))
                    : path.resolve(physicalBuild,input));
                const local = slash(path.relative(physicalBuild,file));
                const producer = edges.get(canonical(local));
                if (producer) {
                    visit(producer);
                    return;
                }
                // CMake-generated headers and SDK headers belong to the
                // action cache. Only source-tree inputs have package owners.
                if (below(local)) return;
                const name = slash(path.relative(physicalRoot,file));
                if (!below(name) || (!implicit && !nativeFile.test(name))) return;
                (implicit ? observed : sources).add(name);
                const mapped = owners(name);
                if (![...mapped].some(owner=>closure.has(owner)))
                    missing.set(name,edge.main);
            }
            for (const file of edge.inputs) inspect(file,false);
            // qa-actions also uses this field for custom command helpers and
            // Rexx imports, each checked by content. Audit these as declared
            // inputs, retaining all native files and every compiler dependency.
            for (const file of deps) inspect(file,edge.rule !== 'CUSTOM_COMMAND');
        }
        for (const name of names) {
            const edge = edges.get(canonical(name));
            if (edge) visit(edge);
        }
        for (const [name,via] of missing) errors.add(kind+' does not key '+name+' (via '+via+')');
        // Warm library rules can be pure copies of verified bytecode. That
        // boundary has no native inputs, but the rule must still be visible.
        if (!visited.size || (!sources.size && kind!=='libraries')) errors.add(kind+' has no native inputs in this graph');
        results[kind] = {edges:visited.size,sources:sources.size,dependencies:observed.size};
    }
    if (!Object.keys(results).length) errors.add('no package roots selected');
    if (!sourcesOnly && !Object.values(results).some(row=>row.dependencies))
        errors.add('no compiler dependency records. Audit after the build or explicitly select --sources-only');
    if (errors.size) throw Error([...errors].join('\n'));
    return results;
}

if (require.main === module) {
    const {values,positionals} = parseArgs({allowPositionals:true,options:{'sources-only':{type:'boolean'}}});
    if (positionals.length!==1) throw Error('expected BUILD_DIR [--sources-only]');
    const build = path.resolve(positionals[0]);
    const metadata = path.join(build,'qa-import.json');
    const imported = fs.existsSync(metadata) ? JSON.parse(fs.readFileSync(metadata)).imported : {};
    const results = audit({build,imported,sourcesOnly:values['sources-only']});
    for (const [kind,row] of Object.entries(results))
        console.log(kind, row.edges, 'edges,', row.sources,'native inputs,',row.dependencies,'recorded dependencies');
}
module.exports = {audit,roots};
