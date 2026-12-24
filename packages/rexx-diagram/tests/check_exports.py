"""Compare local exports of the revised Shop Checkout and its chart fixture."""

import argparse
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory


SHOP = Path(__file__).resolve().parents[1] / "examples" / "astronomy-shop"
WIDTH = 640
CHART_HEADING = "Example checkout outcomes"
FIXTURES = {
    "checkout": ("shared/checkout-paths-revised.diagram", (
        ("node", "handler"), ("edge", "dispatch"), ("edge", "price"),
    )),
    "charts": ("charts/embedded.diagram", (
        ("node", "runner"), ("edge", "results"), ("mark", "outcomes:declined"),
        ("mark", "scenarios:payment"), ("mark", "runs:thursday"),
    )),
}


def command(tool, *args, reject=False):
    result = subprocess.run([tool, *args], capture_output=True, encoding="utf-8", timeout=60)
    assert (result.returncode != 0) == reject, (args, result.stdout, result.stderr)
    return json.loads(result.stderr if reject else result.stdout)


def snapshot(directory):
    return {path: path.read_bytes() for path in directory.rglob("*") if path.is_file()}


def png_size(path):
    with path.open("rb") as stream:
        header = stream.read(24)
    assert header[:16] == b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR", path
    return struct.unpack(">II", header[16:])


def pdf_size(pdfinfo, path):
    result = subprocess.run([pdfinfo, path], capture_output=True, encoding="utf-8", timeout=10,
                            env={**os.environ, "LC_ALL": "C"})
    assert result.returncode == 0, result.stderr
    assert re.search(r"^Pages:\s+1$", result.stdout, re.MULTILINE), result.stdout
    size = re.search(r"^Page size:\s+([\d.]+) x ([\d.]+) pts", result.stdout, re.MULTILINE)
    assert size, result.stdout
    return tuple(map(float, size.groups()))


def probe_points(tool, drawing, geometry, probes, scratch):
    nodes = {item["id"]: item for item in geometry["nodes"]}
    edges = {item["id"]: item for item in geometry["edges"]}
    marks = {mark["id"]: mark for node in nodes.values() for mark in node.get("marks", [])}
    result = []
    for kind, id_ in probes:
        item = command(tool, "inspect", drawing["svg"], drawing["geometry"], f"--{kind}", id_,
                       "--output", scratch / "selection.svg")["selection"]
        assert (item["kind"], item["id"]) == (kind, id_), item
        if kind == "node":
            node = nodes[id_]
            point = (node["x"] + node["width"] / 2, node["y"] + node["height"] / 2)
        elif kind == "edge":
            points = edges[id_]["points"]
            start, end = max(zip(points, points[1:]), key=lambda pair: math.dist(*pair))
            point = [(a + b) / 2 for a, b in zip(start, end)]
        else:
            assert item["mark"] == marks[id_], item
            point = marks[id_]["anchor"]
        result.append({"id": item["id"], "point": point})
    return result


def check_vector_text(path, expected):
    text = subprocess.run(["pdftotext", "-layout", path, "-"], check=True, capture_output=True,
                          encoding="utf-8", timeout=10).stdout
    for label in expected:
        assert label in text, (path, label)
    images = subprocess.run(["pdfimages", "-list", path], check=True, capture_output=True,
                            encoding="utf-8", timeout=10).stdout
    assert not re.search(r"^\s*\d+\s+\d+\s+", images, re.MULTILINE), (path, images)


