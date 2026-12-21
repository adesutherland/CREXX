'use strict'
// Prove that inherited PowerShell module paths cannot shadow the native
// Authenticode verifier. The positive control is a retained signed setup.
const test = require('node:test')
const assert = require('node:assert/strict')
const { spawnSync } = require('node:child_process')
const { join } = require('node:path')
const fs = require('node:fs')
const { temporary } = require('../llama-package.cjs')
const { verifySignatures } = require('../test-llama-windows-installer.cjs')

test('Windows native signature verification isolates the child module path',
    { skip: process.platform !== 'win32' && 'Requires native Windows Authenticode' }, () => {
        assert(process.env.WINDOWS_SIGNED_CONTROL, 'Set WINDOWS_SIGNED_CONTROL to a retained signed setup')
        temporary('Windows signature control ', root => {
            const modules = join(root, 'modules')
            const moduleDir = join(modules, 'Microsoft.PowerShell.Security')
            fs.mkdirSync(moduleDir, { recursive: true })
            fs.writeFileSync(join(moduleDir, 'Microsoft.PowerShell.Security.psd1'),
                "@{ RootModule='shadow.psm1'; ModuleVersion='1.0'; FunctionsToExport=@('Get-AuthenticodeSignature') }")
            fs.writeFileSync(join(moduleDir, 'shadow.psm1'), "throw 'INCOMPATIBLE_MODULE_CONTROL'")
            const payload = join(root, 'payload')
            fs.mkdirSync(payload)
            fs.copyFileSync(process.env.WINDOWS_SIGNED_CONTROL, join(payload, 'signed.exe'))
            const original = process.env.PSModulePath
            try {
                process.env.PSModulePath = modules
                const broken = spawnSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command',
                    '$ErrorActionPreference="Stop"; Import-Module Microsoft.PowerShell.Security -ErrorAction Stop'],
                { encoding: 'utf8' })
                if (broken.error) throw broken.error
                assert(broken.status > 0)
                assert.match(broken.stdout + broken.stderr, /INCOMPATIBLE_MODULE_CONTROL/)
                verifySignatures(payload)
                fs.writeFileSync(join(payload, 'unsigned.exe'), 'MZ unsigned negative control')
                assert.throws(() => verifySignatures(payload), /Invalid signature/)
            } finally {
                if (original === undefined) delete process.env.PSModulePath
                else process.env.PSModulePath = original
            }
        })
    })
