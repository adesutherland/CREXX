#!/usr/bin/env python3
"""Exercise the real Level L build declarations with instrumented tool stand-ins.

This checks scheduling/freshness only. Real-tool byte identity and execution are
qualified separately. No native compilation or compiler semantics live here.
"""
import argparse
from collections import Counter
import json
import os
import re
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import time
import tempfile


def tool(name, argv):
    if name == 'rxtvm':
        output = Path(argv[0]).parent/'llsyntax.generated'
    elif '-o' in argv:
        output = Path(argv[argv.index('-o') + 1])
        output = output.with_suffix('.rxas' if name == 'rxc' else '.rxbin')
    elif name == 'rxlink':
        control = Path(argv[argv.index('-c') + 1]).read_text()
        output = Path(next(x[7:] for x in control.splitlines() if x.startswith('OUTPUT '))).with_suffix('.rxbin')
    else:
        output = Path(argv[-1]).with_suffix('.rxbin')
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    lock = Path(str(output)+'.busy')
    try:
        lock.mkdir()
    except FileExistsError:
        sys.exit(f'DUPLICATE PRODUCER: {name} {output}')
    try:
        with open(os.environ['LL_BUILD_EVENTS'], 'a') as stream:
            stream.write(json.dumps([name, str(output)])+'\n')
        # Widen the overlap window; completion is still bounded and deterministic.
        time.sleep(0.2)
        if name == 'rxtvm':
            print('generated syntax')
        else:
            output.write_text(f'{name}: {output.name}\n')
    finally:
        lock.rmdir()


