"""Exercise SDK contract capture, native binary records and host DECL_ONLY parity."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

tool, das, check_image, fs, fs_table, objects, objects_table, probe, no_init = map(Path, sys.argv[1:])


def run(*command, error=None, env=None, cwd=None):
    result = subprocess.run(command, capture_output=True, cwd=cwd, env=env, timeout=20)
    if error:
        assert result.returncode != 0 and error in result.stderr.decode(), (command, result.stderr)
        assert not result.stdout, (command, result.stdout)
    else:
        assert result.returncode == 0, (command, result.stderr)
    return result.stdout


def declarations(plugin):
    return run(tool, "--rxas", plugin).decode("utf-8").splitlines()


def check_pair(plugin, table, expected_count, name, result, args, headers):
    provider = plugin.stem
    text = declarations(plugin)
    assert text[:2] == ["/* RXAS 1.0 */", ".globals=0"]
    assert text == declarations(table)
    assert len([line for line in text if " .expose=" in line]) == expected_count
    assert f'{name}() .expose={name}' in text
    assert f'.meta "{name}"="b" "{result}" {name}() "{args}"' in text
    assert f'.meta "{name}"=".provider" "{provider}"' in text
    assert set(headers) <= set(text)
    sidecar = plugin.parent / "contracts" / (provider + ".rxbin")
    assert not plugin.with_suffix(".rxbin").exists()
    data = sidecar.read_bytes()
    assert data.startswith(b"cReXx008")
    assert data == (table.parent / "contracts" / sidecar.name).read_bytes()
    image = work / sidecar.name
    image.write_bytes(b"previous contract")
    run(tool, "--rxbin", plugin, "-o", image)
    assert data == image.read_bytes()
    run(check_image, image, str(expected_count))
    # Windows text streams emit CRLF. Keep the RXBIN comparison above byte-exact.
    dump = run(das, "-p", image).decode().replace("\r\n", "\n")
    assert f"* MODULE - {provider}\n" in dump
    assert "* CODE SEGMENT - Size 0x0\n" in dump
    assert ".globals=0\n" in dump
    assert len(re.findall(r" EXPOSED-PROC .*? <-- as ", dump)) == expected_count
    assert len(re.findall(r" META-PROVIDER @\w+ flags=1 ", dump)) == expected_count
    assert f'PROC {name}() exposed from external <-- {name}\n' in dump
    assert f'EXPOSED-PROC {name}() <-- as {name}\n' in dump
    assert f'META-FUNC @0x000000 "{name}" "b" "{result}" {name}() "{args}"' in dump
    assert f'META-PROVIDER @0x000000 flags=1 "{name}" "{provider}"' in dump
    return dump


with tempfile.TemporaryDirectory(prefix="rxpa-contract-") as scratch:
    work = Path(scratch)
    fs_dump = check_pair(fs, fs_table, 28, "rxfs.source.§factory", ".rxfs..source",
                         "path=.string,bytebudget=.int", [
        '.meta "rxfs.source"="b" ".unknown" .class',
        '.meta "rxfs.fileguard"="method" "held" ".int" "" .member',
    ])
    assert 'META-CLASS @0x000000 "rxfs.source" "b" ".unknown"' in fs_dump
    obj_dump = check_pair(objects, objects_table, 17, "rxpa_objects.counter.doubled", ".int", "", [
        '.meta "rxpa_objects.box"="rxpa_objects.counter" .implements',
        '.meta "rxpa_objects.counter"="final method" "doubled" ".int" "" .member',
        '.meta "rxpa_objects.counter"="b" ".unknown" .interface',
    ])
    assert 'META-IMPLEMENTS @0x000000 "rxpa_objects.box" "rxpa_objects.counter"' in obj_dump
    assert 'META-INTERFACE @0x000000 "rxpa_objects.counter" "b" ".unknown"' in obj_dump
    assert 'META-MEMBER @0x000000 "rxpa_objects.box" "method" "exchange" ".void" "expose amount=.int"' in obj_dump

    # Query precedence survives renaming. The table-only archive has no query.
    for plugin, expected in [(objects, objects.stem), (probe, probe.stem), (fs_table, "renamed")]:
        renamed = work / "renamed.rxplugin"
        shutil.copyfile(plugin, renamed)
        text = run(tool, "--rxas", renamed.name, cwd=work).decode()
        assert f'=".provider" "{expected}"' in text
        renamed.unlink()

    generated = work / "override.rxas"
    run(tool, "--rxas", "--provider", "alternate.provider-1", probe, "-o", generated)
    text = generated.read_text()
    assert '.meta "probe.box.field"="b" ".int" .attr 1' in text
    assert '.meta "probe.first"="b" ".int" probe.first() ""' in text
    assert '.meta "probe.first"=".provider" "alternate.provider-1"' in text
    assert r'probe.default() "value=\"a\\b\""' in text
    dump = run(das, "-p", probe.parent / "contracts" / (probe.stem + ".rxbin")).decode()
    assert 'META-ATTR @0x000000 "probe.box.field" "b" ".int" 1' in dump

    for case, diagnostic in {
        "header": "invalid class header", "header_type": "invalid metadata type",
        "implements": "invalid class header", "return": "return at offset",
        "args": "arguments at offset", "member": "arguments at offset",
        "kind": "unsupported member kind", "slot": "invalid slot", "type": "void attribute",
    }.items():
        env = dict(os.environ, CREXX_RXPA_CONTRACT_FIXTURE=case)
        for mode in ("--rxas", "--rxbin"):
            run(tool, mode, probe, "-o", generated, error=diagnostic, env=env)
            assert generated.read_text() == text
    run(tool, "--rxbin", fs, error="Usage")
    run(tool, "--rxbin", "--rxas", fs, error="Usage")
    run(tool, "--rxas", "--provider", "bad/id", fs, error="invalid provider ID")
    run(tool, "--rxas", no_init, error="no _initfuncs")
    run(tool, "--rxas", work / "missing.rxplugin", error="cannot load")
    run(tool, "--rxbin", fs, "-o", work / "missing" / "file", error="rxpa-contract:")

    # Force replacement to fail after writing the sibling file.
    occupied = work / "occupied"
    occupied.mkdir()
    before = set(work.iterdir())
    run(tool, "--rxbin", fs, "-o", occupied, error="cannot write")
    assert occupied.is_dir() and set(work.iterdir()) == before
