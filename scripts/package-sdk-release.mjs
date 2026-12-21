// Qualify an installed SDK, overlaying the exact core already exercised.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {basename, dirname, join, resolve} from 'node:path'
import {fileURLToPath} from 'node:url'
import {archive, digest, extract, files, inventory} from './release-archive.cjs'
import {argumentsFor, ext, json, runner} from './release-consumer.mjs'

export function verifyCore(core, {commit, platform, toolchain}) {
    const manifest = JSON.parse(fs.readFileSync(join(core, 'core-package.json')))
    assert(manifest.schema === 1 && manifest.component === 'core' && !manifest.llama_enabled &&
        manifest.commit === commit && manifest.platform === platform && manifest.toolchain === toolchain,
        'Core revision/platform/toolchain mismatch')
    assert.deepEqual(inventory(core, 'core-package.json'), manifest.files, 'Core hash mismatch')
    assert(fs.readFileSync(join(core, 'BUILDINFO'), 'utf8').split(/\r?\n/).includes('commit=' + commit),
        'Core BUILDINFO source revision mismatch')
}

export function overlayCore(core, sdk) {
    for (const name of files(core)) {
        const source = join(core, name)
        const dest = join(sdk, name)
        fs.mkdirSync(dirname(dest), {recursive: true})
        if (fs.lstatSync(dest, {throwIfNoEntry: false})) fs.unlinkSync(dest)
        if (fs.lstatSync(source).isSymbolicLink()) fs.symlinkSync(fs.readlinkSync(source), dest)
        else fs.copyFileSync(source, dest)
    }
}

export function checkSdk(prefix, platform, build) {
    const windows = platform.startsWith('windows-')
    const required = [
        'BUILDINFO', 'VERSION', 'LICENSE', 'README.md', 'SECURITY.md', 'INSTALL-RUN.md', 'core-package.json',
        ...['crexx_version', 'crexxsaa', 'rxvml', 'rxvalue', 'rxvmcaps', 'rxvm', 'rxpa/crexxpa',
            'rxpa/crexx_version', 'platform/rxinteger'].map(name => 'include/' + name + '.h'),
        ...['CREXXConfig', 'CREXXConfigVersion', 'CREXXTargets', 'RXPluginFunction', 'WriteProviderPackage',
            'CrexxOperationContract'].map(name => 'lib/cmake/CREXX/' + name + '.cmake'),
        ...['rxsqlite', 'rxvector', 'rxconsole'].flatMap(name =>
            ['.rxplugin', windows ? '.lib' : '.a'].map(suffix => 'bin/providers/' + name + suffix)),
        ...['crexx-provider-package', 'crexx', 'rxforge', 'rxlean'].map(name => 'bin/' + name + (windows ? '.exe' : '')),
        'share/crexx/licenses/nlohmann-json/LICENSE'
    ]
    for (const name of required) assert(fs.statSync(join(prefix, name), {throwIfNoEntry: false})?.isFile(),
        'SDK is missing ' + name)
    const cache = fs.readFileSync(join(build, 'CMakeCache.txt'), 'utf8')
    const source = cache.match(/^CMAKE_HOME_DIRECTORY:INTERNAL=(.+)$/m)?.[1]
    assert(source, 'Cannot identify producer source tree')
    const dir = join(prefix, 'lib/cmake/CREXX')
    for (const name of fs.readdirSync(dir).filter(name => name.endsWith('.cmake'))) {
        const text = fs.readFileSync(join(dir, name), 'utf8').replaceAll('\\', '/')
        for (const producer of [build, source]) assert(!text.includes(producer.replaceAll('\\', '/')),
            'Producer path leaked into ' + name)
    }
}

function runProbe(prefix, logs) {
    const work = join(dirname(prefix), 'consumer with spaces')
    const probe = join(work, 'probe')
    fs.mkdirSync(work)
    fs.mkdirSync(probe)
    fs.writeFileSync(join(probe, 'CMakeLists.txt'), `cmake_minimum_required(VERSION 3.21)
project(CREXXSDKProbe NONE)
find_package(CREXX CONFIG REQUIRED PATHS "\${SDK_PREFIX}" NO_DEFAULT_PATH)
if(NOT TARGET CREXX::RXPA)
  message(FATAL_ERROR "Missing installed CREXX::RXPA export")
endif()
foreach(name IN ITEMS rxc rxas rxlink rxvm rxforge rxlean crexx)
  if(NOT EXISTS "\${CREXX_\${name}_EXECUTABLE}")
    message(FATAL_ERROR "Missing installed \${name}")
  endif()
endforeach()
`)
    const run = runner(work, logs)
    run('find-package', ['cmake', '-S', probe, '-B', join(work, 'probe-build'), '-DSDK_PREFIX=' + prefix])
    const consumer = join(work, 'native-consumer.crexx')
    fs.writeFileSync(consumer, `options levelb floats_binary
import rxfnsb
import rxfnsg
import rxsqlite
import rxvector
main: procedure = .int
  db = .binary
  if sqliteopen(":memory:", db) <> 0 then return 1
  if sqliteclose(db) <> 0 then return 2
  values = .packedfloat(1)
  call values.set(0, 1.0)
  bytes = rxvector..encodef32le(values)
  if binlength(bytes) <> 4 then return 3
  say "PASS: installed SQLite and vector native providers"
  return 0
`)
    const output = join(work, 'native/consumer')
    fs.mkdirSync(dirname(output))
    run('native-build', [join(prefix, 'bin/crexx' + ext), '--program', output, consumer, '--jobs', '1', '--native'],
        null, {native: prefix})
    run('native-run', [output + ext], 'PASS: installed SQLite and vector native providers')
}

function main(args) {
    const {build, core, output, platform, toolchain, commit} = args
    verifyCore(core, args)
    const payload = join(output, 'stage', 'CREXX-sdk-' + platform)
    const logs = join(output, 'qa')
    fs.mkdirSync(logs, {recursive: true})
    assert(!fs.existsSync(payload), 'SDK stage already exists')
    runner(output, logs)('install', ['cmake', '--install', build, '--prefix', payload])
    overlayCore(core, payload)
    checkSdk(payload, platform, build)
    assert.equal(digest(join(payload, 'BUILDINFO')), digest(join(core, 'BUILDINFO')))
    const manifest = {schema: 1, component: 'sdk', commit, platform, toolchain,
        core_manifest_sha256: digest(join(core, 'core-package.json')), files: inventory(payload)}
    json(join(payload, 'sdk-package.json'), manifest)
    const asset = join(output, 'assets', 'CREXX-sdk-' + commit + '-' + platform + '.zip')
    archive(payload, asset)
    const relocated = join(output, 'extracted with spaces')
    extract(asset, relocated)
    const installed = join(relocated, basename(payload))
    assert.deepEqual(inventory(installed, 'sdk-package.json'), manifest.files)
    assert.deepEqual(JSON.parse(fs.readFileSync(join(installed, 'sdk-package.json'))), manifest)
    checkSdk(installed, platform, build)
    runProbe(installed, logs)
    json(join(logs, 'archive.json'), {name: basename(asset), bytes: fs.statSync(asset).size,
        sha256: digest(asset), commit, platform, toolchain})
    console.log('PASS: installed SDK inventory, relocated CMake and static-provider native consumer')
}

if (resolve(process.argv[1] || '') === fileURLToPath(import.meta.url)) main(argumentsFor('sdk'))
