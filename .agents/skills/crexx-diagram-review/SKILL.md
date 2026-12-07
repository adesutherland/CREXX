---
name: crexx-diagram-review
description: Choose a cREXX UML view from a reader's purpose, select the relationships that deserve visual priority, and review or improve the rendered diagram using the local crexx-diagram tools.
---

Start from the decision the reader must make. Recover it from the request, audience, documentation context, existing diagram and any source comments. Honour an explicitly requested notation. When the notation is open, run `crexx-diagram brief --purpose "…"` and compare the plausible views using their distinguishing questions. A class definition, a runtime snapshot and an account of a call can describe the same library loan. Pick the view whose marks express the needed evidence. Ask a focused question only if plausible interpretations would materially change the choice and the available context cannot resolve them.

For an existing drawing, supply its native geometry to `brief --geometry FILE`. A UML source can supply its kind, purpose and audience through `--source FILE`. Use the selected view's reading questions, adapting them to the actual participants, states or relationships. Read the unannotated rendering at its intended size first. Then use stable IDs and a crop to verify what the reader would have to trace.

Use `inspect --edge ID` for one routed transfer and `inspect --span ID` for one authored relationship, message or timed segment. The two-owner `--path` selector includes competing routes between those owners.

Choose the priority path yourself. Consider which event, actor, object or failure the reader cares about and which nearby route could be confused with it. An incident investigator and a fulfilment auditor may prioritise different inputs to the very same ledger. Compare one plausible competing route before choosing. Route length alone does not establish importance.

For a routed graph, write an `improve` task with an `intent` containing `purpose`, `rationale` and `priority_path` (an ordered list of edge IDs). Include `kind` and `audience` when known. Select an objective on that path, and give other important routes explicit growth allowances if appropriate. The tool validates the IDs and retains the explanation in the decision. For lifelines, timed states, native spans and other marks, use their notation-specific questions, paired renders and measured display evidence. Use geometry edits only where they preserve the meaning of the notation, especially elapsed time or message order.

Read the selected version again and check a secondary question. Keep the original when the edit does not help the stated purpose. The [package guide](../../../packages/rexx-diagram/README.md) gives the build target, command examples and coverage of each notation.
