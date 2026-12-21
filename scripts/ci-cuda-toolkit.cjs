'use strict'
// Fetch only the pinned redistribution components used by CUDA packaging.
const fs = require('node:fs')
const path = require('node:path')
const assert = require('node:assert/strict')
const { args, digest, run, json, temporary, local, copy } = require('./llama-package.cjs')
const options = args(['root', 'platform'])
const root = path.resolve(options.root)
const lockPath = path.join(__dirname, '../.github/llama/cuda-12.9.1.json')
const lock = json(lockPath)
const identity = digest(lockPath) + ':' + options.platform
const marker = path.join(root, '.crexx-cuda-lock')
assert(['windows-x86_64', 'linux-x86_64'].includes(options.platform))
if (!fs.existsSync(marker) || fs.readFileSync(marker, 'utf8') !== identity) {
    fs.mkdirSync(root, { recursive: true })
    for (const [name, platforms] of Object.entries(lock.components)) {
        const item = platforms[options.platform]
        temporary('crexx-cuda-', work => {
            const archive = path.join(work, path.basename(item.relative_path))
            console.log('Provisioning', name)
            run('curl', ['--fail', '--location', '--output', archive,
                'https://developer.download.nvidia.com/compute/cuda/redist/' + local(item.relative_path)])
            assert(fs.statSync(archive).size === Number(item.size) && digest(archive) === item.sha256,
                'CUDA archive identity mismatch: ' + name)
            const unpack = path.join(work, 'unpacked')
            fs.mkdirSync(unpack)
            run('cmake', ['-E', 'tar', 'xf', archive], { cwd: unpack })
            const roots = fs.readdirSync(unpack)
            assert.equal(roots.length, 1)
            const component = path.join(unpack, roots[0])
            for (const entry of fs.readdirSync(component)) {
                const source = path.join(component, entry)
                if (fs.statSync(source).isDirectory())
                    fs.cpSync(source, path.join(root, entry), { recursive: true, verbatimSymlinks: true })
                else copy(source, path.join(root, 'licenses', name, entry))
            }
        })
    }
    if (options.platform.startsWith('linux') && fs.existsSync(path.join(root, 'lib')) && !fs.existsSync(path.join(root, 'lib64')))
        fs.symlinkSync('lib', path.join(root, 'lib64'))
    fs.writeFileSync(marker, identity)
}
assert(fs.statSync(path.join(root, 'bin', process.platform === 'win32' ? 'nvcc.exe' : 'nvcc')).isFile())
const notices = ['NVIDIA CUDA ' + lock.version + ' redistributable dependency notices', 'Source: ' + lock.source, '']
for (const name of Object.keys(lock.components))
    notices.push(name, fs.readFileSync(path.join(root, 'licenses', name, 'LICENSE'), 'utf8'), '')
const notice = path.join(root, 'crexx-cuda-NOTICES.txt')
fs.writeFileSync(notice, notices.join('\n'))
if (process.env.GITHUB_ENV) {
    fs.appendFileSync(process.env.GITHUB_ENV, 'CUDA_PATH=' + root + '\nCUDAToolkit_ROOT=' + root + '\nCREXX_LLAMA_CUDA_NOTICE=' + notice + '\n')
    fs.appendFileSync(process.env.GITHUB_PATH, path.join(root, 'bin') + '\n')
}
console.log('CUDA SDK ready:', root)
