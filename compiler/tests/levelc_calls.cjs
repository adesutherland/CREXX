'use strict';

// Only inject controlled pending events into the compiled RXAS. All
// invocation policy, delivery, condition queries and results stay in cREXX.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const keys = ['rxc','rxas','rxlink','rxvm','bindir','source','sourcedir','workdir','mode','scenario','case'];
const {values: args} = parseArgs({options: Object.fromEntries(keys.map(key => [key, {type: 'string'}]))});
assert(['opt','noopt'].includes(args.mode));
for (const key of keys.slice(0, 8)) if (args[key]) args[key] = path.resolve(args[key]);
const ext = args.mode === 'noopt' ? ['-n'] : [];
const libraries = ['library','classlib','rxfnsc'].map(name => path.join(args.bindir, name));
const source = name => path.join(args.sourcedir, name);
const win = process.platform === 'win32';
const normal = data => win ? data.toString().replaceAll('\r\n','\n') : data.toString();
const queue = 'rexxactivation.rexxactivationarguments.queuecallcondition';

function inject(text, scenario) {
    const start = text.indexOf('__rxcp_levelc_body() .locals=');
    const end = text.indexOf('__rxcp_levelc_call_trap_dispatch() .locals=', start);
    assert(start >= 0 && end > start && !text.includes('§' + queue + '() .expose='));
    let body = text.slice(start, end);
    const policies = [...body.matchAll(/   call3 r\d+,§rexxactivation\.rexxactivationarguments\.setcallpolicy\(\),[^\n]+\n/g)];
    const override = /   call3 r\d+,§rexxactivation\.rexxactivationarguments\.setsignalpolicy\(\),[^\n]+\n/.exec(body);
    const dispatch = /   call4 r\d+,__rxcp_levelc_call_trap_dispatch\(\),[^\n]*\n/;
    const after = m => m.index + m[0].length;
    function locate(from, pattern, before = false) {
        const m = pattern.exec(body.slice(after(from)));
        assert(m, 'missing generated checkpoint ' + pattern);
        return after(from) + (before ? m.index : after(m));
    }
    let sites;
    if (scenario === 'policy') {
        assert.equal(policies.length, 2);
        sites = policies.map((policy, i) => [after(policy), 3 + i*2, 'Élan 😀']);
    } else if (scenario === 'override') {
        sites = [[locate(override, dispatch), 4, 'replaced']];
    } else if (scenario === 'lifecycle') {
        const calls = [...body.matchAll(/   call4 r\d+,__rxcp_levelc_body\(\),[^\n]*\n/g)];
        assert.equal(calls.length, 2);
        sites = [[after(policies[0]), 3, 'first'], [locate(/   load r\d+,"first"\n/.exec(body), /   say r\d+\n/), 4, 'again'],
            [after(override), 6, 'off'], [locate(calls[1], dispatch, true), 9, 'parent']];
    } else if (scenario === 'conditions') {
        sites = [];
        for (const marker of body.matchAll(/   \.srcstep \d+ \d+ 6 "levelc_call_condition_matrix\.rexx" (\d+) 1 4 "nop"\n/g)) {
            const next = body.indexOf('   .srcstep ', after(marker));
            const checkpoint = dispatch.exec(body.slice(after(marker), next));
            if (checkpoint) sites.push([after(marker) + checkpoint.index, Number(marker[1]),
                ['error','failure','halt','notready'][sites.length], sites.length + 2]);
        }
        assert.deepEqual(sites.map(site => site[1]), [4,7,10,13]);
    } else if (scenario === 'buffered_halt') {
        sites = [[locate(policies[0], dispatch), 3,'initial',4],
            [locate(/   load r\d+,"inside"\n/.exec(body), /   say r\d+\n/), 8,'buffered',4]];
    } else {
        const events = {missing: [[3,'missing']], external: [[5,'external']], exit: [[3,'exit']],
            boundaries: [[4,'if'],[9,'when'],[15,'do']], transfers: [[4,'leave'],[11,'exit'],[17,'return']]}[scenario];
        assert.equal(policies.length, events.length);
        sites = events.map((event,i) => [locate(policies[i], dispatch), ...event]);
    }
    const maximum = Math.max(...[...body.matchAll(/\br(\d+)\b/g)].map(m => Number(m[1])));
    assert(Number.isSafeInteger(maximum));
    for (let i = sites.length-1; i >= 0; --i) {
        const [at, line, description, condition = 2] = sites[i];
        if (i) assert(at > sites[i-1][0], 'event sites are not in source order');
        const r = maximum + 1 + i*6;
        const snippet = `   load r${r},${condition}
   load r${r+1},"${description}"
   load r${r+2},${line}
   setflags a3,256
   setflags r${r+1},768
   call4 r${r+3},§${queue}(),a3,r${r},r${r+1},r${r+2}
`;
        body = body.slice(0, at) + snippet + body.slice(at);
    }
    body = body.replace(/(__rxcp_levelc_body\(\) \.locals=)\d+/, (_, prefix) => prefix + (maximum + 1 + sites.length*6));
    return text.slice(0, start) + body + text.slice(end) + `
§${queue}() .expose=${queue}
   .meta "${queue}"="b" ".boolean" §${queue}() "condition=.int,description=.string,line=.int"
   .meta "${queue}"=".autoload" "rxfnsc"
`;
}

