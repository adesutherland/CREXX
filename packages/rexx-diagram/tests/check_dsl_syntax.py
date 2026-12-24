"""Exercise the shared diagram syntax through the native document consumers."""

import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET


@dataclass(frozen=True)
class Reader:
    program: str
    stem: str
    suffix: str
    legacy_header: str
    body: str
    caption: str
    source_first: bool = False


THEME = """theme daylight #FFFFFF #EEEEEE #888888 #335577 #112233
paint daylight record #FFFFFF #335577
"""
PREAMBLE = "// Un document d’exemple\n\n  // Les déclarations suivent.\n"
READERS = {
    "graph": Reader("service_authoring", "diagram", ".diagram", "diagram 1", THEME + """\
routing rounded adaptive
node reader rectangle record Café  東京 // lecteur
node desk rectangle record Lending desk
edge request reader east desk west
head request open
place reader 0 0
place desk 220 0
""", "Café  東京 // lecteur"),
    "object": Reader("object_example", "objects", ".objects", "diagram 1", THEME + """\
node reader object record ada : Reader | lieu = Café 東京
node loan object record loan42 : Loan | état = prêt
edge holds reader east loan west
head holds none
""", "lieu = Café 東京"),
    "sequence": Reader("sequence_example", "sequence", ".sequence", "sequence 1", """\
activations on
participant reader Lecteur
participant desk Lending desk
call request reader desk Réserver  café // lecteur
reply confirm desk reader Prêt confirmé
""", "Réserver  café // lecteur"),
    "class": Reader("uml_structure", "diagram", ".uml", "uml 1 class", """\
class reader 0 0 Lecteur
class loan 340 0 Prêt
association holds reader east loan west Réserve  東京 // lecteur
""", "Réserve  東京 // lecteur", source_first=True),
    "activity": Reader("uml_behavior", "diagram", ".uml", "uml 1 activity", """\
initial start 0 0
action scan 0 1 Scanner  café // lecteur
decision result 0 2
final done 0 3
flow enter start scan
flow check scan result
flow allowed result done [autorisé]
route enter straight
""", "Scanner  café // lecteur", source_first=True),
}


def render(vm, image_dir, reader, source, output):
    output.mkdir()
    paths = [source, output] if reader.source_first else [output, source]
    return subprocess.run(
        [vm, image_dir / f"{reader.program}-linked.rxbin", "-a", *paths],
        check=False, capture_output=True, text=True, timeout=30,
    )


def rendered(output, stem):
    svg = (output / f"{stem}.svg").read_bytes()
    geometry = (output / f"{stem}.json").read_bytes()
    return svg, geometry


def check_caption(reader, svg, geometry):
    assert reader.caption in set(ET.fromstring(svg).itertext())
    data = json.loads(geometry)
    labels = {node["label"] for node in data["nodes"]}
    labels.update(text["text"] for node in data["nodes"] for text in node.get("texts", []))
    labels.update(span["label"] for span in data.get("spans", []))
    assert reader.caption in labels, labels


def check_successes(vm, image_dir, tool, work):
    for kind, reader in READERS.items():
        ordinary = work / f"{kind}-legacy{reader.suffix}"
        ordinary.write_text(reader.legacy_header + "\n" + reader.body, encoding="utf-8")
        old_output = work / f"{kind}-legacy"
        result = render(vm, image_dir, reader, ordinary, old_output)
        assert result.returncode == 0, result
        old_artifacts = rendered(old_output, reader.stem)
        check_caption(reader, *old_artifacts)

        source = work / f"{kind}-canonical{reader.suffix}"
        content = PREAMBLE + f"diagram 1 {kind}\n" + reader.body
        source.write_bytes(content.replace("\n", "\r\n").encode("utf-8"))
        output = work / f"{kind}-canonical"
        result = render(vm, image_dir, reader, source, output)
        assert result.returncode == 0, result
        assert rendered(output, reader.stem) == old_artifacts, kind

        if kind in ("object", "sequence"):
            generic = source.with_suffix(".uml")
            generic.write_bytes(source.read_bytes())
            cli_output = work / f"{kind}-generic-uml"
            result = subprocess.run([tool, "uml", generic, cli_output], check=False,
                                    capture_output=True, text=True, timeout=30)
            assert result.returncode == 0, result
            assert json.loads(result.stdout)["kind"] == kind
            assert rendered(cli_output, "diagram") == old_artifacts, kind


