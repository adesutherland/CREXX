#!/usr/bin/env python3
"""Public package selection and the maintained RXAS guide's static consumer.

Use prepared products only. Exact import roots, an empty PATH and a copied VM
keep the independent core client and generated target outside compiler/SDK
runtime directories. The guide remains the single owner of its producer source.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


GUIDE = Path(__file__).resolve().parents[1] / 'doc/rxas-design.md'
RECODE = '''options levelb
import rxfnsb
import llrxbin
import llrxlink

main: procedure = .int
  img = .llrxbin..image()
  linker = .llrxlink..job()
  raw = .binary
  if \\linker.input('public-target',readbinary('public-target.rxbin')) then do
    say linker.error()
    return 1
  end
  if \\linker.link() then do
    say linker.error()
    return 1
  end
  if \\img.decode(linker.image()) then do
    say img.error()
    return 1
  end
  raw = img.encode(0)
  if <blen>(raw) = 0 then do; say img.error(); return 1; end
  if writebinary('public-target-recoded.rxbin',raw) <> <blen>(raw) then return 1
  return 0
'''
CORE = '''options levelb
import llir

main: procedure = .int
  schema = .llir..schema()
  contract = schema.finish()
  builder = .llir..builder(contract)
  at = builder.synthetic('independent public core consumer')
  fn = builder.function('main',contract.voidtype())
  entry = fn.block('entry')
  call entry.returnvoid(at)
  graph = builder.finish()
  if graph.error() <> '' then return 1
  say 'CORE|' || graph.functions() || '|' || graph.blocks() || '|' || graph.operations()
  return 0
'''
INLINE_CLIENT = r'''options levelb
import llir
import llirservices
import llirinline
import llireffects
import llirexecute

pubhandler: class implements .llirexecute..handler
  _last_x = .int
  *: factory
    _last_x = -1
    return
  execute: method = .llirexecute..outcome
    arg input = .llirexecute..request
    name = input.operation().name()
    codec = .llir..intcodec()
    out = .llirexecute..outcome('normal')
    if name == 'pub.observe' then do
      bits = input.at(1).bits()
      _last_x = <at..i64>(0) bits
      call out.add(.llirexecute..value('pub.integer', codec.parse(_last_x as .string)))
      return out
    end
    b1 = input.at(1).bits(); b2 = input.at(2).bits()
    x = <at..i64>(0) b1; y = <at..i64>(0) b2
    v = .int
    if name == 'pub.add' then v = x + y
    else v = x * y
    call out.add(.llirexecute..value('pub.integer', codec.parse(v as .string)))
    return out
  cleanup: method = .void
    arg reason = .string
    return
  last_x: method = .int
    return _last_x

make_schema: procedure = .llir..contract
  schema = .llir..schema(); family = schema.family('pub', 1)
  integer = family.type('integer', .llir..intcodec() as .object)
  op = family.operation('add')
  call op.input('left', integer); call op.input('right', integer); call op.output('value', integer)
  call op.state('none'); call op.failure('none'); call op.termination('returns')
  op = family.operation('mul')
  call op.input('left', integer); call op.input('right', integer); call op.output('value', integer)
  call op.state('none'); call op.failure('none'); call op.termination('returns')
  op = family.operation('step')
  call op.input('left', integer); call op.input('right', integer); call op.output('value', integer)
  call op.state('call'); call op.failure('none'); call op.termination('returns')
  op = family.operation('observe')
  call op.input('value', integer); call op.output('value', integer)
  call op.state('obs'); call op.failure('none'); call op.termination('returns')
  return schema.finish()

make_module: procedure = .llir..module
  arg contract = .llir..contract, hand = .int
  res = .llir..valuehandle; v1 = .llir..valuehandle; v2 = .llir..valuehandle
  h_ten = .llir..valuehandle; h_two = .llir..valuehandle
  h_ra = .llir..valuehandle; h_rb = .llir..valuehandle; cur = .llir..valuehandle
  op = .llir..opdraft; called = .llir..opview
  draft = .llir..builder(contract); at = draft.synthetic('public inline consumer')
  integer = contract.type('pub.integer')
  add_op = contract.operation('pub.add'); mul_op = contract.operation('pub.mul')
  fn_main = draft.function('main', integer); entry_main = fn_main.block('entry')
  s_x = fn_main.slot('x', integer)
  three = entry_main.constant(integer, '3', at); call entry_main.store(s_x, three, at)
  if hand then do
    v1 = entry_main.load(s_x, at); h_ten = entry_main.constant(integer, '10', at)
    v1 = entry_main.binary(add_op, v1, h_ten, at); call entry_main.store(s_x, v1, at)
    v2 = entry_main.load(s_x, at); h_two = entry_main.constant(integer, '2', at)
    v2 = entry_main.binary(mul_op, v2, h_two, at); call entry_main.store(s_x, v2, at)
    h_ra = entry_main.load(s_x, at); h_rb = entry_main.load(s_x, at)
    res = entry_main.binary(add_op, h_ra, h_rb, at)
  end
  else do
    cur = entry_main.load(s_x, at)
    op = entry_main.operation(contract.operation('pub.step'), at)
    call op.input('left', cur); call op.input('right', cur)
    called = op.finish(); res = called.result()
  end
  fx = entry_main.load(s_x, at)
  obs = entry_main.operation(contract.operation('pub.observe'), at)
  call obs.input('value', fx); ignored = obs.finish()
  call entry_main.returnvalue(res, at)

  fn_step = draft.function('step', integer)
  f1 = fn_step.argument(integer); f2 = fn_step.argument(integer)
  entry_step = fn_step.block('entry')
  slot_a = fn_step.slot('a', integer); slot_b = fn_step.slot('b', integer)
  in1 = entry_step.readarg(1, at); call entry_step.store(slot_a, in1, at)
  in2 = entry_step.readarg(2, at); call entry_step.store(slot_b, in2, at)
  va = entry_step.load(slot_a, at); c_ten = entry_step.constant(integer, '10', at)
  va = entry_step.binary(add_op, va, c_ten, at); call entry_step.store(slot_a, va, at)
  vb = entry_step.load(slot_b, at); c_two = entry_step.constant(integer, '2', at)
  vb = entry_step.binary(mul_op, vb, c_two, at); call entry_step.store(slot_b, vb, at)
  ra = entry_step.load(slot_a, at); rb = entry_step.load(slot_b, at)
  sum = entry_step.binary(add_op, ra, rb, at); call entry_step.returnvalue(sum, at)
  return draft.finish()

run_graph: procedure = .string
  arg contract = .llir..contract, graph_ref = reference .llir..module
  reg = .llirexecute..registry(contract)
  call reg.type('core.boolean', .llirexecute..encodedtype(.llir..boolcodec()) as .object)
  call reg.type('pub.integer', .llirexecute..encodedtype(.llir..intcodec()) as .object)
  call reg.handler('host', .pubhandler() as .object)
  s2 = .llireffects..summary(2, 1)
  call s2.operand(1, 'value'); call s2.operand(2, 'value')
  call s2.result(1, 'normal'); call s2.control('none', 'none', 'none')
  ok = s2.seal()
  call reg.operation('pub.add', 'host', s2, 8)
  call reg.operation('pub.mul', 'host', s2, 8)
  sc = .llireffects..summary(2, 1)
  call sc.operand(1, 'value'); call sc.operand(2, 'value')
  call sc.result(1, 'normal'); call sc.control('none', 'none', 'none'); call sc.write('call')
  ok = sc.seal()
  call reg.call('pub.step', 2, sc)
  so = .llireffects..summary(1, 1)
  call so.operand(1, 'value'); call so.result(1, 'normal')
  call so.control('none', 'none', 'none'); call so.write('obs')
  ok = so.seal()
  call reg.operation('pub.observe', 'host', so, 8)
  ok = reg.seal()
  plan = .llirexecute..plan(graph_ref, reg)
  if plan.valid() = 0 then return 'ERR:' || plan.message()
  sess = .llirexecute..session(plan)
  args = .object[]; pres = .int[]
  ignored = sess.start(1, args, pres); ans = sess.run()
  if ans.status() \== 'done' | ans.size() <> 1 then return 'ERR:' || ans.status()
  bits = ans.at(1).bits()
  rv = <at..i64>(0) bits
  h = sess.service('host') as .pubhandler
  return (rv as .string) || '|' || (h.last_x() as .string)

main: procedure = .int
  i = .int; site_op = .int; change = .llirservices..change
  contract = make_schema()
  if contract.error() \== '' then return 1
  graph = make_module(contract, 0)
  hand = make_module(contract, 1)
  if graph.error() \== '' | hand.error() \== '' then return 2
  store = dereference graph.storage()
  site_op = 0
  do i = 1 to store.count(3)
    if graph.operation(i).name() == 'pub.step' then site_op = i
  end
  if site_op = 0 then return 3
  formalInputs = .int[]; callerSlots = .int[]; calleeSlots = .int[]
  formalInputs[1] = 1; formalInputs[2] = 2
  callerSlots[1] = 1; callerSlots[2] = 1
  calleeSlots[1] = 2; calleeSlots[2] = 3
  edit = .llirinline..request(reference graph)
  reason = edit.select(site_op, 2, formalInputs, callerSlots, calleeSlots)
  change = edit.change()
  if reason \== '' | change.status() \== 'changed' then return 4
  expanded = change.result()
  hand_out = run_graph(contract, reference hand)
  exp_out = run_graph(contract, reference expanded)
  if hand_out \== '52|26' | exp_out \== '52|26' then return 5
  say 'PUBLIC_INLINE|' || exp_out
  return 0
'''
RXI1_MAIN_RXAS = r'''.globals=0

main() .locals=4
   numsci 18,1,1
   load r1,12
   load r2,6
   call2 r3,mathlib.triple_plus(),r1,r2
   itos r3
   say r3
   ret 0

'''
RXI1_CALLER_RXAS = RXI1_MAIN_RXAS + 'mathlib.triple_plus() .expose=mathlib.triple_plus\n'
RXI1_CALLEE_RXAS = RXI1_MAIN_RXAS + r'''mathlib.triple_plus() .locals=1 .expose=mathlib.triple_plus
   numsci 18,1,1
   imult r0,a1,3
   iadd r0,r0,a2
   ret r0
   .meta "legacy"=".inline" "I6;historical"
   .meta "short"=".inline" 0x52584931
'''
RXI1_DRIVER = r'''options levelb
import rxfnsb
import llrxi1capsule
import llrxi1splice

main: procedure = .int
  arg argv = .string[]
  if argv[0] < 3 then return 2
  input = readbinary(argv[2])
  if argv[1] == 'seal' then do
    producer = .llrxi1capsule..service()
    sealed = producer.seal_rxbin(input)
    if producer.seal_error() \== '' | <blen>(sealed) = 0 then do
      say producer.seal_error()
      return 3
    end
    call writebinary(argv[3],sealed)
    return 0
  end
  if argv[1] \== 'splice' | argv[0] <> 5 then return 2
  consumer = .llrxi1splice..service()
  registered = consumer.register_sealed_rxbin(input)
  if consumer.last_error() \== '' | registered <> (argv[5] as .int) then do
    say 'registered' registered consumer.last_error()
    return 4
  end
  sres = consumer.splice_rxbin(readbinary(argv[3]))
  if sres.error() \== '' | sres.total_accepted_sites() <> 1 then do
    say 'splice' sres.total_accepted_sites() sres.error()
    return 5
  end
  call writebinary(argv[4],sres.rxas_text() as .binary)
  return 0
'''


def guide_source():
    text = GUIDE.read_text(encoding='utf-8')
    section = text.split('## Construct one function\n', 1)
    assert len(section) == 2, 'maintained complete producer section'
    section = section[1].split('\n## ', 1)[0]
    blocks = re.findall(r'^```rexx\n(.*?)^```\s*$', section, re.M | re.S)
    assert len(blocks) == 1, 'one complete maintained producer'
    return blocks[0]


def inspect_target(text):
    lines = [line.strip() for line in text.splitlines() if line.strip()]
    assert lines[0] == 'main() .locals=4', ('four-cell public target', lines)
    instructions = [line.split(' ', 1)[0] for line in lines[1:]]
    assert instructions == ['load', 'icopy', 'itos', 'say', 'null',
                            'load', 'icopy', 'itos', 'say', 'ret'], (
        'real scalar conversion/output and one reuse reset', lines)
    first = re.fullmatch(r'load (r\d+),1', lines[1])
    second = re.fullmatch(r'load (r\d+),3', lines[6])
    assert first and second and first[1] == second[1], (
        'disjoint scalar temporaries share one cell', lines)
    assert lines[5] == 'null ' + first[1], ('reused cell is reset', lines)
    for offset in (1, 6):
        copied = re.fullmatch(r'icopy (r\d+),' + first[1], lines[offset + 1])
        assert copied, ('real scalar copy', lines)
        assert lines[offset + 2:offset + 4] == [
            'itos ' + copied[1], 'say ' + copied[1]], (
                'conversion and output use their owned result', lines)
    assert lines[-1] == 'ret 0', ('normal target completion', lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    args = parser.parse_args()
    build = args.build.resolve()
    tools = build / 'bin'
    suffix = '.exe' if os.name == 'nt' else ''
    # SAY uses native text-stream newlines; record contents remain exact.
    newline = b'\r\n' if os.name == 'nt' else b'\n'
    commands = 0
    with tempfile.TemporaryDirectory(prefix='crexx-public-packages-') as temporary:
        work = Path(temporary)
        empty = work / 'empty PATH'; empty.mkdir()
        runtime = work / 'VM only'; runtime.mkdir()
        vm = runtime / ('rxbvm' + suffix)
        shutil.copy2(tools / vm.name, vm)
        dll_names = set()
        for dll in tools.glob('*.dll'):
            shutil.copy2(dll, runtime / dll.name)
            dll_names.add(dll.name)
        env = dict(os.environ, PATH=str(empty))
        for name in ('CREXX_PROVIDER_PATH', 'CREXX_TRACE', 'CREXX_TRACE_TO'):
            env.pop(name, None)
        assert not any(shutil.which(name, path=env['PATH']) for name in ('rxc', 'rxc-c'))

        def run(command, *, cwd=work, refusal=False):
            nonlocal commands
            commands += 1
            completed = subprocess.run([str(value) for value in command],
                                       cwd=cwd, env=env, capture_output=True,
                                       timeout=180)
            if refusal:
                assert completed.returncode != 0, ('missing package admitted', command)
            else:
                assert completed.returncode == 0 and not completed.stderr, (
                    command, completed.returncode, completed.stdout, completed.stderr)
            return completed

        def imports(name, images):
            root = work / name; root.mkdir()
            for image in images:
                shutil.copy2(tools / (image + '.rxbin'), root)
            assert {path.name for path in root.iterdir()} == {
                image + '.rxbin' for image in images}, 'exact public image root'
            return root

        def compile_source(name, source, root):
            directory = work / name; directory.mkdir()
            path = directory / (name + '.crexx')
            path.write_text(source, encoding='utf-8')
            output = directory / name
            result = run([tools / ('rxc' + suffix), '-x', '--no-exe-import',
                          '-i', root, '-o', output, path])
            assert not result.stdout, ('warning-free public compilation', result.stdout)
            return output

        def assemble_link(output, images):
            run([tools / ('rxas' + suffix), output])
            linked = output.parent / (output.name + '-linked')
            run([tools / ('rxlink' + suffix), '-s', '-o', linked,
                 output.with_suffix('.rxbin'), *images])
            return linked.with_suffix('.rxbin')

        core = imports('core imports', ('library', 'rxfnsl'))
        output = compile_source('core-client', CORE, core)
        image = assemble_link(output, sorted(core.glob('*.rxbin')))
        isolated = runtime / 'core-client.rxbin'; shutil.copy2(image, isolated)
        actual = run([vm, '--no-autoload', isolated], cwd=runtime)
        assert actual.stdout == b'CORE|1|1|1' + newline, ('independent core-only graph', actual.stdout)
        isolated.unlink()

        # Each source uses a real public class. The core root cannot supply any
        # optional package, and executable-directory imports are disabled.
        for module, constructor in (
                ('llirgraph', '.llirgraph..index(reference graph)'),
                ('llrxas', '.llrxas..program(1,1)'),
                ('llrxlink', '.llrxlink..job()'),
                ('llirexecute', '.llirexecute..registry(contract)')):
            directory = work / ('missing-' + module); directory.mkdir()
            source = CORE.replace('import llir\n', 'import llir\nimport ' + module + '\n')
            source = source.replace('  return 0\n', '  probe = ' + constructor + '\n  return 0\n')
            path = directory / 'missing.crexx'; path.write_text(source, encoding='utf-8')
            result = run([tools / ('rxc' + suffix), '-x', '--no-exe-import',
                          '-i', core, '-o', directory / 'missing', path], refusal=True)
            diagnostic = result.stdout + result.stderr
            assert b'#CLASS_NOT_FOUND' in diagnostic and module.encode() in diagnostic, (
                'missing public package has a class-admission error', module, diagnostic)

        rxas = imports('RXAS imports', ('library', 'rxfnsl-rxas'))
        output = compile_source('guide-producer', guide_source(), rxas)
        image = assemble_link(output, sorted(rxas.glob('*.rxbin')))
        isolated = runtime / 'guide-producer.rxbin'; shutil.copy2(image, isolated)
        produced = run([vm, '--no-autoload', isolated], cwd=runtime).stdout
        inspect_target(produced.decode('utf-8'))
        isolated.unlink()

        # The output needs no library: its only dependencies are VM operations.
        # Assemble/link with explicit tools, then run beside only the copied VM.
        target = runtime / 'public-target'
        target.with_suffix('.rxas').write_bytes(produced)
        image = assemble_link(target, ())
        actual = run([vm, '--no-autoload', image], cwd=runtime)
        assert actual.stdout == b'1' + newline + b'3' + newline, ('hand-derived static result', actual.stdout)
        assert {path.name for path in runtime.iterdir()} == {
            vm.name, *dll_names, 'public-target.rxas', 'public-target.rxbin',
            'public-target-linked.rxbin'}, 'exact compiler/SDK-free target root'

        client = compile_source('recode-client', RECODE, rxas)
        recoder = assemble_link(client, sorted(rxas.glob('*.rxbin')))
        isolated = runtime / 'recode-client.rxbin'
        shutil.copy2(recoder, isolated)
        recoded = runtime / 'public-target-recoded.rxbin'
        run([vm, '--no-autoload', isolated], cwd=runtime)
        isolated.unlink()
        replay = run([vm, '--no-autoload', recoded], cwd=runtime)
        assert replay.stdout == actual.stdout, ('RXBIN 008 consumer round trip', replay.stdout)
        recoded.unlink()

        # Representative rxfnsl-analysis + rxfnsl-execute llirinline consumer:
        # aliased arg expose caller slots (step(x, x): a += 10; b *= 2; return a + b -> 52, x = 26).
        inline_root = imports('inline imports',
                              ('library', 'rxfnsl', 'rxfnsl-analysis', 'rxfnsl-execute'))
        output = compile_source('inline-client', INLINE_CLIENT, inline_root)
        image = assemble_link(output, sorted(inline_root.glob('*.rxbin')))
        isolated = runtime / 'inline-client.rxbin'; shutil.copy2(image, isolated)
        actual = run([vm, '--no-autoload', isolated], cwd=runtime)
        assert actual.stdout == b'PUBLIC_INLINE|52|26' + newline, (
            'aliased arg expose inline consumer', actual.stdout)
        isolated.unlink()

        # The producer exits before a fresh consumer sees either persisted image.
        output = compile_source('rxi1-driver', RXI1_DRIVER, rxas)
        driver_image = assemble_link(output, sorted(rxas.glob('*.rxbin')))
        with tempfile.TemporaryDirectory(dir=runtime) as fixture:
            root = Path(fixture)
            driver = root / 'driver.rxbin'; shutil.copy2(driver_image, driver)
            raw = {}
            sealed = {}
            for name, source in (('callee', RXI1_CALLEE_RXAS), ('caller', RXI1_CALLER_RXAS)):
                base = root / name
                base.with_suffix('.rxas').write_text(source, encoding='utf-8')
                run([tools / ('rxas' + suffix), base])
                raw[name] = base.with_suffix('.rxbin')
                sealed[name] = root / (name + '-sealed.rxbin')
                run([vm, '--no-autoload', driver, '-a', 'seal', raw[name], sealed[name]], cwd=root)

            emitted = run([tools / ('rxdas' + suffix), sealed['callee']]).stdout
            for metadata in (b'.meta "legacy"=".inline" "I6;historical"',
                             b'.meta "short"=".inline" 0x52584931'):
                assert emitted.count(metadata) == 1, ('existing inline metadata preserved', metadata)

            # Native linking must retain the capsules from both input modules.
            linked = root / 'combined.rxbin'
            run([tools / ('rxlink' + suffix), '-i', '-o', linked, sealed['caller'], sealed['callee']])
            for image, modules, capsules in ((sealed['callee'], 1, 2), (linked, 2, 3)):
                assert int.from_bytes(image.read_bytes()[28:32], 'little') == modules
                actual = run([vm, '--no-autoload', image], cwd=root)
                assert actual.stdout == b'42' + newline, ('native sealed program', image, actual.stdout)
                target = root / 'spliced'
                run([vm, '--no-autoload', driver, '-a', 'splice', image, raw['caller'],
                     target.with_suffix('.rxas'), capsules], cwd=root)
                text = target.with_suffix('.rxas').read_text(encoding='utf-8')
                # (12 * 3) + 6, then convert and print. The return value may
                # be copied into the caller's result cell before conversion.
                ops = [line.split()[0] for line in text.splitlines() if line.startswith('   ')]
                target_ops = ['numsci', 'load', 'load', 'imult', 'iadd', 'itos', 'say', 'ret']
                assert ops in (target_ops, target_ops[:5] + ['copy'] + target_ops[5:]), (
                    'handwritten call-free arithmetic target', text)
                actual = run([vm, '--no-autoload', assemble_link(target, ())], cwd=root)
                assert actual.stdout == b'42' + newline, ('native spliced caller', image, actual.stdout)
        assert {path.name for path in runtime.iterdir()} == {
            vm.name, *dll_names, 'public-target.rxas', 'public-target.rxbin',
            'public-target-linked.rxbin'}, 'exact compiler/SDK-free target root preserved'
    print(f'LEVEL_L_PUBLIC_PACKAGES|PASS|commands={commands}')


if __name__ == '__main__':
    main()
