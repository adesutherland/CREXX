'use strict';

// All release ZIPs use the CMake installation that produced the package.
// Keep the prefix and POSIX link names intact when moving it into a new tree.
const {execFileSync} = require('node:child_process');
const {createHash} = require('node:crypto');
const fs = require('node:fs');
const {basename, dirname, join, resolve} = require('node:path');

function digest(path) {
    const hash = createHash('sha256');
    const fd = fs.openSync(path, 'r');
    try {
        const buffer = Buffer.allocUnsafe(Math.max(1, Math.min(fs.fstatSync(fd).size, 1024 * 1024)));
        let n;
        while ((n = fs.readSync(fd, buffer)) !== 0) hash.update(buffer.subarray(0, n));
        return hash.digest('hex');
    } finally {
        fs.closeSync(fd);
    }
}

function local(name) {
    if (!name || /[\\:\r\n]/.test(name) || name.split('/').some(p => !p || p === '..' || p === '.'))
        throw Error('Nonlocal archive entry: ' + name);
}

function files(root) {
    const result = [];
    function visit(prefix) {
        for (const entry of fs.readdirSync(join(root, prefix), {withFileTypes: true})) {
            const name = prefix + entry.name;
            local(name);
            if (entry.isDirectory()) visit(name + '/');
            else {
                const file = join(root, name);
                if (entry.isSymbolicLink()) local(fs.readlinkSync(file));
                if (!fs.statSync(file).isFile()) throw Error('Unexpected archive member: ' + name);
                result.push(name);
            }
        }
    }
    visit('');
    return result.sort();
}

function inventory(root, excludeName) {
    return Object.fromEntries(files(root).filter(name => name !== excludeName)
        .map(name => [name, digest(join(root, name))]));
}

function tar(cwd, ...args) {
    return execFileSync('cmake', ['-E', 'tar', ...args], {cwd, encoding: 'utf8', maxBuffer: 64 * 1024 * 1024});
}

function archive(payload, target) {
    local(basename(payload));
    if (files(payload).length === 0) throw Error('Empty release payload');
    fs.mkdirSync(dirname(target), {recursive: true});
    tar(dirname(payload), 'cf', resolve(target), '--format=zip', '--', basename(payload));
}

function extract(archivePath, destination) {
    const file = resolve(archivePath);
    const names = tar(dirname(file), 'tf', file).trimEnd().split(/\r?\n/);
    const entries = tar(dirname(file), 'tvf', file).trimEnd().split(/\r?\n/);
    if (entries.length !== names.length) throw Error('Unexpected multiline archive entry');
    const members = new Set();
    const links = new Set();
    for (const [i, raw] of names.entries()) {
        const name = raw.replace(/\/$/, '');
        local(name);
        if (members.has(name)) throw Error('Duplicate archive entry: ' + name);
        members.add(name);
        if (entries[i].startsWith('l')) {
            const marker = ' ' + name + ' -> ';
            const at = entries[i].indexOf(marker);
            if (at === -1) throw Error('Unexpected archive link: ' + name);
            local(entries[i].slice(at + marker.length));
            links.add(name);
        } else if (!/^[-d]/.test(entries[i])) throw Error('Unexpected archive type: ' + name);
    }
    // Validate every parent before unpacking. A plugin may add files under
    // the core prefix but must never write through an alias or replace it.
    for (const name of members) {
        for (let p = name; p !== '.'; p = dirname(p).replaceAll('\\', '/')) {
            const existing = fs.lstatSync(join(destination, p), {throwIfNoEntry: false});
            if ((existing && !existing.isDirectory()) || (p !== name && links.has(p)))
                throw Error('Archive entry collision: ' + name);
        }
    }
    fs.mkdirSync(destination, {recursive: true});
    const fresh = fs.mkdtempSync(join(destination, '.extract-'));
    try {
        tar(fresh, 'xf', file);
        for (const name of files(fresh)) {
            const target = join(destination, name);
            fs.mkdirSync(dirname(target), {recursive: true});
            fs.renameSync(join(fresh, name), target);
        }
    } finally {
        fs.rmSync(fresh, {recursive: true});
    }
}

module.exports = {digest, archive, extract, files, inventory};