def check_rejection(vm, image_dir, work, kind, tag, old, replacement, *, token=None, message=None):
    reader = READERS[kind]
    text = PREAMBLE + f"diagram 1 {kind}\n" + reader.body
    assert text.count(old + "\n") == 1, old
    line = text[:text.index(old + "\n")].count("\n") + 1
    source = work / f"{kind}-{tag}{reader.suffix}"
    source.write_text(text.replace(old + "\n", replacement + "\n"), encoding="utf-8")
    output = work / f"{kind}-{tag}"
    result = render(vm, image_dir, reader, source, output)
    assert result.returncode != 0 and not list(output.iterdir()), result
    prefix = f"{source}:{line}:"
    if token is not None:
        column = replacement.index(token) + 1 if token else len(replacement) + 1
        match = re.search(rf"^{re.escape(prefix)}{column}:\s+(.+)$", result.stdout, re.MULTILINE)
        assert match is not None, (prefix, column, result)
        if token:
            assert token in match[1], result
    else:
        assert message and re.search(rf"^{re.escape(prefix)}.*{re.escape(message)}", result.stdout,
                                     re.MULTILINE), result


def check_rejections(vm, image_dir, work):
    for kind, tag, old, replacement, token in (
        ("graph", "missing-spacing", "routing rounded adaptive", "  routing rounded", ""),
        ("object", "extra-field", "head holds none", "  head holds none surplus", "surplus"),
        ("object", "utf8-column", "head holds none", "head prêt sideways", "sideways"),
        ("sequence", "bad-mode", "activations on", "  activations off", "off"),
        ("class", "bad-side", "association holds reader east loan west Réserve  東京 // lecteur",
         "  association holds reader sideways loan west Réserve  東京 // lecteur", "sideways"),
        ("activity", "bad-route", "route enter straight", "  route enter zigzag", "zigzag"),
    ):
        check_rejection(vm, image_dir, work, kind, tag, old, replacement, token=token)

    for kind, old, replacement, message in (
        ("graph", "node desk rectangle record Lending desk", "node desk rectangle missing Lending desk",
         "unknown paint role 'missing'"),
        ("object", "node loan object record loan42 : Loan | état = prêt",
         "node loan object missing loan42 : Loan | état = prêt", "unknown paint role 'missing'"),
        ("sequence", "reply confirm desk reader Prêt confirmé", "reply confirm reader desk Prêt confirmé",
         "does not match call 'request'"),
        ("class", "association holds reader east loan west Réserve  東京 // lecteur",
         "association holds reader east missing west Réserve  東京 // lecteur", "unknown target element 'missing'"),
        ("activity", "flow allowed result done [autorisé]", "flow allowed result done autorisé", "needs a [guard]"),
    ):
        check_rejection(vm, image_dir, work, kind, "semantic", old, replacement, message=message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rxvm", type=Path)
    parser.add_argument("image_dir", type=Path, help="directory of native linked images")
    parser.add_argument("tool", type=Path, help="configured crexx-diagram command")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="crexx-diagram-syntax-") as temporary:
        work = Path(temporary)
        check_successes(args.rxvm, args.image_dir, args.tool, work)
        check_rejections(args.rxvm, args.image_dir, work)
    print("RXDIAGRAM_DSL_SYNTAX_CHECK_OK")


if __name__ == "__main__":
    main()
