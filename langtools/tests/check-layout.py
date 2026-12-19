#!/usr/bin/env python3
"""Fast repository ownership and disposable-output regression; no builds."""
import argparse
import os
from pathlib import Path
import re
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--research-compilers', action='store_true')
args = parser.parse_args()
root=Path(__file__).resolve().parents[2]
assert (root/'langtools/rxlang.crexx').is_file()
assert not (root/'langtools/level-l').exists()
assert not (root/'langtools/cli').exists()
assert (root/'langtools/doc/user-guide.md').is_file()
assert (root/'langtools/examples/settings.levell').is_file()
assert (root/'langtools/tests/library/ts_llir.crexx').is_file()
assert 'tinyexpr' not in (root/'lib/rxfnsl/rexx/CMakeLists.txt').read_text()
for old in ['tools','bootstrap','compilers','grammar','doc','examples','tests_functional']:
    p=root/'lib/rxfnsl'/old
    assert not p.exists() or not any(p.iterdir()), str(p)
for owner in ['lib/rxfnsl/rexx','langtools/common','langtools/rexx']:
    for p in (root/owner).glob('*.crexx'):
        imports=re.findall(r'^import\s+(\w+)',p.read_text(),re.M)
        assert not any(re.match(r'll(?:ccompiler|gcompiler|cfrontend|tfrontend|cparse|tparse|test)',x) for x in imports),str(p)
for owner, forbidden in [
        ('langtools/compilers/common', r'll(?:b(?!inmeta$).*|c(?!ore$|omments$).*|g.*|tparse|tfrontend|tir|trxas|test.*)|rxcontract|rxcexits'),
        ('langtools/compilers/levelc', r'll(?:bcompiler|bfront|bgrammar|tparse|tfrontend|tir|trxas|gcompiler|ggrammar|test)|rxcontract|rxcexits')]:
    for p in (root / owner).rglob('*.crexx'):
        imports = re.findall(r'^\s*import\s+(\w+)', p.read_text().lower(), re.M)
        assert not any(re.fullmatch(forbidden, x) for x in imports), (str(p), imports)
        assert 'options levelb' in p.read_text(), str(p)
        if owner == 'langtools/compilers/common':
            assert not re.search(r'(?i)\bwordpos\s*\(', p.read_text()), str(p)
compiler=root/'research/level-l/compilers'
if args.research_compilers:
    # llcore and llcomments are shared Level L SDK namespaces. Neither
    # depends on a language compiler, even though their names start with llc.
    for owner,forbidden in [
            ('levelb', r'll(?:c(?!ore$|omments$).*|g.*|tparse|tfrontend|tir|trxas|test.*)|rxcontract|rxcexits'),
            ('levelc',r'll(?:bcompiler|bfront|bgrammar|tparse|tfrontend|tir|trxas|gcompiler|ggrammar|test)'),
            ('typed',r'll(?:bcompiler|bfront|bgrammar|cparse|cfrontend|cir|crxas|ccompiler|cgrammar|ctarget|test)'),
            ('levelg',r'll(?:bcompiler|bfront|bgrammar|cparse|cfrontend|cir|crxas|ccompiler|cgrammar|test)')]:
        for p in (compiler/owner).glob('*.crexx'):
            imports=re.findall(r'^\s*import\s+(\w+)',p.read_text().lower(),re.M)
            assert not any(re.fullmatch(forbidden,x) for x in imports),(str(p),imports)
            assert 'options levelb' in p.read_text(),str(p)
            if owner == 'levelb':
                assert not re.search(r'(?i)\bwordpos\s*\(', p.read_text()), str(p)
owners = ['langtools', 'lib/rxfnsl']
if args.research_compilers:
    owners.append('research/level-l')
for owner in owners:
    for directory,subdirectories,files in os.walk(root/owner):
        for name in files:
            p=Path(directory)/name
            if not p.is_file() or '__pycache__' in p.parts:continue
            assert not p.is_symlink(),str(p)
            assert 'evidence' not in p.relative_to(root).parts,str(p)
            # The inliner and bounded-read suites have authored stdout oracles
            # paired with RXAS inputs. Keep generated run output out of all trees.
            oracle_root = root / 'research/level-l/toolchain/tests'
            stdout_oracle = ((p.parent == oracle_root and p.match('inliner2-*.stdout')) or
                             p == oracle_root / 'bounded-read/expected.stdout')
            if stdout_oracle:
                assert p.with_suffix('.rxas').is_file(), str(p)
            else:
                assert p.suffix not in ['.log','.stdout','.stderr','.timing'],str(p)
            assert p.name not in ['receipt.json','manifest.json','hashes.json'],str(p)
print('LEVEL_L_LAYOUT|PASS')
