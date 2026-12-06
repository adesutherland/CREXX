#!/usr/bin/env python3
"""Prepare disposable matching control/observed C-selector source overlays.

This is a source-preparation utility, not a performance runner. It neither
compiles nor executes cREXX. The observed Level B sources use private module
globals, so existing class layouts and product statements remain intact. Their
output must be checked byte-for-byte against the matching control by the
coordinator before interpreting timings. Delete the entire chosen output
directory after diagnosis; only this reusable generator is maintained.

MTIME is local-midnight microseconds, not a monotonic clock. XTIME T is process
CPU ticks; XTIME C supplies its frequency. Coarse phase intervals partition the
observed selector run. Slice/metadata intervals are nested inclusive measures,
not additional disjoint time. Calls count entries; completed counts normal
observed exits. Original early error returns remain unchanged and can leave
incomplete/open intervals. No per-record event, proof request or allowance is
added. Whole-process ordinary serial controls own observer-overhead assessment.
"""

import argparse
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[4]
SOURCES = {
    'llcrxas.crexx': Path('research/level-l/compilers/levelc/llcrxas.crexx'),
    'llbinmeta.crexx': Path('langtools/common/llbinmeta.crexx'),
}


def once(text, old, new, label):
    if text.count(old) != 1:
        raise ValueError(f'{label}: expected one matching source anchor, found {text.count(old)}')
    return text.replace(old, new, 1)


def method(text, name, transform):
    pattern = re.compile(r'^  ' + re.escape(name) + r': method[^\n]*\n', re.M)
    found = list(pattern.finditer(text))
    if len(found) != 1:
        raise ValueError(f'{name}: expected one method, found {len(found)}')
    first = found[0].start()
    following = re.search(r'^  [A-Za-z_*][A-Za-z_0-9]*: (?:method|factory)',
                          text[found[0].end():], re.M)
    last = found[0].end() + following.start() if following else len(text)
    body = text[first:last]
    changed = transform(body)
    if changed == body:
        raise ValueError(f'{name}: instrumentation made no change')
    return text[:first] + changed + text[last:]


def selector(text):
    def run(body):
        body = once(body, "    _ready = 1; _phase = 'admission'\n",
                    "    call rxirdiag_reset()\n"
                    "    call llbinmeta..rxirdiagnosticreset()\n"
                    "    _ready = 1; _phase = 'admission'\n", 'selector observer reset')
        # Only run's coarse assignments are observed. sourceindex's per-operation
        # temporary _phase changes and other inner methods remain untouched.
        phase = re.compile(r"(_phase = '[^'\n]*'(?: \|\| [A-Za-z_][A-Za-z_0-9]*)?)(?=;|\n)")
        body, count = phase.subn(r'\1; call rxirdiag_phase(_phase)', body)
        if count < 15:
            raise ValueError(f'selector phases: unexpectedly few assignments ({count})')
        return once(body, '    end\n    return\n',
                    '    end\n'
                    '    call rxirdiag_finish()\n'
                    '    call llbinmeta..rxirdiagnosticreport()\n'
                    '    return\n', 'selector observer report')

    text = method(text, 'run', run)

    def flush(body):
        body = once(body, '    selected = _target.finish()\n',
                    "    call rxirdiag_begin('slice:target-finish')\n"
                    '    selected = _target.finish()\n'
                    "    call rxirdiag_end('slice:target-finish')\n", 'target finish')
        body = once(body, '    section = _writer.section()\n',
                    "    call rxirdiag_begin('slice:target-render-append')\n"
                    '    section = _writer.section()\n', 'target render start')
        return once(body, '    _recordbytes = 0\n',
                    "    call rxirdiag_end('slice:target-render-append',selected.records())\n"
                    '    _recordbytes = 0\n', 'target render end')

    text = method(text, 'flush', flush)

    def procedurebody(body):
        body = once(body, "    _phase = 'frame planning'; _workbase = next; next = next + 11\n",
                    "    call rxirdiag_begin('slice:frame-sizing')\n"
                    "    _phase = 'frame planning'; _workbase = next; next = next + 11\n", 'sizing start')
        body = once(body, '    _sizing = 0; _cleanupnumber = 0\n',
                    "    call rxirdiag_end('slice:frame-sizing')\n"
                    '    _sizing = 0; _cleanupnumber = 0\n', 'sizing end')
        body = once(body, '    previouscold = 0\n',
                    "    call rxirdiag_begin('slice:body-emission')\n"
                    '    previouscold = 0\n', 'emission start')
        return once(body, '    call flush()\n',
                    "    call rxirdiag_end('slice:body-emission')\n"
                    '    call flush()\n', 'emission end')

    text = method(text, 'procedurebody', procedurebody)
    return text + observer('RXIR_SELECTOR', phases=True)


