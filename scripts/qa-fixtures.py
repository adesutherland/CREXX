"""Collect only portable VM fixture images and their declared byproducts.

The archive exchange authenticates the source and profile. The consumer also
checks the exact library images used to link these ordinary Release fixtures
before exposing them in a private, disposable Debug runtime donor.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys


FILES = (
    'bin/library.rxbin', 'bin/rxcexits.rxbin',
    'interpreter/test_rxvml_spans.rxbin', 'interpreter/test_context_output.rxbin',
    'interpreter/test_initializer_lineage.rxbin', 'interpreter/test_persistent_worker_executor.rxbin',
    *(f'langtools/tests/sustained-vm/{scenario}{extension}'
      for scenario in ('values', 'providers') for extension in ('.rxas', '.rxbin', '-linked.rxbin')),
)
LIBRARIES = ('bin/library.rxbin', 'bin/rxcexits.rxbin', 'bin/classlib.rxbin', 'bin/rxfnsg.rxbin')


def hashes(root, names):
    result = {}
    for name in names:
        src = root / name
        if (not src.is_file() or not src.stat().st_size or src.is_symlink()
                or not src.resolve().is_relative_to(root.resolve())):
            raise ValueError(f'missing or invalid ordinary fixture {name}')
        result[name] = hashlib.sha256(src.read_bytes()).hexdigest()
    return result


def inventory(images, libraries):
    key = subprocess.check_output(
        [sys.executable, Path(__file__).with_name('qa-package.py'), 'key', 'fixtures'],
        cwd=Path(__file__).resolve().parents[1], text=True).strip()
    return {'schema': 1, 'configuration': 'Release', 'key': key,
            'files': hashes(images, FILES), 'libraries': hashes(libraries, LIBRARIES)}


def copy_images(source, output, manifest):
    output.mkdir(parents=True, exist_ok=False)
    for name in FILES:
        target = output / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source / name, target)
    if hashes(output, FILES) != manifest['files']:
        raise ValueError('ordinary VM fixtures changed during transfer')


def collect(build, output):
    config = json.loads((build / 'qa-fixture-config.json').read_text(encoding='utf-8'))
    if (config['CMAKE_BUILD_TYPE'] != 'Release' or config.get('CREXX_QA_FIXTURE_TREE')
            or any('-fsanitize=' in config.get(name + suffix, '')
                   for name in ('CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS') for suffix in ('', '_RELEASE'))):
        raise ValueError('VM fixture collection requires ordinary Release producers')
    manifest = inventory(build, build)
    copy_images(build, output, manifest)
    (output / 'fixtures.json').write_text(json.dumps(manifest, sort_keys=True) + '\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['collect'])
    parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    collect(args.build, args.output)
