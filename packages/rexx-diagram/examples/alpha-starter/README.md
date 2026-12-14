# Astronomy Shop in Codex

Open **Shop** in Codex. The included skill uses the installed diagram
command to read the editable view and its two model files.

Try asking:

> Draw checkout-paths-revised.diagram at 640 pixels. Who publishes a completed order,
> where does it go, and which branch handles prices? Inspect the connectors
> and show me the PNG.

Start with the [revised view](checkout-paths-revised.diagram). The
[Checkout model](checkout-paths.model) adds the pricing branch to the
[shared Shop model](shop.model). Change a label in a copy and ask Codex to
draw it again to see the same model under a new description.

Then draw the [original](checkout-paths.diagram) into another directory.
Use the [review exercise](alpha-assess.md) to explain why a separate south
port for prices and a horizontal route to Kafka help a reader.
