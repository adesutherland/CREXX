'use strict';

// One setup owns both compiler modes. Every reader revalidates all live
// inputs and persisted outputs before invoking the VM or lazily linking.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const {createHash} = require('node:crypto');
const {parseArgs, isDeepStrictEqual} = require('node:util');
const win = process.platform === 'win32';
const digest = data => createHash('sha256').update(data).digest('hex');
const checksum = file => digest(fs.readFileSync(file));
const normal = name => win ? name.toLowerCase() : name;
const tool = (bin, name) => path.join(bin, name + (win ? '.exe' : ''));
const modeFlags = mode => mode === 'noopt' ? ['-n'] : [];
const modes = ['opt','noopt'];
const helper = path.join(__dirname, 'contract_fixture_lock.cmake');

function filename(value) {
    assert(value && value !== '.' && value !== '..' && !/[\\/]/.test(value), 'expected one filename');
    return value;
}
function files(root) {
    if (!fs.existsSync(root)) return [];
    return fs.readdirSync(root,{recursive:true}).filter(name => fs.statSync(path.join(root,name)).isFile()).sort();
}
function run(argv, cwd, {status=0, input, strict=false} = {}) {
    // A shared file descriptor preserves stderr/stdout order and raw bytes.
    const temp = fs.mkdtempSync(path.join(os.tmpdir(),'crexx-contract-output-'));
    try {
        const file = path.join(temp,'combined');
        const fd = fs.openSync(file, 'w');
        let result;
        try {
            result = spawnSync(argv[0],argv.slice(1),{cwd,input,stdio:['pipe',fd,strict?'pipe':fd],maxBuffer:32<<20});
        } finally { fs.closeSync(fd); }
        if (result.error) throw result.error;
        const raw = fs.readFileSync(file);
        assert(result.status !== null && (status === null ? result.status !== 0 : result.status === status) &&
            !(strict && result.stderr.length), argv.join(' ') + '\n' + raw.subarray(-12000) + (result.stderr || ''));
        return raw;
    } finally { fs.rmSync(temp,{recursive:true}); }
}
function args(extra={}) {
    const string = {type:'string'}, boolean = {type:'boolean'};
    return parseArgs({args: process.env.CREXX_FIXTURE_ARGS ? JSON.parse(process.env.CREXX_FIXTURE_ARGS) : process.argv.slice(2),
        options:{bindir:string,'fixture-dir':string,prepare:boolean,noopt:boolean,linked:boolean,...extra}}).values;
}

