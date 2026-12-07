"""Build the UML example gallery from the same Rexx renderers as the public CLI."""

import argparse
from html import escape
from pathlib import Path
import shutil
import tempfile
import xml.etree.ElementTree as ET

from authoring_gallery import SVG, element, label, place
from diagram_edits import read_json
from diagram_uml import render
from uml_views import VIEWS


ROUTE_EXAMPLES = {"activity": ("explained", "Restricted branch into the merge"),
                  "state-machine": ("cancelled", "Hold expiry back to Available")}
STYLES = ("straight", "elbow", "curved")


def source_name(kind):
    return {"object": "object.objects", "sequence": "sequence.sequence"}.get(kind, f"{kind}.uml")


def style_variants(source, directory, relation):
    """Render the same source three ways, changing just the chosen route directive."""
    lines = source.read_text(encoding="utf-8").splitlines()
    index, = [i for i, line in enumerate(lines) if line.split()[:2] == ["route", relation]]
    fields = lines[index].split()
    authored = fields[2]
    edits = directory / "styles"
    edits.mkdir()
    with tempfile.TemporaryDirectory() as scratch:
        variant = Path(scratch) / source.name
        for style in STYLES:
            if style == authored:
                continue
            fields[2] = style
            lines[index] = " ".join(fields)
            variant.write_text("\n".join(lines) + "\n", encoding="utf-8")
            render(variant, edits / style)
    return authored


