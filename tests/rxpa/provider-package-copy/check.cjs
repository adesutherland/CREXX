'use strict'
// Verify real loader-relative dependency closure and public linker inputs.
const fs = require('node:fs')
const { join, basename, dirname } = require('node:path')
const assert = require('node:assert/strict')
const { spawnSync } = require('node:child_process')
const { createHash } = require('node:crypto')
const sha = file => createHash('sha256').update(fs.readFileSync(file)).digest('hex')
function verify(root, entries, sources) {
    const hashes = new Map(entries.map(item => [item.path,item.sha256]))
    assert.equal(hashes.size, entries.length, 'Duplicate published file identity')
    for (const file of sources) assert.equal(hashes.get(basename(file)), sha(file), file)
    for (const [name, expected] of hashes) assert.equal(sha(join(root,name)), expected, name)
}
function links(file, archive, linker, plugin, runtime, provider) {
    const data = JSON.parse(fs.readFileSync(file))
    assert(data.version === 1 && data.provider === 'rxcopy_provider')
    assert(fs.statSync(provider).isFile())
    assert.equal(data.link_libraries.length,2)
    verify(dirname(file),data.link_libraries,[archive,linker])
    verify(dirname(file),data.runtime_files,[plugin,runtime])
    console.log('PASS: target/concrete linker files and rxplugin runtime dependency hashes')
}
function control(partial, input, writer, proof) {
    const started = performance.now()
    fs.mkdirSync(proof,{recursive:true})
    const source = fs.readFileSync(input,'utf8')
    const roots = [...source.match(/set\(runtime_files (.*)\)/)[1].matchAll(/"([^"]+)"/g)].map(match => match[1])
    assert.equal(roots.length, partial ? 2 : 3)
    const branch = partial && source.match(/set\(branch "([^"]+)"/)[1]
    for (const mode of partial ? ['complete','different','missing'] : ['complete','missing']) {
        const output = fs.mkdtempSync(join(proof,mode + '-'))
        const config = join(proof,mode + '.cmake')
        let content = source
        if (mode === 'different') {
            const shadow = join(proof,'shadow',basename(roots[1]))
            fs.mkdirSync(dirname(shadow),{recursive:true})
            fs.copyFileSync(roots[1],shadow)
            fs.appendFileSync(shadow,'collision control')
            content = content.replace(roots[1],shadow.replaceAll('\\','/'))
        }
        if (!partial && mode === 'missing')
            content = source.split('set(runtime_files ')[0] + 'set(runtime_files "' + roots[0] + '")\n'
        fs.writeFileSync(config,content + 'set(output "' + output.replaceAll('\\','/') + '")\n')
        const held = partial && mode === 'missing' ? branch + '.held' : null
        if (held) {
            assert(!fs.existsSync(held))
            fs.renameSync(branch,held)
        }
        let result
        try {
            result = spawnSync('cmake',['-DINPUT=' + config,'-P',writer],{encoding:'utf8',maxBuffer:Infinity})
        } finally { if (held) fs.renameSync(held,branch) }
        if (result.error) throw result.error
        const log = result.stdout + result.stderr
        fs.writeFileSync(join(proof, mode + '.log'),log)
        if (mode === 'complete') {
            assert.equal(result.status,0,log)
            const manifest = JSON.parse(fs.readFileSync(join(output,(partial ? 'partial' : 'copy') + '_control.native.json')))
            verify(output,manifest.runtime_files,partial ? [...roots,branch] : roots)
        } else {
            const marker = mode === 'different' ? 'Conflicting provider dependency bytes' : 'Unresolved inference package dependencies'
            assert(result.status > 0 && log.includes(marker),log)
        }
        console.log('PASS:', mode, 'published package dependency control')
    }
    if (partial) console.log('Partial package controls seconds=' + ((performance.now()-started)/1000).toFixed(3))
}
const [mode,...args] = process.argv.slice(2)
assert(['links','partial','copy'].includes(mode))
if (mode === 'links') links(...args)
else control(mode === 'partial', ...args)
