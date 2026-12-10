"""Write a resolved shared graph as an editable Visio drawing."""

from pathlib import Path
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET
from zipfile import ZIP_DEFLATED, ZipFile

from diagram_export import check_output
from diagram_miro import scene_from_drawing


VISIO = "http://schemas.microsoft.com/office/visio/2012/main"
VISIO_REL = "http://schemas.microsoft.com/visio/2010/relationships/"
PACKAGE = "http://schemas.openxmlformats.org/package/2006/"
OFFICE_REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
EXTENDED_PROPERTIES = "http://schemas.openxmlformats.org/officeDocument/2006/extended-properties"
CORE_PROPERTIES = PACKAGE + "metadata/core-properties"
VISIO_MIME = "application/vnd.ms-visio."
NO_STYLE = {"LineStyle": "0", "FillStyle": "0", "TextStyle": "0"}
RECTANGLE = "Rectangle"
CONNECTOR = "Dynamic connector"


def visio_part(tag):
    return ET.Element(tag, {"xmlns": VISIO, "xmlns:r": OFFICE_REL, "xml:space": "preserve"})


def relationships(*references):
    root = ET.Element("Relationships", {"xmlns": PACKAGE + "relationships"})
    for index, (kind, target) in enumerate(references, 1):
        ET.SubElement(root, "Relationship", Id=f"rId{index}", Type=kind, Target=target)
    return root


def cell(parent, name, value, formula=None):
    element = ET.SubElement(parent, "Cell", N=name, V=format(value, ".17g") if isinstance(value, float) else str(value))
    if formula is not None:
        element.set("F", formula)


def cells(parent, **values):
    for name, value in values.items():
        cell(parent, name, value)


def geometry(shape, points, *, filled):
    section = ET.SubElement(shape, "Section", N="Geometry", IX="0")
    cells(section, NoFill=int(not filled), NoLine=0)
    for index, (x, y) in enumerate(points, 1):
        command = "MoveTo" if index == 1 else "LineTo"
        row = ET.SubElement(section, "Row", T=("Rel" if filled else "") + command, IX=str(index))
        cells(row, X=x, Y=y)


def label(shape, content):
    if content:
        character = ET.SubElement(ET.SubElement(shape, "Section", N="Character"), "Row", IX="0")
        cells(character, Font="Arial", Color="#0F172A", Size=12 / 72)
        paragraph = ET.SubElement(ET.SubElement(shape, "Section", N="Paragraph"), "Row", IX="0")
        cells(paragraph, HorzAlign=1)
        text = ET.SubElement(shape, "Text")
        ET.SubElement(text, "cp", IX="0")
        ET.SubElement(text, "pp", IX="0").tail = content


def rectangle(shapes, sheet, node, position, width, height, ports, *, master=False):
    shape = ET.SubElement(shapes, "Shape", ID=str(sheet), NameU=f"{RECTANGLE}.{sheet}", Name=node["id"],
                          Type="Shape", **NO_STYLE)
    if not master:
        shape.set("Master", "1")
    cells(shape, PinX=position[0], PinY=position[1], Width=width, Height=height,
          FillForegnd="#EFF6FF", FillPattern=1, LineColor="#2563EB", LineWeight=1 / 72, LinePattern=1,
          VerticalAlign=1, ObjType=1, Angle=0)
    cell(shape, "LocPinX", width / 2, "Width*0.5")
    cell(shape, "LocPinY", height / 2, "Height*0.5")
    geometry(shape, ((0, 0), (1, 0), (1, 1), (0, 1), (0, 0)), filled=True)
    if ports:
        connections = ET.SubElement(shape, "Section", N="Connection")
        for (x, y), index in ports.items():
            row = ET.SubElement(connections, "Row", IX=str(index))
            cell(row, "X", x * width, f"Width*{x}")
            cell(row, "Y", (1 - y) * height, f"Height*{1 - y}")
            cells(row, DirX=(x == 1) - (x == 0), DirY=(y == 0) - (y == 1), Type=0)
    label(shape, node["label"])


def connector_shape(shapes, sheet, identifier, start, end, straight, *, master=False):
    shape = ET.SubElement(shapes, "Shape", ID=str(sheet), NameU=f"{CONNECTOR}.{sheet}", Name=identifier,
                          Type="Shape", **NO_STYLE)
    if not master:
        shape.set("Master", "2")
    x, y = start
    xx, yy = end
    pin_x, pin_y = (x + xx) / 2, (y + yy) / 2
    width, height = max(abs(xx - x), 0.01), max(abs(yy - y), 0.01)
    for axis, pin, size, dimension in (("X", pin_x, width, "Width"), ("Y", pin_y, height, "Height")):
        cell(shape, "Pin" + axis, pin, f"GUARD((Begin{axis}+End{axis})/2)")
        cell(shape, dimension, size, f"GUARD(MAX(ABS(End{axis}-Begin{axis}),0.01))")
        cell(shape, "LocPin" + axis, size / 2, f"GUARD({dimension}*0.5)")
    cells(shape, Angle=0, ObjType=2, GlueType=2, ShapeRouteStyle=2 if straight else 1,
          FillPattern=0, LinePattern=1, LineColor="#475569", LineWeight=1.5 / 72,
          BeginArrow=0, EndArrow=4, EndArrowSize=2, VerticalAlign=1)
    cell(shape, "TxtPinX", width / 2, "Width*0.5")
    cell(shape, "TxtPinY", height / 2, "Height*0.5")
    cells(shape, TxtWidth=3, TxtHeight=0.22, TxtLocPinX=1.5, TxtLocPinY=0.11)
    return shape, (pin_x - width / 2, pin_y - height / 2)