def metadata(text):
    text = once(text, 'namespace llbinmeta expose catalog callable validname\n',
                'namespace llbinmeta expose catalog callable validname rxirdiagnosticreset rxirdiagnosticreport\n',
                'metadata diagnostic-only exports')

    def readref(body):
        body = once(body, '    arg image_ref = reference .binary\n',
                    '    arg image_ref = reference .binary\n'
                    "    call rxirdiag_begin('inclusive:readref')\n", 'metadata read start')
        return once(body, '    return\n',
                    "    call rxirdiag_end('inclusive:readref',size,<blen>(_constants) + <blen>(_metadata))\n"
                    '    return\n', 'metadata read end')

    text = method(text, 'readref', readref)

    def expandref(body):
        body = once(body, '    arg input_ref = reference .binary, size = .int\n',
                    '    arg input_ref = reference .binary, size = .int\n'
                    "    call rxirdiag_begin('inclusive:expandref')\n", 'metadata expand start')
        return once(body, '    return result\n',
                    "    call rxirdiag_end('inclusive:expandref',extent,size)\n"
                    '    return result\n', 'metadata expand end')

    text = method(text, 'expandref', expandref)

    def rawlookup(body):
        body = once(body, '    arg name = .string\n',
                    '    arg name = .string\n'
                    "    call rxirdiag_begin('inclusive:rawlookup')\n", 'metadata lookup start')
        return once(body, '    return result\n',
                    "    call rxirdiag_end('inclusive:rawlookup',_keys[0] - _constantcount,_constantcount)\n"
                    '    return result\n', 'metadata lookup end')

    text = method(text, 'rawlookup', rawlookup)

    def field(body):
        body = once(body, "    arg kind = .int, owner = .string, member = '', ordinal = 1\n",
                    "    arg kind = .int, owner = .string, member = '', ordinal = 1\n"
                    "    call rxirdiag_begin('inclusive:field')\n", 'metadata field start')
        # Final text projection remains in the original return expression; this
        # interval stops just before it. No temporary result/value copy is added.
        for old in ('        return result\n',
                    '      return text(_pool[i],<at..u32>(at + 12 + ordinal * 4) _metadata)\n',
                    "    return ''\n"):
            indent = old[:len(old) - len(old.lstrip())]
            body = once(body, old, indent + "call rxirdiag_end('inclusive:field')\n" + old,
                        'metadata field exit')
        return body

    text = method(text, 'field', field)
    return text + observer('RXIR_METADATA', phases=False) + '''
rxirdiagnosticreset: procedure = .void
  call rxirdiag_reset()
  return

rxirdiagnosticreport: procedure = .void
  call rxirdiag_report()
  return
'''


