"""Export an already resolved cREXX drawing at a publication width."""

from math import ceil, isfinite
import os
from pathlib import Path
import re
import shutil
from struct import unpack
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from diagram_inspector import SVG
from diagram_scan import Drawing


EXTENSIONS = {"png": ".png", "pdf": ".pdf", "canvas": ".html"}
SVG_ELEMENTS = {SVG + tag for tag in (
    "svg", "defs", "g", "rect", "path", "line", "text", "title", "circle", "clipPath", "marker",
)}
SVG_ATTRIBUTES = frozenset("""
    id viewBox x y width height x1 y1 x2 y2 cx cy r overflow d
    fill stroke stroke-width stroke-dasharray stroke-linecap stroke-linejoin paint-order opacity
    clip-path marker-end markerWidth markerHeight markerUnits refX refY orient
    text-anchor dominant-baseline font-family font-size font-weight text-decoration
    data-id data-part data-shape data-mark data-mark-kind data-text-id data-frame data-port
    data-span-id data-box-id data-edge-label data-reporting-group data-routing-group data-routing-kind
""".split())
SVG_ID = re.compile(r"[A-Za-z][A-Za-z0-9_-]*")
SVG_PAINT = re.compile(r"#[0-9a-fA-F]{6}|none")
LOCAL_REFERENCE = re.compile(r"url\(#([A-Za-z][A-Za-z0-9_-]*)\)")
FONT_FAMILY_PART = re.compile(r"""(?:[^,'"\\]|\\.|"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')+""")


class PassiveSVGBuilder(ET.TreeBuilder):
    def doctype(self, name, pubid, system):
        raise ValueError("Export SVG must not contain a document type declaration")

    def pi(self, target, data):
        raise ValueError("Export SVG must not contain processing instructions")


def read_svg(path):
    try:
        svg = ET.fromstring(path.read_text(encoding="utf-8"), parser=ET.XMLParser(target=PassiveSVGBuilder()))
    except (ET.ParseError, ValueError) as error:
        raise ValueError(f"{path}: {error}") from error
    if svg.tag != SVG + "svg":
        raise ValueError("Expected a resolved cREXX SVG")

    # The native renderer emits a closed vocabulary of passive SVG marks.
    # Both the browser and librsvg receive a serialization of this checked tree.
    ids = {}
    references = []
    for element in svg.iter():
        if element.tag not in SVG_ELEMENTS:
            raise ValueError(f"Unsupported export SVG element {element.tag!r}")
        if unexpected := element.attrib.keys() - SVG_ATTRIBUTES:
            raise ValueError(f"Unsupported export SVG attributes {sorted(unexpected)!r}")
        if (id_ := element.get("id")) is not None:
            if not SVG_ID.fullmatch(id_) or id_ in ids:
                raise ValueError(f"Invalid or duplicate export SVG element ID {id_!r}")
            ids[id_] = element.tag
        for key in ("fill", "stroke"):
            if key in element.attrib and not SVG_PAINT.fullmatch(element.get(key)):
                raise ValueError(f"Unsupported export SVG paint {element.get(key)!r}")
        for key, tag in (("clip-path", "clipPath"), ("marker-end", "marker")):
            if key in element.attrib:
                match = LOCAL_REFERENCE.fullmatch(element.get(key))
                if match is None:
                    raise ValueError(f"Export SVG {key} must refer to a local SVG element")
                references.append((match[1], SVG + tag))
    for id_, tag in references:
        if ids.get(id_) != tag:
            raise ValueError(f"Invalid export SVG reference to {id_!r}")
    return svg


def check_output(drawing, output, extension):
    if output.is_symlink():
        raise ValueError(f"Export output must be a regular file: {output}")
    resolved = output.resolve()
    artifacts = [drawing / name for name in ("diagram.svg", "diagram.json", "diagram.placed", "brief.json",
                                             "reading-profile.json")]
    if any(resolved == artifact.resolve() for artifact in artifacts) or resolved.is_relative_to(drawing / "inputs"):
        raise ValueError(f"Export output would overwrite a drawing artifact: {output}")
    if output.suffix.lower() != extension:
        raise ValueError(f"Export output must have the {extension} extension: {output}")
    if output.exists() and not output.is_file():
        raise ValueError(f"Export output must be a regular file: {output}")