def glue(shape, connects, prefix, part, target, port, point):
    name = f"Connections.X{port + 1}"
    x, y = point
    sheet = f"Sheet.{target}!"
    formula = f"PAR(PNT({sheet}{name},{sheet}Connections.Y{port + 1}))"
    cell(shape, prefix + "X", x, formula)
    cell(shape, prefix + "Y", y, formula)
    cell(shape, {"Begin": "BegTrigger", "End": "EndTrigger"}[prefix], 2, f"_XFTRIGGER({sheet}EventXFMod)")
    ET.SubElement(connects, "Connect", FromSheet=shape.get("ID"), FromCell=prefix + "X", FromPart=str(part),
                  ToSheet=str(target), ToCell=name, ToPart=str(100 + port))


def drawing_page(scene, left, bottom, scale, margin):
    page = visio_part("PageContents")
    shapes, connects = ET.SubElement(page, "Shapes"), ET.SubElement(page, "Connects")
    nodes = {node["id"]: node for node in scene["nodes"]}
    sheets = {identifier: index for index, identifier in enumerate(nodes, 1)}
    ports = {identifier: {} for identifier in nodes}

    def position(x, y):
        return (x - left) / scale + margin, (bottom - y) / scale + margin

    def endpoint(node_id, anchor):
        node = nodes[node_id]
        x, y = anchor["x"], anchor["y"]
        entries = ports[node_id]
        port = entries.setdefault((x, y), len(entries))
        point = position(node["x"] + (x - 0.5) * node["width"], node["y"] + (y - 0.5) * node["height"])
        return sheets[node_id], port, point

    ends = [(endpoint(edge["source"], edge["start"]), endpoint(edge["target"], edge["end"])) for edge in scene["edges"]]
    for identifier, node in nodes.items():
        rectangle(shapes, sheets[identifier], node, position(node["x"], node["y"]),
                  node["width"] / scale, node["height"] / scale, ports[identifier])
    for sheet, (edge, (start, end)) in enumerate(zip(scene["edges"], ends), len(nodes) + 1):
        x, y = start[2]
        xx, yy = end[2]
        straight = edge["shape"] == "straight"
        shape, (origin_x, origin_y) = connector_shape(shapes, sheet, edge["id"], start[2], end[2], straight)
        glue(shape, connects, "Begin", 9, *start)
        glue(shape, connects, "End", 12, *end)
        points = [(x, y), (xx, yy)]
        if not straight and x != xx and y != yy:
            corner = ((x + xx) / 2, (y + yy) / 2)
            if edge["start"]["x"] in (0, 1):
                points[1:1] = [(corner[0], y), (corner[0], yy)]
            else:
                points[1:1] = [(x, corner[1]), (xx, corner[1])]
        geometry(shape, ((px - origin_x, py - origin_y) for px, py in points), filled=False)
        label(shape, edge["label"])
    return page


def page_sheet(parent, width, height):
    cells(ET.SubElement(parent, "PageSheet", NO_STYLE), PageWidth=width, PageHeight=height,
          PageScale=1, DrawingScale=1)


def document_parts(view, width, height):
    document = visio_part("VisioDocument")
    ET.SubElement(document, "DocumentSettings", TopPage="0", DefaultLineStyle="0",
                  DefaultFillStyle="0", DefaultTextStyle="0")
    ET.SubElement(ET.SubElement(document, "FaceNames"), "FaceName", NameU="Arial")
    styles = ET.SubElement(document, "StyleSheets")
    style = ET.SubElement(styles, "StyleSheet", ID="0", NameU="No Style", Name="No Style")
    cells(style, EnableLineProps=1, EnableFillProps=1, EnableTextProps=1)
    ET.SubElement(document, "DocumentSheet", NameU="TheDoc", **NO_STYLE)

    windows = visio_part("Windows")
    ET.SubElement(windows, "Window", ID="0", WindowType="Drawing", ContainerType="Page", Page="0",
                  ViewScale="1", ViewCenterX=str(width / 2), ViewCenterY=str(height / 2))
    core = ET.Element("cp:coreProperties", {"xmlns:cp": CORE_PROPERTIES, "xmlns:dc": "http://purl.org/dc/elements/1.1/"})
    ET.SubElement(core, "dc:title").text = view
    app = ET.Element("Properties", {"xmlns": EXTENDED_PROPERTIES})
    ET.SubElement(app, "Application").text = "cREXX"
    return {"visio/document.xml": (document, VISIO_MIME + "drawing.main+xml"),
            "visio/windows.xml": (windows, VISIO_MIME + "windows+xml"),
            "docProps/core.xml": (core, "application/vnd.openxmlformats-package.core-properties+xml"),
            "docProps/app.xml": (app, "application/vnd.openxmlformats-officedocument.extended-properties+xml")}