function exercise(root) {
    const file = name => path.join(root, name);
    const exit = args.case.startsWith('exit-');
    function run(tool, argv, status = 0, expected = '', cwd = root) {
        const result = spawnSync(args[tool], argv, {cwd, maxBuffer: 32<<20});
        if (result.error) throw result.error;
        const output = normal(Buffer.concat([result.stdout, result.stderr]));
        assert(result.status !== null && (status === 'failure' ? result.status !== 0 : result.status === status),
            tool + ' ' + argv.join(' ') + '\n' + output);
        if (exit) assert.deepEqual(result.stdout, Buffer.from(win ? expected.replaceAll('\n', '\r\n') : expected));
        return output;
    }
    function compile(stem, {input, search = false, routine = false, scenario, flags = [], binaryOnly = false} = {}) {
        const cwd = binaryOnly ? file('binary_only') : root;
        fs.mkdirSync(cwd, {recursive:true});
        const assembly = path.join(cwd, stem + '.rxas');
        const binary = path.join(cwd, stem + '.rxbin');
        const original = input || source(stem + '.rexx');
        if (binaryOnly) fs.copyFileSync(original, path.join(cwd, path.basename(original)));
        const imports = binaryOnly ? ['-i',root] : search ? ['-s',args.sourcedir] : [];
        const invoke = (tool, argv) => run(tool, argv, 0, '', cwd);
        invoke('rxc', [...imports, '-i', args.bindir, ...ext, ...(routine ? ['--levelc-routine'] : []), ...flags,
            '-o', assembly, binaryOnly ? path.join(cwd, path.basename(original)) : original]);
        const text = fs.readFileSync(assembly, 'utf8').replaceAll('\r\n','\n');
        const modified = file(stem + '_injected.rxas');
        if (scenario) fs.writeFileSync(modified, inject(text, scenario));
        invoke('rxas', ['-o',binary,scenario ? modified : assembly]);
        if (routine && !exit) {
            assert(text.includes('.expose=') && text.includes('__rxcp_levelc_body()'));
            assert.doesNotMatch(text, /^main\(\) \.locals=/m);
        }
        return {binary, text};
    }
    function link(stem, binaries, cwd = root) {
        const image = file(stem + '_linked.rxbin');
        run('rxlink', ['-o',image,...binaries,...libraries.map(name=>name + '.rxbin')], 0, '', cwd);
        return image;
    }
    function directLinked(stem, options, cases) {
        const {binary} = compile(stem, options);
        for (const executable of [binary, link(stem, [binary])])
            for (const [mode, status, output] of cases)
                run('rxvm', [executable,...libraries,...(mode ? ['-a',mode] : [])], status, output);
    }

    if (args.case === 'exit-whole') {
        directLinked('levelc_exit_whole', {input:args.source}, [
            ['main',7],['bare',0],['local',8,'deepest;rc=77\n'],['private',9],['function',10],['actual',10],
            ['assign',10],['return_expr',10],['loop',13,'loop=1\n'],['empty',0],['text',0]]);
        directLinked('levelc_exit_eof_main', {}, [['',0,'top\n']]);
        directLinked('levelc_exit_eof_local', {}, [['',0,'last\nresumed=RESULT\n']]);
    } else if (args.case === 'exit-handler') {
        directLinked('levelc_exit_handler', {input:args.source, scenario:'exit'}, [['',12,'handler\n']]);
    } else if (args.case === 'exit-external') {
        const binaries = ['provider','eof_provider','consumer'].map(name =>
            compile('levelc_exit_' + name, {search:true, routine:name !== 'consumer'}).binary);
        run('rxvm', [link('levelc_exit', binaries)], 0, 'value=雪|00|2|77\nevaluated-once\nonce=once|77\n' +
            'empty=VAR|0|77\nbare=LIT|77\nprovider-end\nprovider-resumed\neof=LIT|77\n');
    } else if (args.case === 'delayed') {
        const scenario = args.scenario || 'policy';
        const {binary} = compile('levelc_call_' + scenario + '_' + args.mode, {input:args.source, scenario});
        const output = run('rxvm', [binary,...libraries], scenario === 'missing' ? 'failure' : 0);
        if (scenario === 'missing') {
            assert(output.includes('RXC-LC-16.1: Label not found: ABSENT'), output);
            assert(output.includes('source: levelc_call_missing_delayed_handler.rexx:3:1: nop'), output);
            return;
        }
        assert.equal(output, {
            policy:'caught=ERROR|Élan 😀|CALL|DELAY|3|0\nlocal-after=old|old|\nbif-after=old|old|\n',
            boundaries:'trap=4|ERROR|if\nif-body\ntrap=9|ERROR|when\nwhen-body\ntrap=15|ERROR|do\ndo-body\n',
            transfers:'trap=4|ERROR|leave\nafter-leave\ntrap=17|ERROR|return\nafter-return\ntrap=11|ERROR|exit\n',
            lifecycle:'caught=ERROR|first|DELAY|CALL|0|old|3\nfirst\ncaught=ERROR|again|DELAY|CALL|0|old|4\n' +
                'second\noff\ncaught=ERROR|parent|DELAY|CALL|0|old|9\nafter-child\nparent=|old\n',
            conditions:'caught=ERROR|error||CALL|DELAY|4|0\ncaught=FAILURE|failure||CALL|DELAY|7|0\n' +
                'caught=HALT|halt||CALL|DELAY|10|0\ncaught=NOTREADY|notready||CALL|DELAY|13|0\nafter=prior|prior|\n',
            buffered_halt:'caught=initial|3\ninside\ncaught=buffered|8\nafter\n',
        }[scenario]);
    } else if (args.case === 'missing-external') {
        for (const kind of ['unreachable','reached']) {
            const stem = 'levelc_call_missing_' + kind;
            const {binary,text} = compile(stem, {search:true});
            assert(text.includes('RXC-LC-43.1') && !text.includes('missing_provider()'));
            const output = run('rxvm', [link(stem,[binary])], kind === 'unreachable' ? 0 : 'failure');
            if (kind === 'unreachable') assert.equal(output,'unreached-safe\n');
            else assert(output.includes('RXC-LC-43.1: Could not find routine MISSING_PROVIDER') &&
                output.includes('source: levelc_call_missing_reached.rexx:2:1: call missing_provider') &&
                !output.includes('after\n'), output);
        }
        const provider = compile('levelc_call_alias_provider', {search:true,input:source('levelc_call_alias_provider.crexx')});
        const consumer = compile('levelc_call_alias_consumer', {search:true});
        assert(consumer.text.includes('levelc_call_alias.typedentry()') && !consumer.text.includes('levelc_call_alias_provider.typedentry()'));
        assert.equal(run('rxvm',[link('alias',[consumer.binary,provider.binary])]),'alias=ALIAS-RESULT\ndone\n');
    } else if (args.case === 'external') {
        const providers = ['leaf','middle','handler'].map(name =>
            compile('levelc_call_external_' + name,{search:true,routine:true}).binary);
        providers.push(compile('levelc_call_external_bg',{search:true,input:source('levelc_call_external_bg.crexx')}).binary);
        const expected = `leaf-args=3|1|0|1
leaf-data=410042|3|2|É🙂
leaf-pool=LIT
leaf-source=arg first, second, third
result=410042|410042
caller-pool=caller
leaf-args=0|0|0|0
leaf-data=|0|0|
leaf-pool=LIT
leaf-source=arg first, second, third
void=LIT|LIT
local=LOCAL
bg=BG-RESULT|BG-RESULT
caller-source=shared = 'caller'
`;
        for (const binaryOnly of [false,true]) {
            const consumer = compile('levelc_call_external_consumer',{binaryOnly,search:true,flags:['--import','levelc_call_external_bg']});
            const binaries = binaryOnly ? [consumer.binary,...providers] : [...providers,consumer.binary];
            const cwd = path.dirname(consumer.binary);
            const image = link(binaryOnly ? 'binary_only/external' : 'external', binaries, cwd);
            assert.equal(run('rxvm',[image],0,'',cwd),expected);
        }
        const trap = compile('levelc_call_external_trap',{search:true,scenario:'external'});
        assert.equal(run('rxvm',[link('trap',[trap.binary,...providers])]),'trap=ERROR|CALL|DELAY|0|LIT\nafter=prior|prior|5\n');
        const override = compile('levelc_call_signal_override',{search:true,scenario:'override'});
        assert.equal(run('rxvm',[link('override',[override.binary])]),'after-override\n');
        for (const [name, type, formals] of [['badarg','.void','frame = .string'],
            ['badreturn','.string','frame = .RexxActivationArguments'],
            ['badarity','.void','frame = .RexxActivationArguments, extra = .string'],
            ['badref','.void','frame = reference .RexxActivationArguments']]) {
            fs.writeFileSync(file(name + '.crexx'), `options levelb
namespace ${name} expose ${name}
import rexxactivation
${name}: procedure = ${type}
  arg ${formals}
  return${type === '.string' ? " 'wrong'" : ''}
`);
            const consumer = file(name + '_consumer.rexx');
            fs.writeFileSync(consumer, 'options levelc\ncall ' + name + '\n');
            const diagnostic = run('rxc',['-s',root,'-i',args.bindir,'--import',name,'-o',file(name),consumer],'failure');
            assert(diagnostic.includes('#LEVELC_CALL_SIGNATURE'),diagnostic);
        }
    } else throw Error('unknown case ' + args.case);
}

fs.mkdirSync(args.workdir, {recursive:true});
const work = fs.mkdtempSync(path.join(args.workdir, 'levelc-call-'));
try { exercise(work); } finally { fs.rmSync(work,{recursive:true}); }