class Fixture {
    constructor(options, root, inputs) {
        this.options = options;
        this.bin = path.resolve(options.bindir);
        this.root = root;
        this.cache = path.join(root, 'prepared');
        this.sources = path.join(root,'sources');
        this.fresh = !options['fixture-dir'];
        this.mode = options.noopt ? 'noopt' : 'opt';
        this.inputs = [__filename,helper,...inputs, ...['rxc','rxas','rxlink','rxvm'].map(name=>tool(this.bin,name)),
            ...fs.readdirSync(this.bin).filter(name=>/\.(?:rxbin|rxplugin|dll|dylib|so.*)$/.test(name))
                .map(name=>path.join(this.bin,name)).filter(file=>fs.statSync(file).isFile())];
        this.identity = digest(JSON.stringify(this.inputs.sort().map(file=>[fs.realpathSync(file),checksum(file)])));
        this.seen = new Set();
        this.invalidSeen = new Set();
    }
    required(manifest) {
        const names = [];
        for (const [stem, spec] of Object.entries(manifest.cases)) {
            for (const output of ['program', ...spec.providers.map(p=>path.parse(filename(p.filename)).name)])
                for (const mode of modes) for (const ext of ['.rxas','.rxbin'])
                    names.push(path.join(mode, filename(stem),output+ext));
        }
        return names;
    }
    restore() {
        try {
            const saved = JSON.parse(fs.readFileSync(path.join(this.cache,'manifest.json')));
            if (saved.identity !== this.identity || !saved.cases || !saved.invalid ||
                !isDeepStrictEqual(files(this.sources),Object.keys(saved.sources).sort())) return false;
            for (const name of this.required(saved))
                if (!saved.artifacts[name] || !fs.statSync(path.join(this.cache,name)).size) return false;
            for (const [root,inventory] of [[this.cache,saved.artifacts],[this.sources,saved.sources]])
                for (const [name,value] of Object.entries(inventory))
                    if (checksum(path.join(root,name)) !== value) return false;
            this.manifest = saved;
            return true;
        } catch { return false; }
    }
    exercise(test) {
        if (this.fresh || !this.restore()) {
            assert(this.fresh || this.options.prepare, 'Missing/stale Classic preparation. Run the setup fixture');
            this.stage = fs.mkdtempSync(path.join(this.root,'.prepare-'));
            for (const dir of [this.cache,this.sources]) if (fs.existsSync(dir)) fs.rmSync(dir,{recursive:true});
            this.manifest = {identity:this.identity,cases:{},invalid:{},sources:{},artifacts:{}};
        }
        try {
            test(this);
            assert.deepEqual(new Set(Object.keys(this.manifest.cases)),this.seen);
            assert.deepEqual(new Set(Object.keys(this.manifest.invalid)),this.invalidSeen);
            if (this.stage && !this.fresh) {
                assert.deepEqual(files(this.sources), Object.keys(this.manifest.sources).sort());
                for (const name of this.required(this.manifest)) assert(fs.statSync(path.join(this.stage,name)).size > 0);
                for (const name of files(this.stage)) this.manifest.artifacts[name] = checksum(path.join(this.stage,name));
                this.publish(this.stage);
                fs.renameSync(this.stage,this.cache);
            }
        } finally {
            if (this.stage && fs.existsSync(this.stage)) fs.rmSync(this.stage,{recursive:true});
        }
    }
    publish(base) {
        const pending = path.join(base,'.manifest.json');
        fs.writeFileSync(pending,JSON.stringify(this.manifest));
        fs.renameSync(pending,path.join(base,'manifest.json'));
    }
    source(stem,name,source) {
        const relative = path.join(filename(stem),filename(name));
        const file = path.join(this.sources,relative);
        fs.mkdirSync(path.dirname(file), {recursive:true});
        fs.writeFileSync(file,source);
        this.manifest.sources[relative] = digest(source);
        return file;
    }
    case(stem,source,expected,{classic=true,status=0,contains=[],strict=false,providers=[],
        name=classic?'program.rexx':'program.crexx',linked=this.options.linked}={}) {
        const stems = providers.map(p=>path.parse(filename(p.filename)).name);
        assert(new Set(['program',...stems.map(normal)]).size === 1+stems.length &&
            !providers.some(p=>normal(p.filename)===normal(name)), 'distinct auxiliary provider owners required');
        const signature = {source:digest(source),classic,status,filename:filename(name),
            providers:providers.map(p=>({filename:p.filename,source:digest(p.source),flags:p.flags || []}))};
        this.seen.add(stem);
        if (this.stage) {
            this.manifest.cases[stem] = signature;
            const inputs = [this.source(stem,name,source),...providers.map(p=>this.source(stem,p.filename,p.source))];
            for (const mode of this.fresh ? [this.mode] : modes) {
                const dir = path.join(this.stage,mode,stem);
                fs.mkdirSync(dir,{recursive:true});
                inputs.forEach((file,i)=>{
                    const output = path.join(dir,i ? stems[i-1] : 'program');
                    run([tool(this.bin,'rxc'),...modeFlags(mode),...(providers[i-1]?.flags || []),
                        '-i',this.bin,'-o',output,file],dir,{strict:true});
                    run([tool(this.bin,'rxas'),'-o',output+'.rxbin',output],dir,{strict:true});
                });
            }
        }
        assert.deepEqual(this.manifest.cases[stem],signature,'Classic fixture source/mode mismatch: '+stem);
        if (this.options.prepare) return;
        const base = this.stage || this.cache;
        const dir = path.join(base,this.mode,stem);
        const libs = [...['library','classlib',...(classic?['rxfnsc']:[])].map(name=>path.join(this.bin,name+'.rxbin')),
            ...stems.map(name=>path.join(dir,name+'.rxbin'))];
        const image = path.join(dir,linked?'program_image.rxbin':'program.rxbin');
        const relative = path.relative(base,image);
        if (linked && !(fs.existsSync(image) && this.manifest.artifacts[relative] === checksum(image))) {
            const pending = path.join(dir,'.program_image.rxbin');
            if (fs.existsSync(pending)) fs.unlinkSync(pending);
            try {
                run([tool(this.bin,'rxlink'),'-o',pending,path.join(dir,'program.rxbin'),...libs],dir,{strict:true});
                fs.renameSync(pending,image);
                this.manifest.artifacts[relative] = checksum(image);
                if (!this.fresh) this.publish(base);
            } finally { if (fs.existsSync(pending)) fs.unlinkSync(pending); }
        }
        const raw = run([tool(this.bin,'rxvm'),image,...(linked?[]:libs)],dir,{status,strict});
        const value = Buffer.isBuffer(expected) ? raw : new TextDecoder('utf-8',{fatal:true}).decode(raw).replaceAll('\r\n','\n');
        if (expected !== undefined) assert.deepEqual(value,expected,stem+' unexpected output: '+value);
        for (const part of contains) assert(value.includes(part), stem+' missing diagnostic: '+part+'\n'+value);
    }
    invalid(stem,source,diagnostics,name='program.rexx') {
        const signature = {source:digest(source),name,diagnostics,status:2};
        this.invalidSeen.add(stem);
        if (this.stage) {
            const file = this.source(stem,name,source);
            const text = run([tool(this.bin,'rxc'),'--diagnostics','raw','-i',this.bin,'-o',
                path.join(this.stage,stem+'_invalid'),file],this.stage,{status:2}).toString();
            assert(diagnostics.some(part=>text.includes(part)),source+'\n'+text);
            this.manifest.invalid[stem] = signature;
        }
        assert.deepEqual(this.manifest.invalid[stem],signature,'source diagnostic preparation mismatch: '+stem);
    }
}
function exercise(options,inputs,test) {
    const fresh = !options['fixture-dir'];
    assert(!fresh || !options.prepare, '--prepare requires --fixture-dir');
    const root = fresh ? fs.mkdtempSync(path.join(os.tmpdir(),'crexx-contract-')) : path.resolve(options['fixture-dir']);
    try {
        fs.mkdirSync(root,{recursive:true});
        const lock = path.join(root,'prepare.lock');
        if (!fresh && process.env.CREXX_FIXTURE_LOCK !== lock) {
            const result = spawnSync('cmake',['-P',helper],{stdio:'inherit',env:{
                ...process.env,CREXX_FIXTURE_NODE:process.execPath,CREXX_FIXTURE_LOCK:lock,
                CREXX_FIXTURE_DRIVER:process.argv[1], CREXX_FIXTURE_ARGS:JSON.stringify(process.argv.slice(2))}});
            if (result.error) throw result.error;
            assert.equal(result.status,0);
            return;
        }
        new Fixture(options,root,inputs).exercise(test);
    } finally { if (fresh) fs.rmSync(root,{recursive:true}); }
}
module.exports = {args,exercise,Fixture,run,tool,win};