def check():
    parser = argparse.ArgumentParser()
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--cmake', required=True)
    parser.add_argument('--make', required=True)
    args = parser.parse_args()
    source = args.source.resolve()
    owned = tempfile.TemporaryDirectory(prefix="crexx-build-order-")
    work = Path(owned.name).resolve()
    work.mkdir(parents=True, exist_ok=True)
    # Only this test's private generated fixture is replaced on subsequent runs.
    fixture, build = work/'source', work/'build'
    for path in [fixture, build]:
        if path.exists():
            shutil.rmtree(path)
    tools = fixture/'langtools'
    for directory in ['cmake', 'grammar', 'rexx', 'bootstrap']:
        (tools/directory).mkdir(parents=True, exist_ok=True)
    # Exercise the real checked pre-L0 stamp closure with unchanged maintained
    # data; only the instrumented tool/frontend stand-ins below are substituted.
    manifest = (source/'langtools/cmake/generator-inputs.cmake').read_text()
    for relative in re.findall(r'^  ([^\s]+)$', manifest, re.M):
        target = fixture/relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source/relative, target)
    shutil.copyfile(source/'langtools/CMakeLists.txt', tools/'CMakeLists.txt')
    shutil.copyfile(source/'langtools/cmake/generate.cmake', tools/'cmake/generate.cmake')
    shutil.copyfile(source/'langtools/cmake/ensure-generated.cmake', tools/'cmake/ensure-generated.cmake')
    (tools/'rxlang.crexx').write_text('fixture driver\n')
    (tools/'rexx/llfront.crexx').write_text('/* BEGIN FRONTEND READER */\n/* END FRONTEND READER */\n')
    (tools/'rexx/llgenerate.crexx').write_text('fixture service @LLGENERATE_SOURCE_STAMP@\n')
    (tools/'bootstrap/seed-reader.inc').write_text('fixture seed\n')
    shutil.copyfile(source/'langtools/bootstrap/prepare-front.cmake', tools/'bootstrap/prepare-front.cmake')
    (tools/'grammar/levell.levell').write_text('fixture grammar\n')
    unicode = fixture/'tools/unicode'
    unicode.mkdir(parents=True)
    shutil.copyfile(source/'tools/unicode/LevelL.cmake', unicode/'LevelL.cmake')
    (unicode/'gennorm2.levell').write_text('fixture grammar\n')
    declarations = []
    for name in ['rxc', 'rxas', 'rxlink', 'rxtvm']:
        wrapper = fixture/name
        wrapper.write_text('#!/bin/sh\nexec '+shlex.quote(sys.executable)+' '+shlex.quote(str(Path(__file__).resolve()))+' --tool '+name+' "$@"\n')
        wrapper.chmod(0o755)
        declarations += [f'add_executable({name} IMPORTED GLOBAL)',
                         f'set_target_properties({name} PROPERTIES IMPORTED_LOCATION "{wrapper}")']
    # A standalone bytecode build has neither rxcpack nor a C compiler.
    (fixture/'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(level_l_build_order NONE)
set(CREXX_LEVEL_L_STANDALONE ON)
include("'''+source.as_posix()+'''/cmake/CrexxImportRoots.cmake")
include("'''+source.as_posix()+'''/cmake/CrexxQaFixtures.cmake")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
if(NOT EXISTS "${CMAKE_BINARY_DIR}/bin/library.rxbin")
  file(WRITE "${CMAKE_BINARY_DIR}/bin/library.rxbin" "base library")
endif()
if(NOT EXISTS "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
  file(WRITE "${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin" "base Level L")
endif()
add_custom_target(library)
add_custom_target(rxfnsl)
'''+ '\n'.join(declarations)+'''
if(TEST_LINKER_PAYLOAD)
  set_property(TARGET rxlink PROPERTY CREXX_PACK_INPUT "${TEST_LINKER_PAYLOAD}")
endif()
add_subdirectory(langtools)
include(tools/unicode/LevelL.cmake)
add_custom_target(consume ALL)
add_dependencies(consume rxlanglib levell_unicode_lexer)
''')
    events = work/'events.jsonl'
    environment = dict(os.environ, LL_BUILD_EVENTS=str(events))
    records = []

    def run(label, command, success=True):
        started = time.monotonic()
        with (work/(label+'.log')).open('w') as log:
            result = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, env=environment, timeout=120)
        records.append(dict(label=label, status=result.returncode, seconds=round(time.monotonic()-started, 3)))
        if (result.returncode == 0) != success:
            raise AssertionError(f'{label} failed: {work/(label+".log")}\n'+(work/(label+'.log')).read_text()[-4000:])

    def build_once(label, expected_stages):
        events.write_text('')
        run(label, [args.cmake, '--build', str(build), '--target', 'consume', '--parallel', '8'])
        calls = Counter(tuple(json.loads(line)) for line in events.read_text().splitlines())
        assert all(n == 1 for n in calls.values()), (label, calls)
        drivers = {Path(path).parent.name for (name, path) in calls if name == 'rxc' and Path(path).name == 'rxlang.rxas'}
        if expected_stages is not None:
            assert drivers == set(expected_stages), (label, drivers)
        if expected_stages == []:
            assert not calls, (label, calls)
        records[-1]['tool_calls'] = sum(calls.values())
        records[-1]['driver_stages'] = sorted(drivers)
        return calls

    run('configure', [args.cmake, '-S', str(fixture), '-B', str(build), '-G', 'Unix Makefiles', '-DCMAKE_MAKE_PROGRAM='+args.make])
    build_once('clean', ['L0', 'L1', 'L2'])
    identity = build/'langtools/bootstrap/source/generator.identity'
    stamp = identity.read_bytes(); mtime = identity.stat().st_mtime_ns
    build_once('noop', [])
    assert identity.read_bytes() == stamp and identity.stat().st_mtime_ns == mtime

    # The driver is a separate object. Deleting only its linked image
    # requires exactly one L2 link, with no reason to recompile the driver.
    l2 = build/'langtools/bootstrap/L2'
    image = l2/'rxlang-linked.rxbin'
    image.unlink()
    calls = build_once('missing-l2', None)
    assert image.is_file() and calls['rxlink', str(image)] == 1, calls
    assert not any(name == 'rxc' for name, path in calls), calls
    # Recovered syntax emits the same stand-in interface. Reassemble and
    # relink the object while keeping the unchanged driver usable.
    (l2/'llsyntax.rxas').unlink()
    calls = build_once('missing-syntax', None)
    assert (l2/'llsyntax.rxas').is_file() and calls['rxas', str(l2/'llsyntax.rxbin')] == 1, calls
    assert calls['rxlink', str(image)] == 1, calls
    assert not any(name == 'rxc' for name, path in calls), calls
    (build/'gennorm2_language.rxas').unlink()
    calls = build_once('missing-unicode', None)
    assert {name for name, path in calls} == {'rxtvm', 'rxas'}, calls
    build_once('recovered-noop', [])
    time.sleep(1.05)  # Accommodate Make/filesystems with one-second mtime resolution.
    with (tools/'rxlang.crexx').open('a') as stream:
        stream.write('changed fixture driver\n')
    build_once('changed-input', ['L0', 'L1', 'L2'])
    assert identity.read_bytes() != stamp
    stamp = identity.read_bytes()
    time.sleep(1.05)  # Preserve the existing Make timestamp-resolution contract.
    with (fixture/'lib/rxfnsl/rexx/llregular.crexx').open('a') as stream:
        stream.write('\n/* maintained module identity control */\n')
    # Stand-in compilers emit constant metadata, so unchanged staged metadata
    # need not rebuild drivers. The new stamp must recompile every service.
    calls = build_once('changed-module', None)
    services = {Path(path).parent.name for (name, path) in calls
                if name == 'rxc' and Path(path).name == 'llgenerate.rxas'}
    assert services == {'L0', 'L1', 'L2'}, calls
    assert identity.read_bytes() != stamp
    stamp = identity.read_bytes()
    time.sleep(1.05)
    with (build/'bin/rxfnsl.rxbin').open('a') as stream:
        stream.write('changed pre-L0 artifact identity\n')
    calls = build_once('changed-foundation', None)
    services = {Path(path).parent.name for (name, path) in calls
                if name == 'rxc' and Path(path).name == 'llgenerate.rxas'}
    assert services == {'L0', 'L1', 'L2'}, calls
    assert identity.read_bytes() != stamp
    missing = fixture/'lib/rxfnsl/rexx/omitted_stamp_module.crexx'
    missing.write_text('new module must be included explicitly\n')
    run('omitted-module', [args.cmake, '-S', str(fixture), '-B', str(build)], success=False)
    assert 'stamp closure omits maintained module' in (work/'omitted-module.log').read_text()
    missing.unlink()
    build_once('final-noop', [])

    # Simulate two native launchers for one linked program. Change the files
    # independently, forcing only preparation so Make's timestamp granularity
    # cannot hide an invalidation bug.
    prepared = identity.parent/'llgenerate.crexx'
    def prepare(label):
        prepared.unlink(missing_ok=True)
        run(label, [args.cmake, '--build', str(build), '--target', 'levell_generator_source'])
        return prepared.read_bytes(), identity.read_bytes()

    launcher = fixture/'rxlink'
    old = prepared.read_bytes(), identity.read_bytes()
    with launcher.open('a') as stream:
        stream.write('# different standalone producer\n')
    fallback = prepare('standalone-linker')
    assert fallback[0] != old[0] and fallback[1] != old[1]
    payload = fixture/'linker.rxbin'
    payload.write_bytes(b'first packed linker')
    run('packed-configure', [args.cmake, '-S', str(fixture), '-B', str(build),
                             '-DTEST_LINKER_PAYLOAD='+str(payload)])
    base = prepare('packed-linker')
    with launcher.open('a') as stream:
        stream.write('# same payload, other host CPU\n')
    other_host = prepare('other-host')
    assert other_host[0] == base[0] and other_host[1] != base[1]
    payload.write_bytes(b'changed packed linker')
    other_program = prepare('other-program')
    assert other_program[0] != other_host[0] and other_program[1] != other_host[1]

    owned.cleanup()
    print('LEVEL_L_BUILD_ORDER|PASS|clean,missing-l2,changed-input,module,foundation,closure,noops,linker')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--tool']:
        tool(sys.argv[2], sys.argv[3:])
    else:
        check()