def package_parts(scene):
    nodes = scene["nodes"]
    scale, margin = scene["pointsToDp"] * 72, 0.25
    left = min(node["x"] - node["width"] / 2 for node in nodes)
    right = max(node["x"] + node["width"] / 2 for node in nodes)
    top = min(node["y"] - node["height"] / 2 for node in nodes)
    bottom = max(node["y"] + node["height"] / 2 for node in nodes)
    width, height = (right - left) / scale + 2 * margin, (bottom - top) / scale + 2 * margin
    pages = visio_part("Pages")
    page_ref = ET.SubElement(pages, "Page", ID="0", NameU=scene["view"], Name=scene["view"])
    page_sheet(page_ref, width, height)
    ET.SubElement(page_ref, "Rel", {"r:id": "rId1"})

    masters = visio_part("Masters")
    for index, name in enumerate((RECTANGLE, CONNECTOR), 1):
        master = ET.SubElement(masters, "Master", ID=str(index), NameU=name, Name=name, MasterType="0")
        page_sheet(master, 3, 3)
        ET.SubElement(master, "Rel", {"r:id": f"rId{index}"})
    rectangle_master = visio_part("MasterContents")
    rectangle(ET.SubElement(rectangle_master, "Shapes"), 1, {"id": RECTANGLE, "label": ""},
              (1, 1), 1, 0.5, {}, master=True)
    connector_master = visio_part("MasterContents")
    shape, _ = connector_shape(ET.SubElement(connector_master, "Shapes"), 1, CONNECTOR, (0, 0), (1, 1), True, master=True)
    cells(shape, BeginX=0, BeginY=0, EndX=1, EndY=1)
    geometry(shape, ((0, 0), (1, 1)), filled=False)

    parts = {
        **document_parts(scene["view"], width, height),
        "visio/pages/pages.xml": (pages, VISIO_MIME + "pages+xml"),
        "visio/pages/page1.xml": (drawing_page(scene, left, bottom, scale, margin), VISIO_MIME + "page+xml"),
        "visio/masters/masters.xml": (masters, VISIO_MIME + "masters+xml"),
        "visio/masters/master1.xml": (rectangle_master, VISIO_MIME + "master+xml"),
        "visio/masters/master2.xml": (connector_master, VISIO_MIME + "master+xml"),
    }
    types = ET.Element("Types", {"xmlns": PACKAGE + "content-types"})
    ET.SubElement(types, "Default", Extension="rels", ContentType="application/vnd.openxmlformats-package.relationships+xml")
    ET.SubElement(types, "Default", Extension="xml", ContentType="application/xml")
    for path, (_, content_type) in parts.items():
        ET.SubElement(types, "Override", PartName="/" + path, ContentType=content_type)
    master_rels = ((VISIO_REL + "master", "master1.xml"), (VISIO_REL + "master", "master2.xml"))
    return {
        "[Content_Types].xml": types,
        "_rels/.rels": relationships((VISIO_REL + "document", "visio/document.xml"),
                                     (PACKAGE + "relationships/metadata/core-properties", "docProps/core.xml"),
                                     (OFFICE_REL + "/extended-properties", "docProps/app.xml")),
        "visio/_rels/document.xml.rels": relationships((VISIO_REL + "pages", "pages/pages.xml"),
                                                        (VISIO_REL + "masters", "masters/masters.xml"),
                                                        (VISIO_REL + "windows", "windows.xml")),
        "visio/pages/_rels/pages.xml.rels": relationships((VISIO_REL + "page", "page1.xml")),
        "visio/pages/_rels/page1.xml.rels": relationships(*((kind, "../masters/" + name) for kind, name in master_rels)),
        "visio/masters/_rels/masters.xml.rels": relationships(*master_rels),
        **{path: content for path, (content, _) in parts.items()},
    }


def export(drawing, output):
    check_output(drawing.resolve(), output, ".vsdx")
    scene = scene_from_drawing(drawing)
    parts = package_parts(scene)
    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".diagram-vsdx-", dir=output.parent) as scratch:
        target = Path(scratch) / output.name
        with ZipFile(target, "w", ZIP_DEFLATED) as package:
            for name, element in parts.items():
                package.writestr(name, ET.tostring(element, encoding="utf-8", xml_declaration=True))
        target.replace(output)
    return {"format": "vsdx", "output": str(output), "view": scene["view"], "revision": scene["revision"],
            "nodes": len(scene["nodes"]), "edges": len(scene["edges"])}