def observer(prefix, phases):
    """All generated state belongs to the module, never an existing class."""
    shared = ('rxirdiag_tags rxirdiag_counts rxirdiag_wall rxirdiag_cpu '
              'rxirdiag_inputs rxirdiag_outputs rxirdiag_startwall '
              'rxirdiag_startcpu rxirdiag_open rxirdiag_calls')
    phase_state = 'rxirdiag_active rxirdiag_phasetag rxirdiag_phasewall rxirdiag_phasecpu'
    result = f'''
/* Diagnostic-only module globals; existing class fields/layout are untouched.
 * Nested intervals are inclusive. inputs/outputs units by tag:
 * target-render-append: selected records / unused;
 * readref: image bytes / retained constants+metadata bytes;
 * expandref: encoded bytes / decoded bytes;
 * rawlookup: full-scan metadata rows / constant rows (summed per completion).
 * field stops before its final text return projection. Early returns preserve
 * product behavior and can leave an incomplete metric; no inner-row observer.
 */
rxirdiag_boot: initialiser expose {shared} {phase_state}
  rxirdiag_tags = .string[]; rxirdiag_counts = .int[]
  rxirdiag_wall = .int[]; rxirdiag_cpu = .int[]
  rxirdiag_inputs = .int[]; rxirdiag_outputs = .int[]
  rxirdiag_startwall = .int[]; rxirdiag_startcpu = .int[]
  rxirdiag_open = .int[]; rxirdiag_calls = .int[]
  rxirdiag_active = 0; rxirdiag_phasetag = ''
  rxirdiag_phasewall = 0; rxirdiag_phasecpu = 0
  return

rxirdiag_reset: procedure = .void expose {shared} {phase_state}
  rxirdiag_tags = .string[]; rxirdiag_counts = .int[]
  rxirdiag_wall = .int[]; rxirdiag_cpu = .int[]
  rxirdiag_inputs = .int[]; rxirdiag_outputs = .int[]
  rxirdiag_startwall = .int[]; rxirdiag_startcpu = .int[]
  rxirdiag_open = .int[]; rxirdiag_calls = .int[]
  rxirdiag_active = 0; rxirdiag_phasetag = ''
  rxirdiag_phasewall = 0; rxirdiag_phasecpu = 0
  return

rxirdiag_find: procedure = .int expose {shared}
  arg tag = .string
  i = .int
  do i = 1 to rxirdiag_tags[0]
    if rxirdiag_tags[i] == tag then return i
  end
  i = rxirdiag_tags[0] + 1; rxirdiag_tags[i] = tag
  rxirdiag_counts[i] = 0; rxirdiag_wall[i] = 0; rxirdiag_cpu[i] = 0
  rxirdiag_inputs[i] = 0; rxirdiag_outputs[i] = 0
  rxirdiag_startwall[i] = 0; rxirdiag_startcpu[i] = 0
  rxirdiag_open[i] = 0; rxirdiag_calls[i] = 0
  return i

rxirdiag_add: procedure = .void expose {shared}
  arg tag = .string, wall = .int, cpu = .int, inputs = 0, outputs = 0
  i = rxirdiag_find(tag)
  if left(tag,6) == 'phase:' then rxirdiag_calls[i] = rxirdiag_calls[i] + 1
  rxirdiag_counts[i] = rxirdiag_counts[i] + 1
  rxirdiag_wall[i] = rxirdiag_wall[i] + wall
  rxirdiag_cpu[i] = rxirdiag_cpu[i] + cpu
  rxirdiag_inputs[i] = rxirdiag_inputs[i] + inputs
  rxirdiag_outputs[i] = rxirdiag_outputs[i] + outputs
  return

rxirdiag_begin: procedure = .void expose {shared}
  arg tag = .string
  i = rxirdiag_find(tag); wall = .int; cpu = .int
  assembler mtime wall
  assembler xtime cpu,"T"
  rxirdiag_calls[i] = rxirdiag_calls[i] + 1
  rxirdiag_startwall[i] = wall; rxirdiag_startcpu[i] = cpu
  rxirdiag_open[i] = 1
  return

rxirdiag_end: procedure = .void expose {shared}
  arg tag = .string, inputs = 0, outputs = 0
  wall = .int; cpu = .int
  assembler mtime wall
  assembler xtime cpu,"T"
  i = rxirdiag_find(tag)
  if rxirdiag_open[i] = 0 then return
  elapsed = wall - rxirdiag_startwall[i]
  if elapsed < 0 then elapsed = elapsed + 86400000000
  call rxirdiag_add(tag,elapsed,cpu - rxirdiag_startcpu[i],inputs,outputs)
  rxirdiag_open[i] = 0
  return

rxirdiag_report: procedure = .void expose {shared}
  frequency = .int
  assembler xtime frequency,"C"
  say '{prefix}_CLOCK|wall=local-midnight-microseconds|cpu=process-ticks|ticks_per_second=' || frequency
  do i = 1 to rxirdiag_tags[0]
    say '{prefix}|tag=' || rxirdiag_tags[i] || '|calls=' || rxirdiag_calls[i] || '|completed=' || rxirdiag_counts[i] || '|open=' || rxirdiag_open[i] || '|wall_us=' || rxirdiag_wall[i] || '|cpu_ticks=' || rxirdiag_cpu[i] || '|input_units=' || rxirdiag_inputs[i] || '|output_units=' || rxirdiag_outputs[i]
  end
  return
'''
    if phases:
        result += f'''
rxirdiag_phase: procedure = .void expose {phase_state}
  arg tag = .string
  wall = .int; cpu = .int
  assembler mtime wall
  assembler xtime cpu,"T"
  if rxirdiag_active then do
    elapsed = wall - rxirdiag_phasewall
    if elapsed < 0 then elapsed = elapsed + 86400000000
    call rxirdiag_add('phase:' || rxirdiag_phasetag,elapsed,cpu - rxirdiag_phasecpu)
  end
  rxirdiag_active = 1; rxirdiag_phasetag = tag
  rxirdiag_phasewall = wall; rxirdiag_phasecpu = cpu
  return

rxirdiag_finish: procedure = .void expose {phase_state}
  call rxirdiag_phase('complete')
  rxirdiag_active = 0
  call rxirdiag_report()
  return
'''
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repository', type=Path, default=ROOT)
    parser.add_argument('--output', type=Path, required=True,
                        help='Disposable directory receiving control/ and observed/ source copies')
    args = parser.parse_args()
    repository = args.repository.resolve()
    destination = args.output.resolve()
    original = {name: (repository / path).read_text(encoding='utf-8')
                for name, path in SOURCES.items()}
    observed = {'llcrxas.crexx': selector(original['llcrxas.crexx']),
                'llbinmeta.crexx': metadata(original['llbinmeta.crexx'])}
    products = {destination / arm / name: text
                for arm, sources in (('control', original), ('observed', observed))
                for name, text in sources.items()}
    for path in products:
        if path.exists():
            parser.error(f'refusing to overwrite existing diagnostic file: {path}')
        if path == repository / SOURCES[path.name]:
            parser.error(f'refusing product-source destination: {path}')
    # Prepare/validate every transformation before publishing any source copy.
    for path, text in products.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')
    print(f'RXIR_SELECTOR_DIAGNOSTIC|control={destination / "control"}|observed={destination / "observed"}')
    print('Compile matching llbinmeta first, then llcrxas, against isolated frozen seed imports.')
    print('Compare complete emitted RXAS bytes and serial ordinary controls before using observer times.')


if __name__ == '__main__':
    main()