def macos_pdf_environment(svg):
    families = [(element, family) for element in svg.iter() if (family := element.get("font-family"))]
    if not any(part.strip().lower() == "system-ui" for _, family in families
               for part in FONT_FAMILY_PART.findall(family)):
        return None

    # FreeType embeds the chosen macOS system font instance. Fontconfig
    # uses different names for the system and default sans-serif faces.
    names = {"system-ui": "System Font", "sans-serif": "Helvetica,sans-serif"}
    for element, family in families:
        element.set("font-family", FONT_FAMILY_PART.sub(
            lambda part: names.get(part[0].strip().lower(), part[0]), family,
        ))
    return {**os.environ, "PANGOCAIRO_BACKEND": "fontconfig"}


def convert(svg, target, format_, width, height, *, env=None):
    renderer = shutil.which("rsvg-convert")
    if renderer is None:
        raise ValueError(f"{format_.upper()} export requires rsvg-convert on PATH")
    command = [renderer, f"--format={format_}", "--keep-aspect-ratio",
               f"--width={width:.17g}px", f"--height={height:.17g}px"]
    if format_ == "pdf":
        width_pt, height_pt = width * 0.75, height * 0.75
        command.extend((f"--page-width={width_pt:.17g}pt", f"--page-height={height_pt:.17g}pt"))
    try:
        with target.open("wb") as stream:
            run = subprocess.run(command, input=svg, stdout=stream, stderr=subprocess.PIPE, timeout=45, env=env)
    except subprocess.TimeoutExpired as error:
        raise ValueError(f"rsvg-convert timed out during {format_.upper()} export") from error
    if run.returncode:
        detail = run.stderr.decode("utf-8", errors="replace").strip()
        raise ValueError(f"rsvg-convert failed during {format_.upper()} export: {detail or run.returncode}")

    with target.open("rb") as stream:
        header = stream.read(24)
    if format_ == "pdf":
        if not header.startswith(b"%PDF-"):
            raise ValueError("rsvg-convert did not produce a PDF")
        return {"width_pt": width_pt, "height_pt": height_pt}
    if len(header) != 24 or not header.startswith(b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR"):
        raise ValueError("rsvg-convert did not produce a PNG")
    width_px, height_px = unpack(">II", header[16:])
    if width_px != width or height_px != ceil(height):
        raise ValueError(f"rsvg-convert produced an unexpected PNG size of {width_px} × {height_px}")
    return {"width_px": width_px, "height_px": height_px}


def export(drawing, output, format_, width):
    drawing, output = Path(drawing), Path(output)
    svg_path, geometry_path = drawing / "diagram.svg", drawing / "diagram.json"
    check_output(drawing.resolve(), output, EXTENSIONS[format_])
    if width <= 0:
        raise ValueError("Export width must be a positive integer in CSS pixels")
    svg = read_svg(svg_path)
    _, _, world_width, world_height = Drawing(svg_path, geometry_path, svg_root=svg).bounds
    try:
        height = width * (world_height / world_width)
    except OverflowError as error:
        raise ValueError("Export size must be finite") from error
    if not isfinite(height) or height <= 0:
        raise ValueError("Export size must be finite and positive")

    # Size the copy's viewport without changing the resolved world geometry.
    svg.set("width", f"{width}px")
    svg.set("height", f"{height:.17g}px")
    env = macos_pdf_environment(svg) if format_ == "pdf" and sys.platform == "darwin" else None
    ET.register_namespace("", SVG[1:-1])
    document = ET.tostring(svg, encoding="utf-8").replace(b"\r", b"&#13;")
    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".diagram-export-", dir=output.parent) as directory:
        target = Path(directory) / output.name
        dimensions = {}
        if format_ == "canvas":
            from diagram_canvas import write_canvas

            write_canvas(document, target, width)
        else:
            dimensions = convert(document, target, format_, width, height, env=env)
        target.replace(output)

    return {"format": format_, "svg": str(svg_path), "geometry": str(geometry_path), "output": str(output),
            "width_css_px": width, "height_css_px": height, **dimensions}


def bind(commands):
    parser = commands.add_parser("export", help="Export a resolved drawing to PNG, vector PDF or Canvas HTML.")
    parser.add_argument("drawing", type=Path, help="Draw directory containing diagram.svg and diagram.json")
    parser.add_argument("output", type=Path, help="Destination file with the .png, .pdf or .html extension")
    parser.add_argument("--format", choices=EXTENSIONS, required=True, help="Export format")
    parser.add_argument("--width", type=int, default=640, help="Publication width in CSS pixels (default 640)")
    parser.set_defaults(handler=lambda a: export(a.drawing, a.output, a.format, a.width))
