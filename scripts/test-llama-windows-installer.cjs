'use strict'
// Exercise core registration, optional backends, reinstalls, removal and
// registry cleanup on a disposable Windows runner.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const os = require('node:os')
const path = require('node:path')
const { join, resolve, dirname } = path
const { args, run, copy, json, verifyManifest } = require('./llama-package.cjs')
const { extract } = require('./release-archive.cjs')
const { installer } = require('./package-llama-installer.cjs')
const { installed: checkInstalled } = require('./test-llama-installed.cjs')
const { environments } = require('../tests/native-inference/release_smoke.cjs')

function powershell(script, variables = {}) {
    const env = { ...process.env, ...variables }
    for (const key of Object.keys(env)) if (key.toUpperCase() === 'PSMODULEPATH') delete env[key]
    return run('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command',
        '$ErrorActionPreference = "Stop"; ' + script], { env, stdio: 'pipe', encoding: 'utf8' })
}
function setup(executable, destination) {
    // Start-Process -Wait waits for the NSIS child as well. /D must be last
    // and passed as the unquoted remainder, including any spaces.
    try {
        powershell('$p = Start-Process -FilePath $env:LLAMA_QA_SETUP -ArgumentList $env:LLAMA_QA_SETUP_ARGS -Wait -PassThru; exit $p.ExitCode',
            { LLAMA_QA_SETUP: executable, LLAMA_QA_SETUP_ARGS: '/S' + (destination ? ' /D=' + destination : '') })
    } finally {
        for (const name of fs.readdirSync(os.tmpdir()).filter(n => /^crexx-llama-.*-installer\.log$/.test(n))) {
            const file = join(os.tmpdir(), name)
            console.log(fs.readFileSync(file, 'utf8'))
            copy(file, join(process.env.RUNNER_TEMP, 'proof', name))
        }
    }
}
function machineEnvironment() {
    return powershell([
        "$k=[Microsoft.Win32.Registry]::LocalMachine.OpenSubKey('SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment')",
        "foreach ($name in 'Path','CREXX_HOME','REXX_HOME') {",
        "if ($k.GetValueNames() -contains $name) { $k.GetValueKind($name); $k.GetValue($name,$null,'DoNotExpandEnvironmentNames') } else { 'missing' } }"
    ].join('\n'))
}
function verifySignatures(root) {
    console.log(powershell('Import-Module Microsoft.PowerShell.Security -ErrorAction Stop; ' +
        'Get-ChildItem -LiteralPath $env:LLAMA_SIGNED_ROOT -Recurse -File | ' +
        'Where-Object { $_.Extension -in ".exe", ".dll", ".rxplugin" } | ForEach-Object { ' +
        '$sig = Get-AuthenticodeSignature -LiteralPath $_.FullName; ' +
        'if ($sig.Status -ne "Valid") { throw "Invalid signature: $($_.FullName): $($sig.Status)" }; ' +
        'Write-Output "Verified $($_.FullName)" }', { LLAMA_SIGNED_ROOT: root }))
}
async function main() {
    assert(process.platform === 'win32' && process.env.GITHUB_ACTIONS === 'true', 'Disposable Windows runner only')
    const options = args(['work','makensis'], ['version','signed-set'])
    const work = resolve(options.work), core = join(work, 'core/CREXX-windows-x64')
    const installed = join(work, 'cREXX installed with spaces'), manager = join(installed, 'bin/crexx-llama.exe')
    const before = machineEnvironment()
    assert(!fs.existsSync(installed), 'QA prefix already exists')
    const signedSet = options['signed-set']
    const signed = pattern => {
        const names = Object.keys(json(signedSet).files).filter(name => pattern.test(name))
        assert.equal(names.length, 1)
        return join(dirname(signedSet), names[0])
    }
    let coreSetup = join(work, 'core-qa-setup.exe')
    if (signedSet) {
        verifySignatures(dirname(signedSet))
        coreSetup = signed(/^CREXX-.*-setup\.exe$/)
    } else run(options.makensis, ['/V2', '/DCREXX_PAYLOAD_DIR=' + core, '/DCREXX_OUTFILE=' + coreSetup,
        join(__dirname, '../packaging/windows/crexx.nsi')])
    setup(coreSetup, installed)
    assert(fs.statSync(join(installed, 'core-package.json')).isFile())
    const coreEnvironment = machineEnvironment()
    const backends = process.env.INCLUDE_CUDA === '1' ? ['vulkan', 'cuda'] : ['vulkan']
    const installers = {}
    for (const backend of backends) {
        const dir = join(work, 'retained', backend), zips = fs.readdirSync(dir).filter(n => n.endsWith('.zip'))
        assert.equal(zips.length, 1)
        const unpack = join(work, 'plugin-' + backend)
        extract(join(dir, zips[0]), unpack)
        const output = signedSet ? signed(new RegExp('-' + backend + '-signed-setup\\.exe$')) : join(work, 'llama-' + backend + '-qa-setup.exe')
        if (!signedSet) installer({ core, plugin: join(unpack, 'CREXX-windows-x64'), manager: join(work, 'manager'),
            'unsigned-qa': true, makensis: options.makensis, output, version: (options.version || '1.0.0').replace(/^crexx-/, '') })
        installers[backend] = output
        setup(output)
        assert.match(run(manager, ['status'], {stdio: 'pipe', encoding: 'utf8'}), /Active backend: vulkan/)
    }
    if (signedSet) verifySignatures(installed)
    const model = join(installed, 'user-model.gguf')
    fs.writeFileSync(model, 'user-owned data')
    const use = backend => run(manager, ['use', backend], {env: environments().consumer})
    for (const backend of backends) {
        use(backend)
        await checkInstalled(installed, join(work, 'proof/consumer-' + backend))
    }
    use('vulkan')
    setup(installers.vulkan, installed)
    verifyManifest(installed, 'llama-package.json')
    for (const backend of [...backends].reverse()) {
        const store = join(installed, '.llama-backends', backend)
        setup(join(store, 'uninstall.exe'))
        assert(!fs.existsSync(store), 'Uninstaller left ' + store)
    }
    assert(!fs.existsSync(manager) && !fs.existsSync(join(installed, 'bin/rxllama.rxplugin')))
    assert.equal(fs.readFileSync(model, 'utf8'), 'user-owned data')
    assert.equal(machineEnvironment(), coreEnvironment)
    const hello = join(work, 'core consumer/hello.crexx')
    copy(join(installed, 'examples/hello.crexx'), hello)
    const result = run(join(installed, 'bin/crexx.exe'), [hello], { stdio: 'pipe', encoding: 'utf8' })
    assert.match(result, /hello CREXX world!/)
    fs.writeFileSync(join(work, 'proof/core-after-removal.log'), result)
    setup(installers.vulkan)
    const registration = fs.readFileSync(join(installed, '.llama-installer/registration-id'), 'utf8').trim()
    setup(join(installed, 'Uninstall.exe'))
    assert(!fs.existsSync(installed), 'Core uninstall left ' + installed)
    assert.equal(machineEnvironment(), before)
    for (const backend of backends) {
        const key = 'Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\CREXX.llama.' + registration + '.' + backend
        powershell('$root=[Microsoft.Win32.RegistryKey]::OpenBaseKey("LocalMachine","Registry64"); ' +
            'if ($root.OpenSubKey($env:REG_KEY)) {throw "Stale backend uninstall registration"}', { REG_KEY: key })
    }
    console.log('PASS: native Rexx switcher and Windows installer lifecycle', signedSet ? 'signed' : 'unsigned')
}
module.exports = { verifySignatures }
if (require.main === module) main().catch(error => { console.error(error); process.exitCode = 1 })
