# Export a resolved drawing

Draw once and reuse the drawing directory for each publication format.

```sh
crexx-diagram draw Shop/checkout-paths-revised.diagram checkout
crexx-diagram export checkout checkout.png --format png --width 640
crexx-diagram export checkout checkout.pdf --format pdf --width 640
crexx-diagram export checkout checkout.html --format canvas --width 640
```

Use a new filename with the matching extension. The width is in CSS pixels.
It defaults to the project's publication width, or 640 pixels when the project
has no preference. The three files keep the original scene's aspect ratio and
world coordinates. At 640 pixels the PDF is 480 points wide and its labels can
be selected as text. PDF and PNG use the bundled SVG renderer.

The HTML file opens offline in a browser with JavaScript and Canvas support.
Click a box, connector or chart mark, or use the keyboard to choose the mark
from the selector. The displayed ID is the same one used by the drawing's
geometry. Make changes in the diagram source and draw again to revise exports.

The export command expects the SVG and geometry from the same original draw.
Keep both artifacts with your source if you want to publish at another width.

## Inspect a detail

```sh
crexx-diagram inspect checkout --edge dispatch --crop dispatch.svg --width 640
crexx-diagram inspect checkout --node handler --crop handler.png --width 320
```

Use `--edge`, `--node` or `--span` with an ID from the drawing. A crop
shows the selection and its endpoint owners, with surrounding elements dimmed.
The command prints JSON with the original world coordinates, selection,
owner bounds and selected route or span geometry. The output can be SVG or PNG.

## Prepare an editable board app

```sh
crexx-diagram draw Shop/checkout-paths-revised.diagram checkout-board --placed
crexx-diagram miro-export checkout-board miro-app
crexx-diagram miro-file checkout-board checkout.vsdx
```

The export creates the local Miro app files and a revision-bound `scene.json`
for a plain shared graph. Each rectangle and directed connector keeps its
source ID. Connectors attach to the measured ports. Miro handles text layout
and connector routing when the app inserts the scene. Use the same placed
drawing to recreate the app for that source revision.

The VSDX file carries the same plain graph as editable Visio rectangles and
connectors. Its connections are attached to the measured ports and the
captions remain text. Use this format when you want to import a file instead
of registering the app.

Collect and download the review from the board app. The proposal command
checks the original scene and source revisions, then writes a new candidate
and reports its diff. The original view and imports stay untouched.

```sh
crexx-diagram miro-propose Shop/checkout-paths-revised.diagram checkout-board/diagram.placed review.json candidate.diagram
```

Review the candidate before applying it with `view-edit`. A proposal accepts
node moves and captions on explicitly shown items. Existing board review
issues and changed view or model source bytes block the proposal.
