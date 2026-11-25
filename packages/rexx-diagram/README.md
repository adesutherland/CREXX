# cREXX diagram generator

**Status: setup only.** This directory and README are the first increment.
There is no diagram implementation, runnable example or new dependency yet.
This README is the initial authoritative scope and plan; all product acceptance
criteria remain open. The current increment creates documentation only.

## Intended outcome

Build a reusable cREXX library for 2D diagrams, with examples that use the same
public library as other consumers. PlantUML and Mermaid are useful reference
points: people describe connected objects, and the library produces a readable
diagram without requiring every position and connector bend to be specified.
Rexx authors must be able to add shapes and diagram/graph formats.

Automatic positioning and connector routing must work alongside absolute and
relative anchors, nested child objects and deliberate manual adjustments.
The intended workflow is **describe → render → see → nudge, anchor or adjust
forces → render again**. Humans and LLMs should be able to improve a diagram
without losing its content, identities or earlier constraints.

The quality goal is better-looking diagrams than Mermaid on an agreed
representative corpus. This requires visual comparison and Adrian's judgement;
it is an open outcome, not a claim of superiority for every diagram.

## Staged approach: native C first

The first implementation stage will reuse Graphviz's native C libraries and
layout/routing algorithms, modernising the required C integration and code
while retaining upstream provenance. Assess the actual baseline and component
boundaries before deciding how much source to adopt or change. Direct library
integration is the target; running the Graphviz command line alone would not
establish the reusable engine. Graphviz documents Cgraph, gvc and pathplan as
[libraries available to C callers](https://graphviz.org/docs/library/).

Start with a small runnable C example and a bounded library integration. Establish
explicit per-instance ownership, geometry results, diagnostics and cleanup before
adding the Rexx library and its example. The C engine supplies layout/routing;
Rexx owns extensible diagram authoring and shape definitions.

Engine capabilities require investigation rather than a universal-layout
assumption. Graphviz offers [different layout families](https://graphviz.org/docs/layouts/),
including layered directed `dot`, spring-based `neato` and force-directed `fdp`.
Its [`pin` attribute](https://graphviz.org/docs/attrs/pin/) applies to `neato` and
`fdp`; coordinate transformations and overlap removal can affect positions.
The documented [orthogonal routing limitation](https://graphviz.org/docs/attrs/splines/)
includes ports and edge labels in `dot`. These are inputs to engine selection,
capability reporting and any required adaptation, not accepted product behavior.

Graphviz's [current license information](https://graphviz.org/license/) identifies
the Eclipse Public License. Audit the exact selected source and dependencies,
retain their notices, and record the resulting obligations before adoption.

## Model and ownership boundaries

- **Authoring:** retain a structured diagram model with stable identities for
  objects, connectors, children and ports. Diagram formats translate domain
  meaning into this model; they do not each implement a layout algorithm.
- **Geometry and drawing:** separate graph/constraint processing and computed
  geometry from shape drawing. Shape extensions must expose the measurements,
  bounds and connection geometry that layout/routing need. Rendering consumes
  the resolved geometry and styles.
- **Constraints:** distinguish hard anchors from soft preferences, nudges and
  forces. A hard anchor must be honoured or produce a clear conflict/unsupported
  diagnostic. Document each selected engine's supported constraints and behavior
  for incompatible constraints; no silent weakening.
- **Containment:** define absolute and parent-relative coordinate spaces,
  child transforms, bounds and connector ports explicitly. Decide how child
  containment, sizing and connections across container boundaries interact.
- **Iteration:** return a viewable render artifact and corresponding geometry
  with stable IDs. A human or LLM can inspect the result, edit the structured
  model and rerender predictably. Document determinism, engine settings and
  seed behavior; do not require an owning LLM service or GUI.

This package owns diagram graphs, constraints, layout and artifact generation.
Future interactive UI integration consumes its results through the existing
[shared scene direction](../../lib/ui/README.md#proposed-gtk-terminal-browser-and-2d-architecture)
and [UIX-D08 scene owner](../../lib/ui/PLAN.md). That separate plan owns scene
geometry, transforms, picking, sessions and host projections; this package
must not duplicate those owners. Conversion into the UI's planned fixed-point
world coordinates will need an explicit boundary. The diagram engine's native
numeric representation remains undecided, and UI delivery is not a prerequisite
for generating diagrams.

## Decisions to record before implementation

- Select the Graphviz baseline, required libraries/algorithms and build
  integration. Assess dependencies and source boundaries, then decide external
  linking, vendoring, extraction or maintained changes; no complete fork is
  presumed. Record provenance and licensing, including first-party file policy.
- Define the C ownership/error/geometry contract and later cREXX binding boundary.
  Set instance isolation and lifecycle rules, including failed construction,
  partial layout and repeated use. The public API/ABI is not fixed here.
- Define model persistence and diagram-format extension contracts, geometry
  units, coordinate transforms, limits and numeric tolerances. Select artifact
  formats and the exact supported constraint/routing combinations.
- Select the initial implementation platform and, before delivery, the supported
  platform matrix, build/install packaging and dependency policy. No version or
  platform support promise is made by this setup.
- Agree the representative comparison corpus, Mermaid baseline, readability
  checks and visual acceptance method before judging diagram quality.

Record these decisions in this README as the plan develops. They are work to
complete before the relevant implementation, not additional setup deliverables.

## Proposed future layout

Only this README exists in the initial increment. The following directories
are proposed responsibilities, not files or dependencies already supplied:

```text
packages/rexx-diagram/
  README.md          scope, contracts, decisions and current plan
  native/            C engine integration and native public boundary
  rexx/              reusable authoring, shapes and format extensions
  examples/c/        first small native library consumer
  examples/rexx/     later cREXX library consumer and iteration example
  tests/             maintained fixtures, expected geometry and readability checks
```

## Acceptance criteria

IDs are stable. **Done** applies only to the setup; **Open** requires the stated
verification before the corresponding outcome can be claimed.

| ID | Status | Outcome and verification |
| --- | --- | --- |
| AC01 | Done | Create the subproject directory and this single setup plan. Review the file and changed paths: README only, no implementation or dependency changes. |
| AC02 | Open | Select and document the native baseline, components, provenance, build approach and contracts above. Verify against the chosen upstream source and a reviewed integration design. |
| AC03 | Open | A small C example calls the reusable native library and produces layout/routing geometry and a renderable result. Focused checks cover independent instances, repeated use, invalid input, diagnostics and cleanup after success/failure. |
| AC04 | Open | Automatic positioning and connector routing work with absolute anchors, relative anchors, nudges and adjustable forces. Maintained fixtures check these features, conflicts, explicit refusal of unsupported engine combinations and rerouting after edits against independent expected constraints. |
| AC05 | Open | Child objects, container coordinates, bounds and ports remain coherent through layout and edits. Fixtures check nesting, parent movement, boundary connections and invalid containment. |
| AC06 | Open | Render artifacts and geometry retain stable model identities through the inspect/edit/rerender loop. A human and a vision-capable LLM each inspect rendered output, make ID-based structured adjustments and rerender. Check deterministic edits and documented repeatability without an embedded LLM service or required GUI. |
| AC07 | Open | A reusable cREXX library and example expose the workflow. Independent Rexx-defined shape and diagram-format extensions work without changing the C layout algorithm. Exercise the example through the owning cREXX toolchain. |
| AC08 | Open | Same-content comparisons with Mermaid on the agreed corpus meet objective readability checks and Adrian's visual acceptance. Check label legibility, unintended overlaps, crossings, connector ambiguity and spacing; record remaining limits without a blanket superiority claim. |
| AC09 | Open | Build/install instructions and the example work on the selected supported platforms, with dependency/license obligations and capability limits documented. Verify clean consumer use and the focused lifecycle/memory checks warranted by the native integration. |

## Implementation steps

1. **STEP01 — Done: setup.** Establish this directory and plan (AC01).
   No prerequisite; no product implementation in this increment.
2. **STEP02 — Open: assess and decide.** Depends on STEP01. Inspect the selected
   Graphviz baseline, algorithms, component/build boundaries and provenance;
   record the contracts and decisions needed for the first C increment (AC02).
3. **STEP03 — Open: prove the C boundary.** Depends on STEP02. Implement a small
   reusable native integration and runnable C example, with geometry,
   diagnostics, per-instance ownership and focused lifecycle checks (AC03).
4. **STEP04 — Open: support controlled layout and iteration.** Depends on STEP03.
   Add the agreed constraints, child/port behavior, artifact/geometry mapping
   and structured adjustment loop in bounded increments (AC04–AC06).
5. **STEP05 — Open: deliver Rexx authoring.** Depends on the relevant STEP04
   contracts and STEP03 C boundary. Add the reusable library, extensible shapes
   and formats, and a cREXX example using the public interface (AC07).
6. **STEP06 — Open: qualify the diagram outcome.** Depends on STEP04–STEP05.
   Complete the agreed visual corpus comparison and supported delivery checks;
   document capability limits and unresolved outcomes (AC08–AC09).

Each implementation increment selects small checks for its changed mechanism.
Broader product integration and visual acceptance belong to STEP06; this plan
does not commission whole-repository QA. Release and publication are outside
the current authorization.
