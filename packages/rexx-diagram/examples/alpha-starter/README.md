# Astronomy Shop in Codex

Open this **Shop** folder as a project in Codex. Keep it beside the package's
`bin` and `libexec` directories. The included skill uses the local diagram
tool to read the editable view and its two model files.

Try asking:

> Draw the four-box Checkout at 640 pixels. Who publishes a completed order,
> where does it go, and which branch handles prices? Inspect the connectors
> and show me the PNG.

The view is [checkout-paths.diagram](checkout-paths.diagram). The
[Checkout model](checkout-paths.model) adds the pricing branch to the
[shared Shop model](shop.model). Change a label in a copy and ask Codex to
draw it again to see the same model under a new description.

The [revised view](checkout-paths-revised.diagram) uses the same objects and
relationships. Draw it in another directory to see how a separate south port
for prices and a horizontal route to Kafka change the caption placement.
