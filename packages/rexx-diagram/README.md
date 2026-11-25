# cREXX diagram generator

**Status: design proposal; no implementation or dependency added.** This README
is the single scope and plan for the subproject. Setup is complete; the source
assessment and proposed design below do not close product acceptance or select
a final API, dependency configuration or delivery platform. No runnable example
exists yet. This increment changes documentation only.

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

The first implementation stage targets direct reuse of Graphviz's native C
libraries and algorithms, with a small runnable C example before the Rexx
library/example. The recommended starting point is external library integration,
then focused modernization where required. Preserve provenance; a complete fork,
source extraction and a command-line wrapper are not the proposed foundation.

The source assessment covers upstream tags 15.0.0 and
[16.1.2](https://gitlab.com/graphviz/graphviz/-/releases/16.1.2). The latter is a
candidate baseline, not a selected dependency version. Use the actual chosen
headers and source rather than assuming the older library manuals describe the
current API. Pin the evaluated source/build configuration when implementing.

### Graphviz reuse assessment

| Component | Proposed use and boundary |
| --- | --- |
| [Cgraph](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/cgraph/cgraph.h) / [CDT](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/cdt/cdt.h) | Private attributed graph and container machinery; do not expose their objects as the diagram model or public ABI. |
| [GVC](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/gvc/gvc.h) | Context, plugin orchestration, layout and rendering. Public operations include `gvLayout`, `gvRenderData` and explicit layout/render/context cleanup. |
| [`dot`](https://graphviz.org/docs/layouts/dot/) | Initial layered placement for directed diagrams, with ranks/order/clusters; not a general exact XY anchor solver. |
| [`neato`](https://graphviz.org/docs/layouts/neato/) | Stress-based free layout and documented pins; useful first interactive-placement candidate. Keep initial positions distinct from desired-position constraints. |
| [`fdp`](https://graphviz.org/docs/layouts/fdp/) / [`sfdp`](https://graphviz.org/docs/layouts/sfdp/) | Secondary force-layout candidates; `fdp` supports clustered undirected graphs, while `sfdp` targets larger graphs. Do not infer equivalent anchor support. |
| [Pack](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/pack/pack.h) | Optional component packing after placement, restricted to movable components. It depends on common Graphviz geometry records and is not a general constraint solver. |
| [Pathplan](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/pathplan/pathplan.h) | Polygon-constrained shortest paths and spline fitting (`Pshortestpath`, `Proutespline`); useful primitives, not a complete port-aware orthogonal router. |

`neato` supports stress majorization and other optimization modes. Its
[experimental `ipsep` mode](https://graphviz.org/docs/attrs/mode/) adds separation
constraints; that does not prove arbitrary relative anchors or containment.
The [`pin` contract](https://graphviz.org/docs/attrs/pin/) is limited to `neato`
and `fdp`. In `neato`, `notranslate=true` avoids origin translation, but overlap
removal and aspect changes can still move coordinates. Validate final pins.

Route-only operation is available through `gvLayout(..., "nop2")` in the
[layout plugin](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/plugin/neato_layout/gvlayout_neato_layout.c).
In [`init_nop`](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/neatogen/neatoinit.c),
`Nop==2` retains supplied node positions and computes missing edge splines;
the optional `adjustNodes` branch is for `Nop==1`. Translation/aspect handling
still needs explicit control. Clear obsolete edge positions before rerouting.
Normal [`pos`](https://graphviz.org/docs/attrs/pos/) input defaults to inches;
no-op input and output use points. These conversions belong in the adapter.

Graphviz's [`splines=ortho`](https://graphviz.org/docs/attrs/splines/) does not
handle ports, or edge labels in `dot`. This is an engine limitation to overcome
or diagnose explicitly, not the full product routing contract.

### Native integration and modernization targets

The [tagged Cgraph error implementation](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/cgraph/agerror.c)
has global error state and an `agseterrf` callback without caller data.
The no-op plugin writes global `Nop`; [common globals](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/common/globals.h)
also include input scaling and algorithm state. Separate `GVC_t` handles alone
do not establish reentrancy or safe simultaneous instances.

Initially serialize this package's Graphviz entry points process-wide. Capture
ID-associated diagnostics through a scoped backend handler under that lock,
restore the previous handler, and keep cleanup inside the same protected scope.
Coexistence with other Graphviz callers needs a compatible serialization policy.
No cancellation, nested-entry or concurrency guarantee is proposed yet.

Pathplan's [shortest-path output](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/pathplan/shortest.c)
and [spline output](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/pathplan/route.c)
use static reusable storage. Copy results before another call or cleanup.
Possible modernization moves remaining scratch/error state into explicit
contexts and gives results unambiguous ownership. These are source-informed
targets, not reproduced failures or a mandate to rewrite every component.

Graphviz has a C API, but optional features can add C++ dependencies:
[VPSC](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/vpsc/CMakeLists.txt)
uses C++ for `ipsepcola`; the [orthogonal implementation](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/ortho/CMakeLists.txt)
is C. Audit the selected dependency closure. Graphviz's
[EPL licensing](https://graphviz.org/license/), source notices and third-party
obligations remain part of that selection; retain upstream provenance.

## Proposed C library boundary

This is a design recommendation, not a fixed API/ABI or approved header.
Use opaque context, document and result owners. Submit copied bulk plain-data
records with stable application IDs; backend pointers never escape. Conceptual
operations cover model editing, capability inspection, layout/rerouting,
snapshot access and destruction. Do not invent public signatures yet.

The model needs node parent/size/obstacle geometry, port identity and connection
geometry, edges and measured label extents. Diagnostics identify the relevant
objects, ports and constraints. Engine capabilities must describe combinations
of layout, pins, containment, labels and routing, with explicit refusal when a
selected combination is unsupported.

Rexx later owns diagram languages and extensible shape definitions. It supplies
measured geometry to C; shape drawing consumes resolved geometry above the
solver. Do not enter Rexx callbacks from inside placement/routing algorithms.
Diagram formats share this model and geometry engine rather than duplicating
algorithms. Exact extension syntax and persistence grammar remain undecided.

### Geometry and pipeline

Proposed canonical geometry uses double logical points (1/72 inch), a fixed
origin, x right and y down. This is a proposal requiring a range, tolerance and
non-finite-value policy. The adapter translates Graphviz centers, y-up geometry
and inches/points. Never rebase semantic pins to a changing bounding box.

The proposed pipeline is:

```text
validate model -> initial placement -> hard constraints / soft refinement
  -> shape/node-label geometry -> provisional routes -> connector-label placement
  -> bounded reservation/reroute pass -> validate -> owned snapshot
```

Connector labels can depend on provisional routes. Reserve their geometry,
reroute if those obstacles require it, and bound this resolution pass; report
unresolved collisions instead of iterating indefinitely. Freeze position/size
adjustments before final routing. Routing uses final shape obstacles, ports and
reserved label regions; moving objects afterward invalidates affected routes.
Output needs node/child bounds, port positions, connector geometry, labels and
stable IDs, separate from drawing instructions.

Use a fresh private backend graph per computation where practical. Extract and
copy the result before `gvFreeLayout`, graph closure and `gvFreeContext`; free
render buffers with `gvFreeRenderData`. Failed validation, layout or routing
must leave the previous valid result available and release partial work.

Geometry extraction must use a reviewed, version-pinned private adapter through
the selected headers or renderer/API output contract. Internal `ND_coord` and
`ED_spl` access must not become our public ABI. Graphviz SVG/JSON can aid the
first example; its output schema is not the permanent diagram object model.
An optional xdot parser would supply drawing primitives, not own layout truth.

### Hard constraints, preferences and containment

The required full model includes hard absolute/per-axis pins, parent-relative
offsets, alignments, minimum separation and containment. Soft desired positions,
preferred edge lengths and movement costs guide refinement without overriding
hard requirements. A manual exact nudge of resolved geometry differs from a
soft desired position or adjustable force.

Independent postcondition checks must verify hard requests after placement,
packing, transforms and routing. Return conflicting/unsatisfied IDs, or refuse
unsupported combinations; a very large weight is not an exact pin. General
relative constraints may require solver adaptation beyond a Graphviz wrapper.
These remain required outcomes, not optional features lost at engine selection.

Define parent-relative and world coordinate spaces, child transforms, container
padding/sizing and bounds. Define ports on children and containers, connections
across boundaries, and which obstacles/routes belong to each space. Parent moves
must preserve required child offsets while allowing valid connector rerouting.

### UI and inspection boundary

Return a viewable artifact and matching geometry with stable IDs. A human or
vision-capable LLM sees the rendered output, edits the structured model by ID
and rerenders. Document repeatability, seed and engine/configuration behavior;
the library does not own an LLM service or require a GUI.

This package owns diagram graphs, constraints, layout and artifact generation.
Future interactive UI consumes its results through the existing
[shared scene direction](../../lib/ui/README.md#proposed-gtk-terminal-browser-and-2d-architecture)
and [UIX-D08 scene owner](../../lib/ui/PLAN.md). Preserve those owners for scene
geometry/transforms/picking, sessions and host projection. Conversion to the
UI's planned fixed-point world coordinates needs an explicit later boundary;
UI delivery is not a prerequisite for generating diagrams.

## Stronger alternatives and recommended evaluation

These are feature-fit assessments, not measured quality or performance results.

| Candidate | Strength and proposed role | Cost or limitation |
| --- | --- | --- |
| [libcola](https://www.adaptagrams.org/documentation/libcola.html) / [VPSC](https://www.adaptagrams.org/documentation/libvpsc.html) | Constrained stress layout and displacement subject to separation constraints; evaluate for richer relative/soft control. | C++, LGPL-2.1-or-later source; exact hard-anchor behavior needs adaptation/proof. |
| [libavoid](https://www.adaptagrams.org/documentation/libavoid.html) | Object-avoiding orthogonal/polyline routing, with moved shapes and incremental route transactions; strong candidate after final placement. | C++, LGPL-2.1-or-later; does not position graph objects or automatically solve label placement/reservation. |
| [ELK Layered](https://eclipse.dev/elk/reference/algorithms/org-eclipse-elk-layered.html) | Rich ports, labels, compound graphs and cross-hierarchy edges; useful comparator or optional backend. | Upstream Java / [elkjs JavaScript](https://github.com/kieler/elkjs#files), EPL-2.0; not the native C foundation. Interactive ordering/layers are not arbitrary exact XY constraints. |

Adaptagrams source references below use commit
`840ebcff20dbba36ad03a2160edf7cbaf9859984`; audit actual selected headers and
license obligations before adoption. A C-facing adapter does not remove the
decision to accept a C++ dependency.

Important hard-pin caveat: libcola's
[`Lock`](https://github.com/mjwybrow/adaptagrams/blob/840ebcff20dbba36ad03a2160edf7cbaf9859984/cola/libcola/colafd.cpp#L1023)
uses a finite desired-position weight of 10000, and
[fixed alignment](https://github.com/mjwybrow/adaptagrams/blob/840ebcff20dbba36ad03a2160edf7cbaf9859984/cola/libcola/compound_constraints.h#L310)
also increases weight. Constraints can be
[dropped by priority](https://github.com/mjwybrow/adaptagrams/blob/840ebcff20dbba36ad03a2160edf7cbaf9859984/cola/libcola/cola.h#L707).
Do not advertise these alone as exact anchors. VPSC has
[pairwise equalities](https://github.com/mjwybrow/adaptagrams/blob/840ebcff20dbba36ad03a2160edf7cbaf9859984/cola/libvpsc/constraint.h#L48);
reference-anchor equalities followed by one global translation before routing
are a candidate for investigation, not a chosen or verified absolute-pin API.

Libavoid's [router interface](https://github.com/mjwybrow/adaptagrams/blob/840ebcff20dbba36ad03a2160edf7cbaf9859984/cola/libavoid/router.h#L408)
supports shape movement and transactions. Keep its routing role separate from
constraint solving and label geometry. ELK's
[interactive constraints](https://eclipse.dev/elk/blog/posts/2023/23-01-09-constraining-the-model.html)
need the same distinction between ordering and exact coordinates.

Recommend Graphviz as the initial native placement/baseline, then evaluate
constrained stress/VPSC and libavoid if their source/license choices are accepted.
Do not expand this proposal into a complete fork or JVM delivery. HOLA's
[orthogonal layout work](https://www.adaptagrams.org/documentation/namespacedialect.html)
may inform a later undirected-diagram evaluation.

Mermaid's [current layout documentation](https://mermaid.js.org/config/layouts.html)
describes ELK as bundled/default from v12. Pin the Mermaid version and layout
configuration for comparison; selecting ELK cannot itself establish superiority.

## Proposed first C example

`examples/c/layout_lab.c` would be a small consumer of the proposed public C
boundary: six service-dependency objects (`client`, `api`, `worker`, `cache`,
`db`, `audit`), stable IDs, measured boxes/labels and a few connectors.

1. Produce automatic `neato` placement with explicit settings/seed, a baseline
   SVG and ID-addressable geometry. A tiny `dot` comparison on the same data is
   optional; it is not an engine matrix.
2. Retain initial positions, set explicit absolute pins and run `neato` again
   with controlled translation/aspect/overlap behavior. Verify final pins.
   Preferred edge lengths may exercise available engine tuning; an unpinned
   `pos` is an initial condition, not a solved soft desired-position contract.
3. Manually nudge one unpinned resolved object, clear stale edge positions and
   use `nop2` to reroute. This is an exact geometry edit before routing, not
   proof of a general soft-force solver.
4. Reject contradictory absolute-pin requests with IDs, preserve the last valid
   result, and demonstrate repeated context use, independent sequential documents
   and failure cleanup.

Use spline routing first. Later extend the same example with a parent container,
child offsets/alignment, named orthogonal ports and label avoidance once the
constraint/router choices are proved. Those full outcomes remain mandatory;
the initial example alone cannot establish AC04–AC08.

Proposed transient outputs are `baseline.svg`, `refined.svg` and matching JSON
geometry; add a raster preview path for actual human/vision-LLM inspection.
Retain maintained inputs/oracles in the project, not generated run reports.
The exact library-owned geometry schema and artifact formats need decisions.

First implementation checks would cover expected pins, finite coordinates,
route endpoints/clearance, invalid references/conflicts, reuse and failure
cleanup. These are proposed focused checks, not executed results or broad QA.

## Decisions to record before implementation

- Select the Graphviz version/configuration, required plugins and dependency
  closure, build integration and initial platform. External reuse is the
  recommendation; any source adoption/change needs scope and provenance.
- Decide whether richer constraints/routing need C++ libcola/VPSC/libavoid,
  and settle their licensing/delivery implications. Confirm a genuine hard-pin
  strategy, conflict reporting and supported engine combinations before claims.
- Define opaque ownership, copied records, diagnostics, snapshot/failure rules,
  geometry extraction and serialized backend operation. The public API/ABI and
  cancellation/reentrancy guarantees remain undecided.
- Review the proposed points/origin convention; choose ranges, tolerances,
  transforms, limits, child/port/label contracts and repeatability assumptions.
  Define model persistence, artifact formats and Rexx extension grammar.
- Before delivery, select the supported platform matrix, build/install packaging,
  dependency policy and first-party license policy. No support matrix is fixed
  by this proposal.
- Agree the same-content corpus, pinned Mermaid baseline/configuration,
  readability checks and Adrian's visual acceptance method.

Record decisions here as the plan develops. The assessment informs AC02/STEP02;
both remain open until the relevant choices and reviewed contracts are complete.

## Proposed future layout

Only this README is currently supplied. The following directories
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
2. **STEP02 — Open: assess and decide.** Depends on STEP01. Use the assessment
   above to select and verify the baseline, algorithms and dependency/build
   boundaries; complete the reviewed contracts for the first C increment (AC02).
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
