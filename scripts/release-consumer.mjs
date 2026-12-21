// Synchronous release checks run from isolated consumer directories. Persist
// complete command output in the workflow's QA directory, even on failure.
import fs from 'node:fs'
import {join, resolve, win32} from 'node:path'
import {spawnSync} from 'node:child_process'
import {parseArgs} from 'node:util'

export const ext = process.platform === 'win32' ? '.exe' : ''
export const json = (path, data) => fs.writeFileSync(path, JSON.stringify(data, null, 2) + '\n')

// Reject an old configure before a new archive or manifest can claim its files.
export function checkBuildRevision(dir, commit) {
    const records = fs.readFileSync(join(dir, 'BUILDINFO'), 'utf8').split(/\r?\n/).filter(line => line.startsWith('commit='))
    if (!/^[0-9a-f]{40}$/.test(commit) || records.length !== 1 || records[0] !== 'commit=' + commit)
        throw Error('Core BUILDINFO source revision mismatch')
}

export function argumentsFor(component) {
    const names = ['build', 'output', 'platform', 'toolchain', 'commit',
        ...(component === 'sdk' ? ['core'] : ['source', 'preferred-vm', 'payload'])]
    const {values} = parseArgs({options: Object.fromEntries(names.map(key => [key, {type: 'string'}]))})
    for (const key of names) {
        if (!values[key] && key !== 'payload') throw Error('Missing --' + key)
        if (values[key] && ['source', 'build', 'output', 'payload', 'core'].includes(key))
            values[key] = resolve(values[key])
    }
    for (const key of ['platform', 'toolchain', 'commit'])
        if (!/^[a-zA-Z0-9_-]+$/.test(values[key])) throw Error('Invalid --' + key)
    if (component === 'core' && !['rxbvm', 'rxtvm'].includes(values['preferred-vm']))
        throw Error('Invalid preferred VM')
    return values
}

export function windowsExecutionEnvironment(env) {
    const system = Object.entries(env).find(([name]) => name.toUpperCase() === 'SYSTEMROOT')?.[1]
    if (!system) throw Error('Missing Windows system root')
    return {...Object.fromEntries(Object.entries(env).filter(([name]) => name.toUpperCase() !== 'PATH')),
        PATH: win32.join(system, 'System32') + ';' + system}
}

export function runner(work, logs, records = [], restrictPath = false) {
    const env = {...process.env}
    for (const name of Object.keys(env))
        if (['CREXX_HOME', 'CREXX_PROVIDER_PATH', 'CREXX_DIR', 'CMAKE_PREFIX_PATH', 'LD_LIBRARY_PATH',
             'DYLD_LIBRARY_PATH', 'DYLD_FALLBACK_LIBRARY_PATH', 'GGML_BACKEND_PATH'].includes(name.toUpperCase()))
            delete env[name]
    const execution = ext && restrictPath ? windowsExecutionEnvironment(env) : env
    return function run(label, argv, marker, {native, status = 0} = {}) {
        const path = join(logs, label + '.log')
        const fd = fs.openSync(path, 'w')
        let result
        try {
            fs.writeSync(fd, 'argv=' + JSON.stringify(argv) + '\n')
            result = spawnSync(argv[0], argv.slice(1), {cwd: work, stdio: ['ignore', fd, fd],
                env: native ? {...env, CREXX_HOME: native} : execution})
        } finally { fs.closeSync(fd) }
        if (result.error) throw result.error
        const log = fs.readFileSync(path, 'utf8').replaceAll('\r\n', '\n')
        const output = log.slice(log.indexOf('\n') + 1)
        records.push({label, returncode: result.status, expected_returncode: status})
        if (result.status !== status || /PANIC:|FAIL:|ERROR: AddressSanitizer/.test(output))
            throw Error(label + ' failed\n' + output.slice(-3000))
        if (marker && !output.includes(marker)) throw Error(label + ' missing expected output ' + marker)
        return output
    }
}