def overview(directory):
    """A compact visual index of four different UML reading tasks."""
    canvas = ET.Element(SVG + "svg", {"viewBox": "0 0 1200 740", "width": "1200", "height": "740",
                                      "font-family": "system-ui,sans-serif", "role": "img"})
    element(canvas, "title", {}, "Library lending in four UML views")
    element(canvas, "rect", {"width": 1200, "height": 740, "fill": "#f4f6f7"})
    label(canvas, 26, 48, "Library lending", 33, "#203647", 700)
    for index, kind in enumerate(("class", "activity", "deployment", "timing")):
        x = 22 + 587 * (index % 2)
        y = 66 + 330 * (index // 2)
        element(canvas, "rect", {"x": x, "y": y, "width": 569, "height": 314, "rx": 12,
                                 "stroke": "#d4e1e2", "fill": "#ffffff"})
        label(canvas, x + 17, y + 33, VIEWS[kind].title, 19, "#20474c", 650)
        rect = read_json(directory / kind / "diagram.json")["bounds"]
        scale = min(539 / rect[2], 253 / rect[3])
        width, height = rect[2] * scale, rect[3] * scale
        diagram = ET.parse(directory / kind / "diagram.svg").getroot()
        place(canvas, diagram, f"example-{kind}", x + (569-width)/2, y + 44 + (253-height)/2, width, rect)
    ET.ElementTree(canvas).write(directory / "overview.svg", encoding="utf-8", xml_declaration=True)


def gallery(directory, authored_styles):
    nav, articles = [], []
    for family in ("Structure", "Behavior", "Interaction"):
        items = [(k, v) for k, v in VIEWS.items() if v.family == family]
        links = "".join(f'<a href="#{k}">{v.title}</a>' for k, v in items)
        nav.append(f'<section><h2>{family}</h2>{links}</section>')
        for kind, view in items:
            source = "source" + Path(source_name(kind)).suffix
            brief = read_json(directory / kind / "brief.json")
            questions = "".join(f"<li>{escape(q)}</li>" for q in brief["reading_questions"])
            controls = ""
            if kind in authored_styles:
                options = []
                for style in STYLES:
                    active = style == authored_styles[kind]
                    folder = kind if active else f"{kind}/styles/{style}"
                    options.append(f'<option value="{folder}"{" selected" if active else ""}>{style.title()}</option>')
                controls = (f'<label class="route-choice">{ROUTE_EXAMPLES[kind][1]} '
                            f'<select>{"".join(options)}</select></label>')
            articles.append(f'''<article id="{kind}"><header><p class="family">{view.family}</p>
<h2>{view.title}</h2><p>{escape(brief["purpose"] or view.choose_when)}</p>{controls}</header>
<a href="{kind}/diagram.svg"><img src="{kind}/diagram.svg" alt="{view.title} example in the library lending system"></a>
<div class="details"><section><h3>When to use this view</h3><p>{escape(view.choose_when)} {escape(view.distinguish)}</p>
<p class="links"><a href="{kind}/{source}">Editable source</a> · <a href="{kind}/diagram.svg">Full-size SVG</a> · <a href="{kind}/diagram.json">Geometry</a> · <a href="{kind}/brief.json">LLM brief</a> · <a href="{kind}/reading-profile.json">Reading profile</a></p></section>
<section><h3>Read the drawing</h3><ul>{questions}</ul></section></div></article>''')
    html = '''<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Library lending · UML views</title><style>
*{box-sizing:border-box}body{margin:0;background:#f5f7f7;color:#1a3443;font:16px/1.5 system-ui,sans-serif}
main{max-width:1600px;margin:auto;padding:1.5rem 3vw 3rem}h1{font-size:clamp(1.8rem,3vw,3rem);letter-spacing:-.04em;margin:.5rem 0 1.25rem}
.workspace{display:grid;grid-template-columns:minmax(165px,215px) minmax(0,1fr);gap:2rem}nav h2,.family{color:#40666c;font-size:.83rem;font-weight:650;letter-spacing:.045em}nav section{margin-bottom:.95rem}nav h2{margin:.25rem 0}
nav a{display:block;text-decoration:none;border-radius:6px;padding:.2rem .65rem;color:#213b49}nav a[aria-current],nav a:hover{background:#dcebea;color:#124e51}
article{background:white;border:1px solid #d6e0e1;border-radius:14px;margin-bottom:1rem;overflow:hidden}article header,.details{padding:1rem 1.35rem}article h2{font-size:2rem;margin:.1rem 0;letter-spacing:-.03em}h3{font-size:1rem;margin:.25rem 0}p{margin:.2rem 0}
article img{display:block;width:100%;height:auto;max-height:60vh;padding:.8rem;border-block:1px solid #e2e8e7;object-fit:contain}
.details{display:grid;grid-template-columns:1fr 1fr;gap:1.3rem}.details ul{padding-left:1.2rem;margin:.25rem 0}.links{font-size:.86rem;padding-top:.7rem}a{color:#245c62}a:focus-visible{outline:2px solid #22877f;outline-offset:2px}
.route-choice{display:flex;align-items:center;gap:.6rem;margin-top:.7rem;font-size:.9rem}.route-choice select{font:inherit;color:inherit;padding:.2rem .4rem}
@media(max-width:720px){.workspace,.details{display:block}nav{display:flex;flex-wrap:wrap;gap:.5rem 1rem}nav a{display:inline-block}article img{max-height:none}.details section+section{margin-top:1rem}}
</style><main><h1>Library lending · UML views</h1><div class="workspace"><nav aria-label="Diagram kinds">''' + "".join(nav) + '</nav><div>' + "".join(articles) + '''</div></div></main><script>
const pages=Array.from(document.querySelectorAll('article'));
function selectView(){const selected=pages.find(page=>page.id===location.hash.slice(1))||pages[0];
for(const page of pages)page.hidden=page!==selected;
for(const link of document.querySelectorAll('nav a')){if(link.hash==='#'+selected.id)link.setAttribute('aria-current','page');else link.removeAttribute('aria-current');}}
addEventListener('hashchange',selectView);selectView();
for(const choice of document.querySelectorAll('.route-choice select')){
  choice.addEventListener('change',()=>{
    const article=choice.closest('article');
    article.querySelector('img').setAttribute('src',choice.value+'/diagram.svg');
    for(const link of article.querySelectorAll('a')){
      const file=link.getAttribute('href').split('/').pop();
      link.setAttribute('href',choice.value+'/'+file);
    }
  });
}
</script></html>'''
    (directory / "index.html").write_text(html, encoding="utf-8")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sources", type=Path)
    p.add_argument("output", type=Path)
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=a.output.parent) as scratch:
        directory = Path(scratch)
        styles = {}
        for kind in VIEWS:
            source = a.sources / source_name(kind)
            render(source, directory / kind)
            if kind in ROUTE_EXAMPLES:
                styles[kind] = style_variants(source, directory / kind, ROUTE_EXAMPLES[kind][0])
        gallery(directory, styles)
        overview(directory)
        # Replace only files owned by this generated gallery.
        for src in directory.rglob("*"):
            if src.is_file():
                dst = a.output / src.relative_to(directory)
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(src, dst)
    print("RXDIAGRAM_UML_GALLERY_OK")


if __name__ == "__main__":
    main()
