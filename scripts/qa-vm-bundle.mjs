// Keep the VM qualification suite independent of native deliveries. The
// trusted publisher signs this small receipt only after all five receivers
// verify the same suite. Local regeneration cannot substitute for a hit.
import {execFileSync} from 'node:child_process'
import {createHash} from 'node:crypto'
import fs from 'node:fs'
import {join, resolve} from 'node:path'
import {fileURLToPath} from 'node:url'
import {sourceKey} from './qa-portable.mjs'
import {exportSuite, inspectSuite} from './qa-vm-suite.cjs'

const sha = bytes => createHash('sha256').update(bytes).digest('hex')
const producer = 'linux-x86_64'
const hex = /^[0-9a-f]{64}$/
export function key(portableKey = sourceKey(), sources = execFileSync('git',
    ['ls-tree', '-rz', 'HEAD', '--', 'interpreter/tests/vm_qual'])) {
    if (!sources.length || !hex.test(portableKey)) throw Error('missing VM suite inputs')
    return sha(Buffer.concat([Buffer.from('vm-qual-rxbin-v1:' + portableKey + '\0'), sources]))
}

export function inspect(root, digest, inputKey = key()) {
    if (typeof digest !== 'string' || !hex.test(digest) || !fs.lstatSync(root).isDirectory() ||
        !fs.lstatSync(join(root,'receipt.json')).isFile())
        throw Error('invalid VM receipt')
    const bytes = fs.readFileSync(join(root,'receipt.json'))
    if (sha(bytes) !== digest) throw Error('untrusted VM receipt')
    const data = JSON.parse(bytes)
    if (data.schema !== 1 || data.key !== inputKey || typeof data.digest !== 'string' || !hex.test(data.digest))
        throw Error('incompatible VM receipt')
    const {manifest} = inspectSuite(join(root, 'suite'), {digest: data.digest})
    if (manifest.producerProfile !== producer) throw Error('unexpected VM producer')
    return data.digest
}

if (resolve(process.argv[1] || '') === fileURLToPath(import.meta.url)) {
    const [command, root, input] = process.argv.slice(2)
    if (command === 'key') console.log(key())
    else if (command === 'inspect') console.log(inspect(root, input))
    else if (command === 'export') {
        if (process.env.CREXX_QA_PROFILE !== producer || process.platform !== 'linux' || process.arch !== 'x64')
            throw Error('expected Linux x64 producer')
        const {digest} = exportSuite({producerDir: input, donorBuildDir: input, outputDir: join(root, 'suite')})
        const bytes = JSON.stringify({schema: 1, key: key(), digest}) + '\n'
        fs.writeFileSync(join(root, 'receipt.json'), bytes, {flag: 'wx'})
        inspect(root, sha(bytes))
        console.log(sha(bytes))
    } else throw Error('expected export, inspect or key')
}
