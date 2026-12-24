"""Project a validated cREXX SVG into a self-contained Canvas viewer."""

from base64 import b64encode
from hashlib import sha256
import json
from pathlib import Path
from string import Template


DOCUMENT = Template("""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src blob:; script-src '$script_hash'; style-src '$style_hash'; base-uri 'none'; form-action 'none'">
<title>cREXX Diagram</title>
<style>$style</style>
</head>
<body>
<div class="inspector">
  <label for="mark">Inspect mark</label>
  <select id="mark" disabled><option value="">Choose a mark</option></select>
  <output id="selection" for="mark" role="status">Loading diagram</output>
</div>
<div id="drawing">
  <canvas role="img" aria-label="Diagram">This diagram requires Canvas support.</canvas>
</div>
<noscript>Enable JavaScript to display the diagram.</noscript>
<script id="svg-source" type="application/json">$svg</script>
<script>$script</script>
</body>
</html>
""")

STYLE = Template("""
body { margin: 1rem; font-family: system-ui, sans-serif; }
.inspector { display: flex; align-items: baseline; flex-wrap: wrap; gap: .5rem; margin-bottom: 1rem; }
select { font: inherit; max-width: 100%; }
output { overflow-wrap: anywhere; }
#drawing { position: relative; max-width: ${width}px; }
#drawing > canvas, #drawing > svg { position: absolute; inset: 0; width: 100%; height: 100%; }
#drawing > svg { opacity: 0; }
""")

SCRIPT = """
const drawing = document.querySelector("#drawing");
const canvas = drawing.querySelector("canvas");
const marks = document.querySelector("#mark");
const selection = document.querySelector("#selection");
const selector = "[data-mark], [data-edge-label], [data-id]";
const markup = JSON.parse(document.querySelector("#svg-source").textContent);
const source = new DOMParser().parseFromString(markup, "image/svg+xml").documentElement;
const {width, height} = source.viewBox.baseVal;
drawing.style.aspectRatio = `${width} / ${height}`;

// The transparent SVG uses the browser's own paint order and hit testing.
// Both layers retain the resolved viewBox, including its world-space origin.
const hitLayer = source.cloneNode(true);
hitLayer.setAttribute("aria-hidden", "true");
drawing.append(hitLayer);

function idOf(element) {
    return element.dataset.mark ?? element.dataset.edgeLabel ?? element.dataset.id;
}

function showSelection() {
    selection.value = marks.value ? `Selected mark: ${marks.value}` : "No mark selected";
}

const ids = new Set();
for (const element of hitLayer.querySelectorAll(selector)) {
    const id = idOf(element);
    if (id && !ids.has(id)) {
        ids.add(id);
        marks.add(new Option(id, id));
    }
}
marks.addEventListener("change", showSelection);
hitLayer.addEventListener("click", event => {
    if (marks.disabled) return;
    const hit = event.target.closest(selector);
    marks.value = hit ? idOf(hit) : "";
    showSelection();
});

const context = canvas.getContext("2d");
const serializer = new XMLSerializer();
let currentSize;
let request = 0;

async function paint() {
    const box = drawing.getBoundingClientRect();
    if (!box.width || !box.height) return;
    const pixelWidth = Math.max(1, Math.round(box.width * devicePixelRatio));
    const pixelHeight = Math.max(1, Math.round(box.height * devicePixelRatio));
    const size = `${pixelWidth}x${pixelHeight}`;
    if (size === currentSize) return;
    currentSize = size;
    const version = ++request;
    delete canvas.dataset.ready;

    // Ask the SVG decoder to rasterize at the backing store's resolution.
    source.setAttribute("width", pixelWidth);
    source.setAttribute("height", pixelHeight);
    const url = URL.createObjectURL(new Blob([serializer.serializeToString(source)], {
        type: "image/svg+xml;charset=utf-8",
    }));
    try {
        const image = new Image();
        image.src = url;
        await image.decode();
        if (version !== request) return;
        canvas.width = pixelWidth;
        canvas.height = pixelHeight;
        context.drawImage(image, 0, 0, pixelWidth, pixelHeight);
        canvas.dataset.ready = "true";
        marks.disabled = false;
        showSelection();
    } catch {
        if (version === request) {
            marks.disabled = true;
            selection.value = "Could not display the diagram";
        }
    } finally {
        URL.revokeObjectURL(url);
    }
}

function watchResolution() {
    matchMedia(`(resolution: ${devicePixelRatio}dppx)`).addEventListener("change", () => {
        watchResolution();
        paint();
    }, {once: true});
}

new ResizeObserver(paint).observe(drawing);
watchResolution();
"""


def csp_hash(source: str) -> str:
    return "sha256-" + b64encode(sha256(source.encode("utf-8")).digest()).decode("ascii")


def write_canvas(svg: bytes, output: Path, width: int) -> None:
    """Embed passive, already validated SVG as an XML string for the viewer."""
    payload = json.dumps(svg.decode("utf-8")).replace("<", "\\u003c")
    style = STYLE.substitute(width=width)
    output.write_text(DOCUMENT.substitute(svg=payload, style=style, script=SCRIPT,
                                          script_hash=csp_hash(SCRIPT), style_hash=csp_hash(style)),
                      encoding="utf-8")