def check_fixture(tool, pdfinfo, pdftoppm, destination, source, probes, scratch):
    drawing = command(tool, "draw", source, destination)
    charts = destination.name == "charts"
    before = snapshot(destination)
    geometry = json.loads(Path(drawing["geometry"]).read_text(encoding="utf-8"))
    _, _, world_width, world_height = geometry["bounds"]
    height = WIDTH * world_height / world_width
    for format_, extension in (("png", "png"), ("pdf", "pdf"), ("canvas", "html")):
        path = destination / f"diagram.{extension}"
        # Exercise the public default with PNG and the explicit option with PDF and Canvas.
        width = [] if format_ == "png" else ["--width", str(WIDTH)]
        report = command(tool, "export", destination, path, "--format", format_, *width)
        assert Path(report["svg"]).resolve() == Path(drawing["svg"]).resolve(), report
        assert Path(report["geometry"]).resolve() == Path(drawing["geometry"]).resolve(), report
        assert Path(report["output"]).resolve() == path.resolve() and report["format"] == format_, report
        assert report["width_css_px"] == WIDTH and math.isclose(report["height_css_px"], height), report
        if format_ == "png":
            assert png_size(path) == (report["width_px"], report["height_px"]) == (WIDTH, math.ceil(height)), report
        elif format_ == "pdf":
            page_width, page_height = pdf_size(pdfinfo, path)
            assert page_width == report["width_pt"] == 480, report
            assert math.isclose(report["height_pt"], height * 0.75), report
            assert math.isclose(page_height, height * 0.75, abs_tol=0.01), (page_height, report)
            labels = ([CHART_HEADING, "Declined", "18.0%", "Payment", "24", "Thu", "23"]
                      if charts
                      else ["Order handler", "Order publisher", "Publishes event", "Kafka", "Totals prices"])
            check_vector_text(path, labels)
        else:
            assert "<canvas " in path.read_text(encoding="utf-8"), path
    added = {destination / f"diagram.{suffix}" for suffix in ("png", "pdf", "html")}
    assert {path: data for path, data in snapshot(destination).items() if path not in added} == before, destination
    view = {"bounds": geometry["bounds"], "svg": drawing["svg"], "canvas": str(destination / "diagram.html"),
            "probes": probe_points(tool, drawing, geometry, probes, scratch)}
    if pdftoppm and charts:
        raster = scratch / "charts-pdf"
        subprocess.run([pdftoppm, "-r", "96", "-singlefile", "-png", destination / "diagram.pdf", raster],
                       check=True, capture_output=True, timeout=10)
        view["heading_pdf_raster"] = str(raster.with_suffix(".png"))
    return view


def check_rejections(tool, drawing, scratch):
    svg = drawing / "diagram.svg"
    source_bytes = svg.read_bytes()
    result = command(tool, "export", drawing, svg, "--format", "canvas", reject=True)
    assert "overwrite" in result["error"].lower() and svg.read_bytes() == source_bytes, result

    destination = scratch / "rejected.html"
    result = command(tool, "export", drawing, destination, "--format", "canvas", "--width", "0", reject=True)
    assert "width" in result["error"].lower() and not destination.exists(), result

    mismatch = scratch / "mismatch"
    mismatch.mkdir()
    shutil.copyfile(svg, mismatch / "diagram.svg")
    geometry = json.loads((drawing / "diagram.json").read_text(encoding="utf-8"))
    geometry["bounds"][0] += 1
    (mismatch / "diagram.json").write_text(json.dumps(geometry), encoding="utf-8")
    sentinel = b"previous output\n"
    destination.write_bytes(sentinel)
    result = command(tool, "export", mismatch, destination, "--format", "canvas", reject=True)
    assert "bounds" in result["error"].lower() or "viewbox" in result["error"].lower(), result
    assert destination.read_bytes() == sentinel


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path, help="built crexx-diagram command")
    parser.add_argument("--browser", action="store_true", help="test Canvas picking and PDF heading fidelity")
    parser.add_argument("--output", type=Path, help="save exports and browser screenshots in this scratch directory")
    args = parser.parse_args()
    pdfinfo = shutil.which("pdfinfo")
    if not all((pdfinfo, shutil.which("pdftotext"), shutil.which("pdfimages"))):
        parser.error("PDF checks require Poppler's pdfinfo, pdftotext and pdfimages on PATH")
    node = shutil.which("node") if args.browser else None
    pdftoppm = shutil.which("pdftoppm") if args.browser else None
    if args.browser and not node:
        parser.error("Node is required for --browser")
    if args.browser and not pdftoppm:
        parser.error("Poppler's pdftoppm is required for --browser")
    with TemporaryDirectory(prefix="crexx-diagram-exports-") as directory:
        scratch = Path(directory)
        work = args.output.resolve() if args.output else scratch
        authored = {**snapshot(SHOP / "shared"), **snapshot(SHOP / "charts")}
        views = [check_fixture(args.tool.resolve(), pdfinfo, pdftoppm, work / name, SHOP / source, probes, scratch)
                 for name, (source, probes) in FIXTURES.items()]
        check_rejections(args.tool.resolve(), work / "checkout", scratch)
        assert {**snapshot(SHOP / "shared"), **snapshot(SHOP / "charts")} == authored
        if node:
            subprocess.run([node, Path(__file__).with_name("check_exports_browser.cjs")], check=True,
                           input=json.dumps({"width": WIDTH, "views": views, "screenshots": bool(args.output)}),
                           encoding="utf-8", timeout=105)
    print("RXDIAGRAM_EXPORTS_OK")


if __name__ == "__main__":
    main()
