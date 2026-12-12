#!/usr/bin/env python3
"""Black-box Level B checks. Never use a native compiler as the oracle."""
import argparse
import math
from pathlib import Path
import re
import shutil
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter_ns


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[4]
REAL = ROOT / 'lib/rxfnsb/rexx'
RETIRED = re.compile(
    r'(?im)^\s*(?:llp\d+\(\)|(?:swap|settp|call0|[.]inline\w*|[.]entry\s*=\s*program-default)\b)'
    r'|^\s*[.]meta[^\n]*=[" ]*[.]inline\b|^\s*[.]meta[^\n]*"(?:I[467]|LP1)[0-9:]')
PROCEDURE = re.compile(r'(?im)^\s*([^\s()]+)\(\)\s+[.]locals\s*=')


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def match(text, pattern):
    found = re.search(pattern, text, re.I | re.M)
    require(found, f'missing {pattern!r} in\n{text[:3600]}')
    return found


def body(text, name):
    entries = list(PROCEDURE.finditer(text))
    for index, item in enumerate(entries):
        if item[1].lower() == name:
            return text[item.end():entries[index+1].start() if index+1 < len(entries) else None]
    raise AssertionError(f'missing {name}() in\n{text[:800]}')


class Checks:
    def __init__(self, args, work):
        self.args = args
        self.work = work
        self.bin = args.build / 'bin'
        self.products = args.build / 'research/level-l/compilers'
        self.empty = work / 'empty'
        self.empty.mkdir()

    def run(self, *command, reject=False):
        result = subprocess.run(command, cwd=self.work, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                text=True, encoding='utf-8', timeout=240)
        if (result.returncode != (1 if reject else 0) or result.stderr
                or (not reject and re.search(r'(?im)^(?:LL_RESOURCE_WARNING\||warning:|error:)', result.stdout))):
            raise AssertionError(f'{command}: exit {result.returncode}\n'
                                 f'{result.stdout[:1500]}\n{result.stderr[:1500]}')
        return result.stdout

    def compile(self, source, stem, *, imports=None, optimise=True):
        out = self.work / (stem + '.rxas')
        flags = [] if optimise else ['-n']
        if imports:
            flags += ['-i', f'{self.empty};{imports}']
        self.run(self.args.compiler, *flags, '-o', out, source)
        text = out.read_text(encoding='utf-8')
        require(not RETIRED.search(text), f'{out.name}: retired form in\n{text[:1200]}')
        match(text, r'^\s*[.](?:line|srcstep)\b')
        return text

    def assemble(self, source, dest, pure=False):
        image = dest.with_suffix('.rxbin')
        if pure:
            self.run(self.args.rrxas, '--opt-level', '1', '--work', '8000000', '--opt-work', '10000000',
                     '-o', image, source)
        else:
            self.run(self.args.rxas, '-n', '-o', dest, source)
        require(image.is_file() and image.stat().st_size, f'no image for {source}')
        return image

    def execute(self, expected, *images):
        for vm in self.args.vm:
            actual = self.run(vm, '--no-autoload', *images)
            require(actual == expected, f'{vm.name} {images}: {actual!r} != {expected!r}')

    def validate(self, stem, expected, *, hand=None):
        for pure in ([False, True] if self.args.rrxas else [False]):
            prefix = 'rexx-' if pure else 'native-'
            if hand:
                target = self.assemble(HERE / (hand + '.rxas'), self.work / (prefix + 'target-' + stem), pure)
                self.execute(expected, target)
            image = self.assemble(self.work / (stem + '.rxas'), self.work / (prefix + stem), pure)
            self.execute(expected, image)

    def client(self, *args):
        return self.run(self.args.vm[0], '--no-autoload',
                        self.products / 'tests/levelb/llbclient.rxbin',
                        self.products / 'products/llbcompiler.rxbin',
                        self.bin / 'rxfnsl.rxbin', self.bin / 'library.rxbin', *args)

    def service(self):
        require(self.client() == 'B_SERVICE|PASS\n', 'service contract')

    def language(self):
        expected = {
            'flow': 'answer 42\nok!\n', 'optional': '12\n16\n12\n', 'variadic': '1\n15\n',
            'references': '10\nsame\n', 'signals': 'caught\nnormal\n',
            'binary': '255\n513\n65537\n-99\n123456789\n42\n3\n4\n5\n',
            'objects': '41\n42\n', 'state': '10\n11\n',
            'arrays': '3\n6 7\n', 'layout': '42\n', 'counts': '10\n60\n',
            'assembly-index': '1 0\na b 7 0\n',
            'bootstrap': '12\n12\n4 2 1\n42\n44\n42\né\n-97\n8 4 2 1\ncaught\n',
            'nested': '0\n0\n1\n',
            # 0x1234 + 0x12 + two surviving bytes after handler entry.
            'field-lifetime': '4680\n4680\n',
            'optional-expose': '12\n12\n42\n',
            'holes': '0 0 0 1\n0 2 1 0\n5\n1 1 1 1\n8\n',
            'exposed-tail': '12\n27\n20\n27\n',
            'value-tail': '8 4\n3 4\n',
            'bounds': '10 12 20 22\n2 first second\nupper\nlower\n10 12\n',
            'views': '42\nrejected\n',
            'operators': '15 7 44 3 3 64\n3\n0 1 0 0 1 1\n1 1 1 1 1 0\n1\na11c\n',
        }
        for case, output in expected.items():
            text = self.compile(HERE / (case + '.crexx'), case, optimise=False)
            if case == 'objects':
                for kind in ('class', 'attr', 'interface', 'implements', 'member'):
                    match(text, rf'^\s*\.meta\s+.*\.{kind}\b')
            if case == 'state':
                match(text, r'^\s*\.meta\s+.*\.initializer\b')
            self.validate(case, output)
            self.compile(HERE / (case + '.crexx'), case + '-opt')
            self.validate(case + '-opt', output)
            print(f'language {case} passed', flush=True)
        sdk = self.work / 'sdk'
        sdk.mkdir()
        runtime = sdk / 'library.rxbin'
        shutil.copyfile(self.bin / 'library.rxbin', runtime)
        self.compile(HERE / 'environment.crexx', 'env', imports=sdk, optimise=False)
        env = self.assemble(self.work / 'env.rxas', self.work / 'env')
        # The redirected string includes the newline written by ECHO.
        # SAY supplies a second newline.
        self.execute('0\nhello\n\nERROR Message\n', env, runtime)
        assembly = sdk / 'rxfnsl-rxas.rxbin'
        shutil.copyfile(self.bin / assembly.name, assembly)
        self.compile(HERE / 'sdk.crexx', 'sdk-check', imports=sdk, optimise=False)
        client = self.assemble(self.work / 'sdk-check.rxas', self.work / 'sdk-check')
        self.execute('3\nFAILURE\n', client, assembly, self.bin / 'rxfnsl-analysis.rxbin',
                     self.bin / 'rxfnsl.rxbin', runtime)
        # llstage and llcomments both publish a class named rules. The
        # transducer factory's short .rules formal belongs to llstage.
        core = sdk / 'rxfnsl.rxbin'
        shutil.copyfile(self.bin / core.name, core)
        src = HERE / 'sdk-types.crexx'
        self.compile(src, 'sdk-types', imports=sdk)
        for pure in ([False, True] if self.args.rrxas else [False]):
            client = self.assemble(self.work / 'sdk-types.rxas', self.work / 'stages', pure)
            self.execute('0 0\n', client, core, runtime)
        bad = self.work / 'wrong-type.crexx'
        bad.write_text(src.read_text(encoding='utf-8').replace('.llstage..rules()', '.llcomments..rules()'),
                       encoding='utf-8')
        error = self.run(self.args.compiler, '-i', sdk, '-o', 'wrong.rxas', bad, reject=True)
        require('cannot convert .llcomments..rules to .llstage..rules' in error, error)
        require(not (self.work / 'wrong.rxas').exists(), 'published a type error')
        provider = self.work / 'shapes'
        provider.mkdir()
        self.compile(HERE / 'geometry.crexx', 'geometry', optimise=False)
        geometry = self.assemble(self.work / 'geometry.rxas', provider / 'geometry')
        code = self.compile(HERE / 'draw.crexx', 'draw', imports=provider, optimise=False)
        match(code, r'^\s*resolvemethod\b.*"rxsig1\|norm2\|\.int\|"')
        match(code, r'^\s*dcall\b')
        draw = self.assemble(self.work / 'draw.rxas', self.work / 'draw')
        self.execute('2\n25\n41\n', draw, geometry)
        self.compile(HERE / 'peer.crexx', 'peer', imports=provider)
        peer = self.assemble(self.work / 'peer.rxas', self.work / 'peer')
        self.execute('25\n', peer, geometry)

    def diagnostics(self):
        program = 'options levelb\nmain: procedure = .int\n  '
        bad = [
            ('', 1), (program + 'parse arg text', 3), (program + 'parse var text head tail', 3),
            ((HERE / 'holes.crexx').read_text(encoding='utf-8').replace('call probe ,5,6', 'call probe 1,,6'), 4),
            ((HERE / 'holes.crexx').read_text(encoding='utf-8').replace('if arg(1,E) then say arg[1]', 'arg[0] = 8'), 10),
            ((HERE / 'exposed-tail.crexx').read_text(encoding='utf-8').replace('call edit 2,x,y', 'call edit 2,1,y'), 6),
            ('options levelc\nsay 1', 1), ('options levelg\nsay 1', 1),
            ('options levelb exits custom\nsay 1', 1), (program + 'task child', 3),
            (program + 'numeric digits 10 fuzz 10', 3),
            (program + 'numeric digits 0', 3),
            (program + 'numeric fuzz 1\nnumeric fuzz inherited', 4),
            (program + 'numeric case scientific', 3),
            (program + 'numeric digits x', 3),
            (program + 'say 1\nnumeric form inherited', 4),
            ('options levelb\nx: class\n _field = 1\n', 3),
            (program + 'n = .int\n  n = .string[]', 4),
            (program + 'n = .int[3 to 2]', 3),
            (program + 'n = .int[-1]', 3),
            (program + 'n = .int[1.5]', 3),
            (program + 'n = .int[4*]', 3),
            (program + 'say <sizeof..u64>', 3),
            (program + 'say <compare..binary>(1,0,2)', 3),
            (program + "a = .binary\n<at..string>(0,2) a = 'ok'", 4),
            ('options levelb\nk: procedure expose a\nconstant a = 1\nmain: procedure = .int\na = 2', 5),
            ('options levelb\nk: procedure expose a a\nconstant a = 1', 2),
            ('options levelb\nx: class\n _f = .int with register.0', 3),
            (program + 'assembler swap x,y', 3),
            (program + 'assembler iadd 1,2,3', 3),
            (program + 'if 0 then assembler iadd 1,2,3', 3),
            (program + 'arg x = reference .void', 3),
            (program + 'arg x = .void[]', 3),
            (program + 'arg x = .int\narg y = .int', 4),
            (program + 'when x then say 1', 3),
            (program + 'select\n say 1\n end', 4),
            (program + 'do\n on signal as\n end', 4),
            (program + 'say (1]', 3),
            (program + 'say (1 + 2', 3),
            ('options levelb\nimport obsolete\nsay 1', 2),
            ('options levelb\nimport absent\nsay 1', 2),
        ]
        (self.empty / 'obsolete.rxbin').write_bytes(b'cReXx007' + bytes(296))
        out = self.work / 'previous.rxas'
        out.write_bytes(b'preserve\n')
        for index, (source, line) in enumerate(bad):
            file = self.work / f'bad{index}.crexx'
            file.write_text(source + ('\n' if source else ''), encoding='utf-8')
            message = self.run(self.args.compiler, '-i', self.empty, '-o', out, file, reject=True)
            at = match(message, rf'{file.name}: .* at line {line}, column (\d+) \(byte (\d+)\)')
            offset = int(at[2])
            data = file.read_bytes()
            require(0 <= offset <= len(data) and data[:offset].count(b'\n') == line-1, message)
            if 'parse ' in source:
                require(offset == data.index(b'parse ') and int(at[1]) == 3, message)
            require('LL_B_FAILURE' not in message and out.read_bytes() == b'preserve\n', message)
        require(len(list(self.work.iterdir())) == len(bad)+2, 'leaked temporary output')

    def witnesses(self):
        for opt in (False, True):
            name = 'field-opt' if opt else 'field-off'
            code = self.compile(HERE / 'binary-field.crexx', name, optimise=opt)
            reader = body(code, '§fieldtest.packet.read')
            require(not re.search(r'(?m)^\s*(?:copy|bcopy)\s', reader), 'copied binary field')
            for mnemonic in ('blen', 'bgetu8'):
                match(reader, rf'^\s*attrlink (r\d+),a1,1\n{mnemonic} r\d+,\1(?:,r\d+)?\nunlink \1$')
            self.validate(name, '44\n44\n', hand='binary-field')
        for opt in (False, True):
            name = 'table-opt' if opt else 'table-off'
            text = self.compile(HERE / 'table.crexx', name, optimise=opt)
            symbol = match(text, r'^\s*\.const\s+(\w+)\s+binary\s+0x0034ABFE$').group(1)
            require(text.count('0034ABFE') == 1, 'duplicate table payload')
            match(text, rf'^\s*bcopy\s+r\d+,{symbol},r\d+')
            match(text, rf'^\s*load\s+r\d+,{symbol}')
            match(text, r'^\s*bcmpb\s+r\d+,r\d+,r\d+')
            self.validate(name, '0\n1\n171\n', hand='table-target')
        for stem, expected in (
                ('inline-off', '15\n10\n12\n12\n'), ('inline-on', '15\n10\n12\n12\n'),
                ('moves', '12\n'), ('typed', '1\ntwo\n3\n4\n'), ('arity', '0\n1\n2\n3\n4\n5\n'),
                ('checked', '42\ndivision\noverflow\n'), ('alias', '14\n14\n'),
                ('chain', '10\n'), ('recursive', '4\n'), ('method', '42\n43\n'),
                ('context', '12 0 1 2\n1\n2\n'), ('optional-expose', '12\n12\n42\n')):
            name = 'inline' if stem.startswith('inline-') else stem
            text = self.compile(HERE / (name + '.crexx'), stem, optimise=stem not in ('inline-off', 'arity', 'typed'))
            main = body(text, 'main')
            if name == 'inline':
                for public in ('bump', 'value'):
                    body(text, public)
                    match(text, rf'\.meta\s+"measure\.{public}"\s*=\s*"b"')
                if stem == 'inline-off':
                    match(main, r'\bsetflags\s+r\d+,\s*256\b')
                    for called in ('bump', 'value'):
                        match(main, rf'\bcall1\s+.*\b{called}\(\)')
                else:
                    require(not re.search(r'(?im)^\s*call\d?\s', main), main)
                    require(not re.search(r'(?im)^\s*(?:link|unlink|copy)\s', main), main)
                    match(main, r'^\s*iadd\s+(r\d+),\s*\1,\s*2\s*$')
            elif name == 'context':
                match(main, r'^\s*numeng\s+12,\s*2,\s*2\b')
                match(main, r'^\s*call\s+\w+,\s*readsettings\(\)')
                helper = body(text, 'readsettings')
                require(not re.search(r'(?im)^\s*(?:numsci|numeng|setnumdgts|setnumcas)\b', helper), helper)
                for instruction, value in (('setnumfuz', 0), ('setnumfrm', 1), ('setnumstd', 1)):
                    match(helper, rf'^\s*{instruction}\s+{value}\s*$')
            elif name == 'optional-expose':
                match(text, r'\.meta.*"expose \?x=\.int"')
            elif name == 'method':
                match(text, r'\.meta\s+"local\.point\.step"="b"')
                require(not re.search(r'(?im)^\s*call\d?\s+.*\.step\(\)', main), main)
                for op in ('attrgeti', 'attrseti'):
                    require(len(re.findall(rf'(?im)^\s*{op}\s+', main)) >= 2, main)
            elif name == 'checked':
                code = re.sub(r'(?m)^\s*\..*$', '', main)
                for op in ('idiv', 'iadd'):
                    match(code, rf'^\s*{op}\s+')
                match(code, r'^\s*load\s+\w+,\s*42\b')
                require(not re.search(r'\b(?:98765|wrong|imult)\b', code), code)
            elif name == 'alias':
                require(not re.search(r'(?im)^\s*call\d?\s', main), main)
                match(main, r'^\s*iadd\s+(r\d+),\s*\1,\s*4\s*$')
            elif name == 'chain':
                match(main, r'^\s*call1\b.*inner\(\)')
                require(not re.search(r'(?im)^\s*call1\b.*outer\(\)', main), main)
                require(not re.search(r'(?im)^\s*call1\b', body(text, 'outer')), text)
            elif name == 'recursive':
                for caller, callee in (('main', 'down'), ('down', 'up'), ('up', 'down')):
                    match(body(text, caller), rf'^\s*call1\b.*{callee}\(\)')
            elif name == 'moves':
                proc = body(text, 'choose')
                for op in ('attrgeti', 'attrseti'):
                    match(proc, rf'^\s*{op}\s+')
                match(proc, r'^\s*(?:ble|bgt)\s+.*,\s*3\s*$')
                match(proc, r'^\s*iadd\s+.*,\s*7\s*$')
            elif name == 'typed':
                for op in ('icopy', 'scopy', 'fcopy', 'dcopy'):
                    match(main, rf'^\s*{op}\s+')
                require(not re.search(r'(?im)^\s*copy\s+', main), main)
            else:
                for count, call in enumerate(('zero', 'one', 'two', 'three', 'four', 'five')):
                    suffix = count if 1 <= count <= 4 else ''
                    match(main, rf'^\s*call{suffix}\s+.*\b{call}\(\)')
                match(main, r'\bsetflags\s+r\d+,\s*768\b')
            self.validate(stem, expected, hand=stem)
            print(f'witness {stem} passed', flush=True)

    def pipeline(self):
        def module(source, stem, dest, roots=None):
            text = self.compile(source, stem, imports=roots)
            asm = self.work / (stem + '.rxas')
            self.assemble(asm, self.work / ('control-' + stem))
            return text, self.assemble(asm, dest, pure=True)

        def disassemble(image):
            return self.run(self.args.das, '-p', image)

        def link(stem, *inputs):
            dest = self.work / (stem + '.rxbin')
            self.run(self.args.link, '-o', dest, *inputs)
            return dest

        def target(stem):
            return self.assemble(HERE / (stem + '.rxas'), self.work / ('hand-' + stem))

        # The package filename deliberately differs from the exported namespace.
        roots = self.work / 'standalone'
        roots.mkdir()
        _, provider = module(HERE / 'provider.crexx', 'provider', roots / 'operations')
        match(disassemble(provider), r'\.meta\s+"arithmetic.increase"\s*=\s*"\.inline"\s+0x52584931[0-9a-f]+')
        source, consumer = module(HERE / 'consumer.crexx', 'consumer', self.work / 'consumer', roots)
        for required in (r'\.attr\s+1\b', r'\.class\b', r'\battrgeti\b', r'\battrseti\b', r'\bbgetu8\b'):
            match(source, required)
        hand = target('provider')
        for mode, flags in (('off', ['--no-inline']), ('on', [])):
            self.execute('42\n', target('consumer-' + mode), hand)
            result = link('combined-' + mode, *flags, consumer, provider)
            self.execute('42\n', result)
            caller, retained = disassemble(result).split('* MODULE - ', 2)[1:]
            match(retained, r'\.expose=arithmetic\.increase\b')
            # Local methods can also use call1. Count the change in main
            # across links with identical input images.
            main = body(caller, 'main')
            count = len(re.findall(r'(?im)^\s*call1\s', main))
            if mode == 'off':
                baseline = count
                match(main, r'^\s*call1\b.*increase')
            else:
                require(count == baseline-1, main)
                match(main, r'^\s*iadd\s+.*,\s*2\b')
                require('.inline"' not in retained, 'unexpected output capsule')
        print('RXI1 seal and caller splice passed', flush=True)

        shapes = self.work / 'shapes'
        shapes.mkdir()
        _, geometry = module(HERE / 'geometry.crexx', 'geometry', shapes / 'geometry')
        _, drawing = module(HERE / 'draw.crexx', 'draw', self.work / 'draw', shapes)
        self.execute('2\n25\n41\n', link('drawing', drawing, geometry))
        print('imported global, initializer, class and interface passed', flush=True)

        expected = '3\n猫ÅA\n0\nddo reven\n'
        self.execute(expected, target('library'), target('library-target'))
        package = self.work / 'package'
        package.mkdir()
        parts = [module(REAL / (name + '.crexx'), name, self.work / name)[1]
                 for name in ('length', 'reverse')]
        archive = link('package/library', '-i', '-r', 'length', '-r', 'reverse', *parts)
        require(disassemble(archive).count('* MODULE - ') == 2, 'package must have two modules')
        _, client = module(HERE / 'library.crexx', 'library-client', self.work / 'use', package)
        self.execute(expected, link('real', client, archive))
        print('production length and reverse passed', flush=True)

        numbers = self.work / 'numbers'
        numbers.mkdir()
        _, numeric = module(REAL / 'numeric.crexx', 'numeric', numbers / 'numeric')
        _, largest = module(REAL / 'max.crexx', 'largest', numbers / 'largest')
        _, smallest = module(REAL / 'min.crexx', 'smallest', numbers / 'smallest')
        _, settings = module(HERE / 'numeric-client.crexx', 'numeric-client', self.work / 'settings', numbers)
        for mode, flags in (('off', ['--no-inline']), ('on', [])):
            result = link('numeric-check-' + mode, *flags, settings, numeric, largest, smallest)
            self.execute('12 2 engineering upper classic\n8 -4\n', result)
            main = body(disassemble(result).split('* MODULE - ', 2)[1], 'main')
            for fn in ('max', 'min'):
                match(main, rf'^\s*call\s+.*\.{fn}\(\),r\d+')
            require(('rxfnsb.digits()' in main) == (mode == 'off'), main)
        print('production numeric, max and min passed', flush=True)

        # The SDK component exercises policy nesting, initialization,
        # default arguments and a live library import. Keep this runtime
        # separate from the two-member library built above.
        sdk = self.work / 'sdk'
        sdk.mkdir()
        runtime = sdk / 'library.rxbin'
        shutil.copyfile(self.bin / 'library.rxbin', runtime)
        policy = self.work / 'policy'
        policy.mkdir()
        text, limits = module(ROOT / 'lib/rxfnsl/rexx/lllimits.crexx', 'lllimits', policy / 'lllimits', sdk)
        for kind in ('b', '.initializer'):
            require(f'.meta "lllimits.policystate"="{kind}" ".void"' in text, 'initializer contract')
        _, probe = module(HERE / 'limits.crexx', 'limits', self.work / 'limits', policy)
        self.execute('0\n1\n3\n0\n1\n0\n', link('policy-check', probe, limits, runtime))
        print('production lllimits passed', flush=True)

    def scaling(self):
        # Keep spelling width constant. Test graph width and module width
        # independently. Time the packed command including process startup.
        release = self.args.config.lower() == 'release'
        for shape in ('procedures', 'statements'):
            previous = None
            for size in (16, 32, 64, 128):
                src = self.work / 'ladder.crexx'
                lines = ['options levelb', 'main: procedure = .int', '  return 0']
                if shape == 'procedures':
                    for n in range(size):
                        lines.extend([f'f{n:04}: procedure = .int', '  arg x = .int', '  return x + 7'])
                else:
                    lines.extend(['add: procedure = .int', '  arg x = .int'])
                    lines.extend(['  x = x + 7'] * size)
                    lines.append('  return x')
                src.write_text('\n'.join(lines) + '\n', encoding='utf-8')
                metrics = self.client('-a', src)
                work, length = map(int, match(metrics, r'^B_WORK\|(\d+)\|(\d+)$').groups())
                samples = []
                for _ in range(4 if release else 1):
                    start = perf_counter_ns()
                    self.run(self.args.compiler, '-o', 'ladder.rxas', src)
                    samples.append(perf_counter_ns() - start)
                data = (self.work / 'ladder.rxas').read_bytes()
                result = data.decode('utf-8')
                require(work > 0 and len(data) == length, metrics)
                count = len(PROCEDURE.findall(result))
                require(count == (size+1 if shape == 'procedures' else 2), (size, count))
                elapsed = median(samples[1:]) if release else samples[0]
                row = f'{shape} N={size} visits={work} bytes={length} ms={elapsed / 1e6:.3f}'
                if previous:
                    alpha = math.log2(work / previous[0])
                    wall = math.log2(elapsed / previous[1])
                    row += f' work-alpha={alpha:.4f} wall-alpha={wall:.4f}'
                    require(0 < alpha <= 1.15 and (not release or wall <= 1.15), row)
                print(row, flush=True)
                previous = work, elapsed


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('case', choices=('service', 'language', 'diagnostics', 'witnesses', 'pipeline', 'scaling'))
    for option in ('build', 'compiler', 'rxas', 'rrxas', 'link', 'das'):
        parser.add_argument('--' + option, type=Path, required=option in ('build', 'compiler', 'rxas'))
    parser.add_argument('--vm', required=True, action='append', type=Path)
    parser.add_argument('--config', default='')
    args = parser.parse_args()
    with TemporaryDirectory(prefix='llcompiler-b-') as work:
        getattr(Checks(args, Path(work)), args.case)()
    print(f'LLB|{args.case}|PASS')


if __name__ == '__main__':
    main()
