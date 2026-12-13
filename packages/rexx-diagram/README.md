# cREXX diagram generator

**Working from source.** Use the [common cREXX command](#inspect-and-improve-a-drawing)
for both RXVM and RXForge. The same program, examples, inspector and project
skill are staged for both. Use `capabilities --json` to check an existing
installation before following this branch's examples. The
[offline gallery](examples/gallery.md) includes 51 cases.

**Previously published alpha on Apple Silicon.** The
[0.15.0 prerelease](https://github.com/adesutherland/CREXX/releases/tag/diagram-v0.15.0)
is for macOS 26 or later.
[Download the installer](https://github.com/adesutherland/CREXX/releases/download/diagram-v0.15.0/cREXX-Diagram-0.15.0-arm64.pkg)
and follow the [five-minute start](examples/alpha-quickstart.md). Draw a
referral, then use the Clinic example in Codex to find a route that skips
pickup confirmation. The package includes the runtime, examples and project
skills. It runs independently of cREXX-RAG and the cREXX SDK.

The [business gallery and language guide](examples/business.md) cover checkout
swimlanes, org charts, Gantt schedules, strategy templates and named ArchiMate
views. The UML gallery contains fourteen editable library-lending views. Each view
has a reader, a purpose and three questions to answer from the drawing.
The [diagram source reference](examples/authoring.md) covers Service graphs,
all UML views and how the readers work. The
[Astronomy Shop gallery](#reading-the-astronomy-shop-c4-views) follows
checkout through all seven C4 views and shows Rexx pie, bar and line charts
both standalone and embedded in a generic graph. The
[UML review guide](#choosing-and-reading-a-uml-diagram) includes the gallery
build and commands. The Stage 6 visual corpus covers
Service and the cache-miss sequence. The installed Service example runs
on macOS ARM64 and Ubuntu ARM64. AC09 is closed for the diagram component.
RXVM owns the open Linux allocator finding
[SAN-016](../../docs/SANITIZER-WORKLIST.md#san-016--vm-allocation-lookup-branches-on-undefined-slab-bytes).
Rexx can construct diagrams, choose dot/neato/a Rexx positioner through one typed
interface, compare one captured input and perform exact move/pin/reroute/reflow.
Rexx can request a weighted target for a node while preserving pins and named
above relations, then route square, rounded or flowing connectors. Owned SVG/JSON include the
drawn paths, placement provenance and routing metrics. Rexx authors can group
nodes in nested frames, connect to a named frame port, refine positions using
axis pins and weighted edge lengths, and replay edits by object ID. Authors can register
Rexx shapes, read a text diagram and render named ports with a selectable palette. This README remains the
single scope and plan. The acceptance table states the scope of the
development, visual and installation checks.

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
without losing its content, identities or earlier constraints. Beyond UML,
show responsibility transfers, management, work over calendar time, strategic
choices and enterprise dependencies in a common authoring language.

The quality goal is better-looking diagrams than Mermaid on an agreed
representative corpus. Adrian accepted the Service flowchart and the
cache-miss sequence as the first corpus and preferred the cREXX renderings
for tracing and documentation appearance in both blind comparisons.

## Roadmap for the diagram palette and shared models

### STEP16 · One cREXX application for development and distribution

The user and the agent should be able to use the same project, commands,
skills and inspector in a checkout and in the installed product. Compile and
link one Level B application with the Level L readers, model and RXPA
provider. Run the linked image with RXVM and feed the same image to RXForge.
Use cREXX for the migration. Keep platform integration thin. Preserve the
existing development checks as a separate reference until each replacement
has an independent test. Never dispatch an unsupported operation to Python.

| Step | State | Acceptance |
|---|---|---|
| 16.1 · AC72 | Done locally | One public command, command help, assets and capability manifest. Build the RXVM command with Python disabled and without requiring RXForge. Run the common acceptance suite and compare actual outputs, errors and source preservation across RXVM and RXForge on Apple Silicon. |
| 16.2 · AC73 | Done locally | Port notation entry points including ArchiMate, objects and embedded charts. Retain model queries, placement edits and replay with checked identities and diagnostics. |
| 16.3 · AC74 | In progress | Port rendered measurements, profiles, connector and aesthetic checks, including typography, colour, alignments and spacing. Compare positive, negative and incomplete cases at the same width. Expose evidence through the common inspector. |
| 16.4 · AC75 | In progress | Migrate scan, crop, edit, branch, compare, replay and bounded improvement. Check trial selection, ties, failed edits, recovery and the same-width reading examples. |
| 16.5 · AC76 | Done locally | Export the same scene to PNG, selectable vector PDF and interactive Canvas. Check bounds, text and picking. Preserve Miro file and revision-bound board exchange including reconnect, stale sources and rejected edits. |
| 16.6 · AC77 | In progress | Replace Python galleries, development commands and acceptance harnesses with equivalent maintained checks. Remove the reference implementation after comparing the corpus, negative cases and public workflows. Verify a Python-free build, test and install. |

AC72 supplies the common runner for AC73–76. AC77 depends on every port.
Keep the Linux source-consumer contract and Apple Silicon distribution
checks separate. A new signed package, external installation, a live board
session and any change to the hosted service require their own verification.

#### STEP16.3 · Retained drawings and text (approved 13 December 2026)

The reusable Level B drawing owns inspection and sizing policy. The native
result holds the frozen geometry, resolved paint and measured text. Expose
them before SVG generation and in the versioned drawing section of the
geometry file. Keep the existing document, diagnostic, result and placed
source contracts. A failed operation must leave the last good result intact.
Keep world points separate from publication pixels. Neither a browser nor a
Python runtime participates in measurement. An agent should know which
measurements are unavailable and which edits preserve explicit constraints.

| Increment | State | Acceptance |
|---|---|---|
| 16.3a · AC74 | Done locally on Apple Silicon | Retain the Referral and Service drawing. Use one Pango/Cairo text service before routing and expose label fit, resolved faces, geometry and ports through Rexx. Detect the fixed Menlo overflow before SVG, clear Helvetica and automatic sizing, preserve fixed dimensions and pins. Check live, closed and reopened JSON results, failures and distinct cylinder ports. Exercise the common command under RXVM and RXForge on Apple Silicon. |
| 16.3b · AC74 | Planned after 16.3a review | Record compound decorations and shared reporting bars with explicit owners. Check the ArchiMate, organisation and Shop examples with missing, detached and foreign contacts. |
| 16.3b.1 · AC74 | Done locally on Apple Silicon | Font management and wrapping. Depends on 16.3a and precedes 16.3c. Exercise the same Referral sources at 640 px on the Apple Silicon RXVM and RXForge applications. |
| 16.3c · AC74 | Planned | Extend measured text across the palette. Resolve visible ink, clipping, occlusion and effective contrast with bounded evidence for a named target. Check unsupported fonts, backgrounds and incomplete evidence. |
| 16.3d · AC74 | Planned | Recover grouped routing, composition and alignment on Kubernetes, Shop, Service and repeat riders. Protect positions that carry meaning. |

AC75 uses those measurements to compare protected routes, preserve ties
and recover rejected edits. AC77 retains reference cases until independent
positive, negative and incomplete checks cover each duty. Keep the current
export engines, selectable PDF text and interactive UI contract.

**16.3b.1 acceptance.** Bundle the regular and semibold IBM Plex Sans,
Sans Condensed, Serif and Mono files and their licence for offline use.
Prefer Plex Sans for shared graphs. Resolve the seven common Mac and
Windows choices from installed fonts and retain system, Helvetica, Times
and Menlo. Check resolved faces and missing-font behaviour. Use one local
font map for layout and native export. Keep system fonts private to the host.

Give graph nodes and view overrides an explicit word wrapping policy.
Rexx chooses breaks using shaped widths before routing. Keep wording,
IDs, fixed sizes and pins. Grow an automatic height when needed. Measure
each line and the complete block. Test single-line overflow, a balanced
fit, an unbreakable word, a short box, saved evidence, replay and invalid
input. Check the actual exports and equivalent development and standalone
results. Viewer-specific substitution, font embedding in SVG, outlined
text, other notation families and final pixel inspection are separate work.

For 16.3c, compare the resolved family, face and advances used by layout
and publication. Exercise substitution, a missing glyph and a different
font environment. Keep fit in logical points independent of rasterisation.
Record any uncertainty about a viewer's font choice. Preserve the font
licence, pinned versions and fallback policy when updating the package.

**Proposed publication check for 16.3c and AC75.** Keep the useful feedback
loop from the reference reader. First fit labels and route in world points.
Then use the publication renderer at the requested width to measure only
the marks at risk. Compare the isolated label, its clipped version and the
final composition with the label's owning box. Preserve the same font map,
viewport, transform and sampling grid for each comparison. A fully visible
label can still protrude into an arrow. Report that separately from clipping.
Use the fixed and automatic Referral pair as a boundary check. Also test
covered text and a missing face. Reject regressions in protected checks
when comparing candidates. Do not resize a fixed box or infer that a PNG
check certifies another SVG viewer. Leave unmatched evidence unmeasured.

**What the common application covers.** The public launcher, [review
skill](../../.agents/skills/crexx-diagram-review/SKILL.md), example sources
and command tests have one owner. The [build](cmake/DiagramApp.cmake)
links the model, notation readers, inspector and exporters once. RXVM
loads the linked program. RXForge packages the same program with its
runtime and providers. DSLSH editor hosting is a separate build target.
For editable views, `draw --placed` captures a self-contained snapshot.
Regenerate earlier development snapshots before editing.

**What remains before retiring the reference tests.**

- AC74 measures routed geometry, centred node label fit, nominal type and paint, profile paths,
  connector clearance and [scorecard rules](examples/alpha-scorecard.md).
  Retain the older checks for browser-measured glyphs, arrow ink, explicit
  guide trials and notation-specific symbols until matching independent
  fixtures pass. Report missing measurements to the reader.
- AC75 includes crops, ordered [branches](examples/alpha-branch.md), replay,
  revision checks and bounded clearance trials. The earlier task files for
  automatic length, detour and arrival-separation trials with protected
  routes, and the overlay comparisons, still need equivalent coverage.
- AC77 includes a [catalogue check](tests/check_catalogue.sh), the
  [offline gallery](examples/gallery.md) and one [command suite](tests/check_alpha_bundle.sh).
  The optional [reference targets](tests/ReferenceTools.cmake) retain the
  earlier regression cases. Retire those targets when AC74 and AC75 cover
  their remaining checks. The separate session broker and its transport
  client have their own runtime. The application and file exchange work
  offline without that service.

### STEP15 · External Apple Silicon alpha

Nick should be able to open a writable project in Codex, ask a question
about supplied material, challenge the model and compare readable drawings
without a checkout, developer tools, Python, a hosted broker or another
LLM. Use the linked RXForge application and the existing Level L reader,
Rexx projection and native provider. Keep installed guidance tied to actual
capabilities. Check the same application with both execution engines.
The first handoff targets Monday 14 December 2026. Protect the rehearsal
and signed installation by limiting new notation work first.

| Step | Status | Observable acceptance |
|---|---|---|
| 15.1 · AC52 | Done locally | Report build, capabilities and resource health. Check supported and unsupported inputs, relocated paths and the starter matrix through the applicable commands. Resolve Booking dispatch. |
| 15.2 · AC53 | Done locally | Resolve personal, project and explicit settings predictably. Explain origins, handle missing and invalid settings and keep local prose separate from executable instructions. |
| 15.3 · AC54 | Done locally | Select named themes, fonts, semantic colours and connector defaults. Check actual output, fallback, readability, explicit styles and reproducibility. |
| 15.4 · AC55 | Done locally | Compare full-model questions across revisions, locate evidence in views and expose a hidden bypass. Preserve source IDs, assumptions, summary membership and missing evidence. |
| 15.5 · AC56 | Done locally | Inspect at delivery width. Distinguish a caption on a competing branch from the revised Shop route. Keep actionable geometry, visibility and polish guidance. |
| 15.6 · AC57 | Done locally | Discover a portable skill and apply evidence extraction, challenge, selection, composition, polish, independent reading where available and explicit self-review otherwise. |
| 15.7 · AC58 | Done locally | Expose working notation families with matching examples and checks. Prioritise swimlane, sequence, state machine, C4 and strategy. Reject unsupported cases explicitly. |
| 15.8 · AC59 | Done locally | Extend to service blueprint, decision tables, entity relationships and lineage as time allows. For each delivered type require semantics, a valid source, a counterexample and a reading check. |
| 15.9 · AC60 | Done locally | Provide a five-minute start and a fictional healthcare case with source evidence, model, multiple views, a challenge and same-width iterations. |
| 15.10 · AC61 | Done locally | Rehearse in a fresh agent context using unfamiliar material, test the primary and competing readings and repair misleading results before freeze. |
| 15.11 · AC62 | Open | Meet AC46 on the exact signed, notarised and stapled package. Verify launcher and skill discovery, dependencies, minimum OS, clean installation, preserved user work, upgrade and removal. |
| 15.12 · AC63 | Hosted installer verified | Build the standalone macOS ARM64 installer in a dedicated GitHub Actions workflow. Use the matching CREXX source, pinned routing sources and existing Apple secrets. Check the bundle, Developer ID signatures, Apple acceptance, stapling, Gatekeeper and the expanded product. Stop on missing credentials or a failed gate. Check the downloadable bytes against the qualified package. |

AC52 anchors the command contract for the later steps. AC53 precedes
AC54. AC55 and AC56 feed AC57. Rehearse the supported palette and examples
before signing. Miro MCP feasibility is independent of delivery. Publication,
external distribution and RXVM memory qualification are separate decisions.

**Using the external alpha.** Follow the [five-minute start](examples/alpha-quickstart.md).
Open a writable project created with `init`. Each project includes the diagram
and proof skills. Read the [workflow](examples/alpha-starter/workflow.md),
[preferences](examples/alpha-starter/settings.md), [model comparison](examples/alpha-evidence.md)
and [delivery-width checks](examples/alpha-assess.md). The [Clinic exercise](examples/clinic/README.md)
shows what a reader can miss when a view hides a proposed change. Compare
the evidence behind the overview with the exception view before drawing a conclusion.

**Scope.** The [installed manifest](alpha/capabilities.json) identifies
supported views, templates, style controls and exports. The [standalone
palette](examples/alpha-palette/README.md) uses the same Rexx notation
renderers as the development tools. Standalone notation records the author's
claims. Only a shared model supplies graph evidence. The common command produces SVG, geometry, projection data, PNG, vector PDF
and Canvas. It also supports independent review of proposed Miro edits.
Board access and the separate demo broker are optional. A second reader is optional.
Codex project discovery and the optional personal skill have separate checks.
The Antigravity copy command tests file placement only.

**Handoff.** The first package targets Apple Silicon with macOS 26.0 or
later, as required by the bundled native dependencies. Check all Mach-O
deployment targets at packaging time. Use the [packaging procedure](examples/forge-alpha.md)
for a local smoke test on the expanded signed product. Adrian will run the
independent installation in Codex on another Mac. AC46 and AC62 stay open
until notarisation, stapling and the external installation checks pass.

AC63 automates the build and Apple checks for AC62. Keep the diagram
version independent of the core and RAG versions. A build must be usable
without a RAG installation, repository checkout or Python on the recipient's
Mac. Separate the read-only build and signing work from publication.
Publish approved previews as separate CREXX prereleases tagged
`diagram-v<version>` at the tested commit. Keep the latest core release,
snapshots and previously published versions intact. Include the quick start
and matching routing sources. Download the public package without credentials,
compare it byte for byte with the qualified installer and repeat the ticket,
Gatekeeper and expanded-product checks.
Verify the workflow locally with a clean build, negative checks and a
package rehearsal. Only hosted execution can establish acceptance by Apple
and a working download. Keep the second Mac exercise independent.

#### 0.15.1 · Native comparisons and review

Build on the 0.15.0 Clinic trial. A short question about a change should
produce a traceable answer and editable native artwork without a special
prompt. Deliver steps 1–8 locally on Apple Silicon. Package signing,
notarisation, publication and independent installation are a later decision.

| Step | State | Acceptance |
|---|---|---|
| 1 · AC64 | Done locally | Deliver direct exports with editable sources by default. Only offer a wider graphic or artistic reproduction after the user accepts the native base. Require an explicit request for either, preserve the original and identify the separately checked material. Verify the installed skill and workflow. |
| 2 · AC65 | Done locally | Apply the selected semantic role to each graph connector and its arrowhead. Check the projected request, actual SVG and PNG, themes, ordinary neighbours, direction and unsupported requests against a control. |
| 3 · AC66 | Done locally | Measure rendered curved routes in the installed assessment. Report route coverage and unresolved IDs, caption conflicts, colour and hierarchy observations, including silent style loss. Test ordinary, curved and unsupported paths and distinguish missing coverage from a clean result. |
| 4 · AC67 | Done locally | Generate one native comparison from two editable shared graph views with headings, explanatory copy, change emphasis and common bounds. Check delivered scale, retained IDs, matched positions, visible omissions, isolated colours and faithful export. Fail clearly on incompatible inputs. |
| 5 · AC68 | Done locally | Give a fresh agent the original short Clinic questions. Verify current and draft answers from the full models, trace the ordinary route, return loop and new shortcut, and inspect the actual exported images. Retain editable initial, preferred and polished choices. |
| 6 · AC69 | Done locally | Let an author set a per-relationship `clearance` in logical points in a shared graph view. Keep the ordinary 8 pt floor, pins and ports. Validate the value, diagnose infeasible requests, preserve untreated routes and carry the request through model projection, RXPA, rendering, comparison, inspection and replay. Test default, feasible and blocked routes. |
| 7 · AC70 | Done locally | At publication width, flag a sustained parallel run near an unrelated box using the visible stroke gap, label scale and run length. Distinguish terminal connections, short passes and deliberate structure. Provide evidence and a clearance trial, with compact machine-readable findings available alongside the full report. Verify curves, coverage, threshold boundaries and competing obstacles. |
| 8 · AC71 | Done locally | Give a fresh agent the original repeat-rider view and the installed CLI. Have it inspect, edit and choose. Compare native before and after PNGs at 640 px, check the model, ordinary routes, endpoints and box positions, and retain editable sources. |

AC69 and AC70 feed AC71. Use the existing Level L reader, Rexx assessor
and native graph router. Qualify this extension in the local Apple Silicon
alpha without introducing a Python runtime dependency. Keep the published
package, signing and the external installation test separate.

**Using the local build.** Follow the [comparison guide](examples/alpha-starter/compare.md)
or run `crexx-diagram guide compare`. The [Clinic example](examples/clinic/README.md#compare-the-two-workflows)
shows the current workflow and the proposal in one native export. Inspect
the added route with `inspect pair --edge after.reuse-details` and use
`assess pair --width 1280` to check coverage and contrast. A difference
between two views can come from their selection. Use `proof-compare` to
check what actually changed in the full models.

In a review loop, `assess DRAWING --width 640 --compact` returns issue
codes, IDs, trial values and coverage. The [assessment guide](examples/alpha-assess.md#space-beside-a-box)
explains `edge-near-node`. The `clearance` field sets the minimum distance
from a route centreline to unrelated node boxes. It belongs on the view's
`show` or `summary` for the relationship. Use the full assessment after
an edit to compare the visible gaps at the same width.

### STEP14 · Choose a strategy suite for a decision

An agent should decide which questions matter to the reader, choose the
smallest useful set of views and show how the evidence connects them. Reuse
the Level L declarations, the Rexx library and the native renderer on the
development CLI and the offline Apple Silicon alpha. Keep the existing
roadmap and comparison syntax and rendering. Retain the STEP13.6 release gate.

Use `crexx-diagram guide suite` to find the [selection questions](examples/kind-review/strategy-suite.md).
Try `guide suite rollout` to plan the Now, Next and Later columns.
The [Referral starter](examples/referral/README.md) includes a roadmap
and a [worked example of evidence checks](examples/referral/traceability.md).
Strategy views are editable summaries. Matching topic IDs help readers trace
the source across files. Editing one summary leaves the others unchanged.

| Step | Observable acceptance |
| --- | --- |
| 14.1 · AC47 · Done locally | A generic matrix accepts ordered, author-named columns and sparse rows by ID. Test wrapping, omitted cells, duplicate and unknown slots, source diagnostics, inspection and unchanged earlier templates. |
| 14.2 · AC48 · Withdrawn | The Now, Next and Later table is the only strategic roadmap. |
| 14.3 · AC49 · Done locally | Use a four-column outside-in assessment to distinguish observation, hypothesis, test and possible action. Demonstrate a fictional referral case with explicit model types for evidence, actions, outcomes and measures. Treat explanations as hypotheses even when an evidence link exists. |
| 14.4 · AC50 · Done locally | Extend graph proofs with strategy traceability. Report named witnesses, conflicting or missing evidence, unsupported interventions, uncovered outcomes and missing measures. Verify a broken case and repair on the complete model. No inference of real-world truth, causality or investment returns. |
| 14.5 · AC51 · Done locally | Give agents case-specific selection questions, example suites, alternatives and reasons to omit views through CLI guidance and the starter skill. Exercise selection with different audiences, named source examples, editable output, inspection and offline PNG export. |

AC49 builds on AC47. AC50 uses the AC49 relationship vocabulary.
AC51 brings those choices together. Compare the original, preferred and
polished permit views at the same width. Keep private examples separate
from the redistributable fictional examples.

### STEP13 · Private Apple Silicon alpha for Codex

The recipient opens a starter project in Codex and asks it to draw and inspect
a shared view, trace the impact of a changed requirement, find a path that
bypasses a required check, and demonstrate the repair. Use the common Level L
DSL, the Rexx model and the RXPA provider. The installed tool must work from a
relocated directory without Python, a checkout, compiler or developer PATH.
Prefer Rexx and native dependencies for project tooling too. Track remaining
Python migration separately from what a recipient actually needs.

| Step and criterion | Acceptance |
| --- | --- |
| 13.1 · AC41 · Integrated, Linux memory gate open | The merged Shop source passes drawing, inspection and export. The installed Linux consumers pass functionally. The original allocator diagnostic is absent. The strict Memcheck replay encounters [SAN-017](../../docs/SANITIZER-WORKLIST.md#san-017--vm-root-dispatch-reads-an-uninitialized-initializer-entry). RXVM owns the repair and the remaining SAN-016 gates. |
| 13.2 · AC42 · Done on Apple Silicon | Run an RXForge-built entry point, Level L source and the native provider in the installed path. In a fresh Apple Silicon Codex session, discover the local skill, draw an existing Shop view, inspect a relationship and show a 640 px PNG. Repeat after moving the installation. Identify bundled helpers and the supported inspection scope. |
| 13.3 · AC43 · Done | One fictional library-booking model serves all four views. Screen, control, action, requirement, criterion and test-case roles participate in typed navigation, dependency, satisfaction and verification links. Older inputs retain their meaning and invalid endpoints have source-located diagnostics. |
| 13.4 · AC44 · Done | The screen flow, low-fidelity wireframe, requirement trace and coverage matrix each have initial, preferred and polished versions. An independent reader can trace recovery, validation, implementation and missing verification at 640 px. |
| 13.5 · AC45 · Done | Codex can query change impact, reachability, dominance and direct coverage using author-defined relationship types. Results identify scope, typed witnesses, counterexamples and missing evidence. The booking and document-release examples include baseline, broken and repaired models. View selection and placement preserve the results. |
| 13.6 · AC46 · Handoff | Qualify the exact signed, notarised macOS ARM64 package in an independent Apple Silicon environment with Codex. Include the starter, skill, minimum tested macOS version and quick start. Run the complete booking exercise before recipient handoff. |

**AC28 and AC42, pre-handoff review.** Check for a short sideways step
between facing centre ports, including pinned boxes. The graph reviewer
and the installed inspector should suggest the same comparison for a
visible step in square, rounded and flowing routes. Exercise both axes,
clear straight routes and intentional off-centre ports. Give the reviewing
agent one offline wording check across the guides. The skills distinguish
the diagram the tool inspected from separate presentation work.
The signed handoff in 13.6 remains open.

**AC18 and AC42 · Strategic comparison.** Use `template comparison` in the
strategy family using the existing Level L `item` declarations. Match topic,
current practice and proposal by row ID. Show rows in first appearance
order with clear column headings. Wrap text without moving a neighbouring
column. Reject incomplete rows, duplicates and unknown slots at source.
Use one Rexx layout and the RXPA document for both the development tool
and the named Apple Silicon starter. Check both DSL versions, selection,
wording guidance, row inspection, a 640 px read and installed PNG export.
Keep evidence references in the example source. A comparison summarises
the author's interpretation of the evidence. It does not infer changes
automatically from a process model.

**AC18 and AC42 · Strategic roadmap.** Reuse the row layout for
`template roadmap`. Present workstreams against Now, Next and Later.
Each workstream needs a name and at least one planned activity. Leave
unassigned horizons blank. Check slot errors, row identity, sparse rows,
inspection and readable 640 px output through both readers. Horizons show
relative order only. Keep dates and scheduling dependencies with Gantt.

For AC42 use ordinary `rxlink` on the application, its diagram modules and
the required `library`, `classlib` and `rxfnsl` inputs before forging the
linked image. Keep source and TRACE information for alpha diagnostics.
For AC43–AC45, diagram types and graph questions share the Level L model's
stable IDs. Graph questions operate on named relationship types in the
complete model, independent of view selection, labels and geometry. The
caller selects traversal direction, starts, goals or a required intermediate
node as appropriate. Return a reproducible model path or counterexample,
state the assumptions and diagnose missing inputs. A declared verification
link records coverage; a test execution has its own evidence. The operating
guide and Codex skill must show how to choose a question, interpret its result
and rerun it on a different domain.

**Starting with one arrow.** In the [Referral starter](examples/referral/README.md),
draw `first.diagram` and read its five lines of source. The overview and
correction loop use one fictional model. Compare them at 640 px, then
test whether the proposed shortcut bypasses the check. Use
`crexx-diagram guide graph` for a route and wording review, or
`crexx-diagram guide labels` for the short wording check alone.
The agent applies these instructions offline. Text review still requires
the source and the intended reader's context.

**Using the Booking and graph proof starters.** Open the bundled `Booking`
folder in Codex and ask whether a room can be saved before availability has
been checked. Have it try the alternative models and show the route it finds.
In `Graph-proofs`, ask the same question about publishing a document before
review. The model supplies the meaning of each relationship. The tool returns
its scope, the outcome and the IDs and source locations behind each path.
The [Booking guide](examples/booking/README.md) covers the four diagram
types and their shared vocabulary. The [graph proof guide](examples/graph-proofs/README.md)
explains the queries, evidence and examples in both domains.

**Using the forged Shop tool.** Open a `Shop` project in Codex
and ask it to draw Checkout, trace an order to Kafka and inspect the price
branch. The [review skill](../../.agents/skills/crexx-diagram-review/SKILL.md)
uses the installed command or the sibling `bin/crexx-diagram` in a portable bundle. The forged Rexx program
reads the editable Level L shared graph, resolves model imports, calls the
statically linked RXPA provider and measures the resulting geometry. SVG
and geometry come from the same layout. PNG export uses the included native
librsvg converter. The [build recipe](examples/forge-alpha.md) explains how
to stage and relocate the tool on an Apple Silicon Mac.

The common inspector reports endpoint IDs, labels, ports, route lengths and
bends on an orthogonal routing skeleton, shared ports and clearance to
unrelated node boxes. An edge's optional `dogleg` object suggests comparing
port centres and reports the axis, offset, style and one trial centre in points.
It looks for at least 2 pt of offset and 2 pt of clearance to other node
boxes. Use `assess DRAWING --width 640` for competing branch captions and
shared departures. Check unmeasured curves and confirm the reading in the PNG.
Use `assess DRAWING --aesthetics` for alignment, spacing, type and colour,
and `scan DRAWING` for relationships and contact evidence. Read
[the measurement limits](examples/alpha-assess.md). Geometry checks do
not establish that a particular browser rendered every glyph legibly.

**Approved roadmap.** Complete the palette first, then revisit the authoring
language, the inspector and LLM editing loop, and output targets. STEP09
covers all seven Astronomy Shop C4 views and three reusable chart forms. The
acceptance table and numbered steps below track delivery.

### STEP09 · C4 views and reusable charts

Use Astronomy Shop to follow a reader from the system in its surroundings,
through its containers, into Checkout and a source-backed code detail. The
four core C4 views are system context, container, component and code. Use the
existing UML machinery where it fits the code view. Complete the family with
system landscape, dynamic and deployment views. Distinguish a C4 container
(an application or data store) from a visual grouping frame. Let each view
explain its own question, boundary and relationships. [C4 diagram catalogue](https://c4model.com/diagrams)

A chart should be a Rexx-defined diagram object with data, measured bounds
and inspectable marks. Start with a pie chart, then add bars for comparing
categories and a line chart for trends. The same chart definition should work
on its own, as a node in a generic graph, or as a child inside a container.
The host lays out and routes around the whole chart, while the inspector can
identify an individual slice, bar or point. Support in additional host
notations can follow where placement preserves their reading conventions.
Use labelled fixture data so that a chart in the Shop example cannot be
mistaken for production telemetry.

### STEP10 · Common Level L DSL and object model

Define domain objects, typed relationships and semantic containment once,
with stable IDs. A view selects objects, relationships and depth, and owns
its presentation choices. For example, a Shop overview can collapse Checkout
while a drill-down shows its children. An overview relationship derived from
hidden detail must identify the underlying relationship IDs. A reader or LLM
can then follow it into the detailed view. Moving a box is a view edit.
Renaming Checkout in the model should reach every view that uses its name.

**All eight STEP10 items are implemented in the local macOS Debug component.**
The version 2 Level L reader, Rexx shared model and public tool support named
fields, shared views, model queries and placed DSL export.
Generic graph views draw projections of shared facts. Strict notations can
check a projection's mappings, and their standalone named sources draw through
the existing notation renderers. The optional DSLSH parser highlights a live
v2 buffer and reports the same declaration errors and repairs as the CLI.
[Run the Shop editor trial](examples/authoring.md#dslsh-highlighting-for-the-named-dsl) ·
[Named-field authoring and replay](examples/authoring.md#named-fields-and-shared-models) ·
[Shop overview](examples/astronomy-shop/shared/overview.diagram) ·
[Checkout detail](examples/astronomy-shop/shared/detail.diagram) ·
[Current authoring syntax](examples/authoring.md) · [Existing named views](examples/business.md#archimate-enterprise-views)

#### Language and model contracts

| ID | Requirement and observable behaviour |
| --- | --- |
| D10.1 | **Two ways to author, one meaning.** Keep existing v1 sources working, including literal quotes in trailing labels. In v2 the usual line is a keyword, a stable ID and optional named fields in any order. Text with spaces uses double quotes with defined quote and backslash escapes. Keep short forms such as `show checkout`. Accept a positional v1 file through its versioned reader and offer an explicit conversion to canonical v2. Reject duplicate assignments and ambiguous mixtures. Equivalent declarations must produce the same facts, view choices and layout intent. |
| D10.2 | **One discoverable vocabulary.** Level L parses declarations and retains their source spans. Rexx resolves IDs, validates notation and builds the projection. Share names, field types, defaults and examples across checking, CLI and Rexx help, and machine-readable discovery. A diagram kind or Rexx extension declares its additional vocabulary, capabilities and constraints. The existing `guide syntax KIND` should answer what is required, what can be omitted, what each position means and how to write the smallest working example. Check its examples with the real reader. |
| D10.3 | **Model facts have an identity and a meaning.** Give every node and relationship a stable ID. A relationship records its type and endpoints, including their roles or direction where relevant. Parallel relationships retain distinct IDs. Supply built-in types and let authors declare domain types with a structural meaning and a free-text definition. Start with node, ordinary relationship and containment as the structural meanings. Keep the type definition, instance label, short description and optional long detail distinct. Generic graphs can draw a custom type using its structural meaning. A strict notation must explain any missing or invalid mapping. |
| D10.4 | **Reuse one model across views.** Allow inline facts for a one-file drawing and file-relative `use` for a shared model. Resolve forward references after loading. Repeated imports of the same definition preserve its identity. Offer a qualified import when independent models reuse a local ID. Report ambiguous IDs, missing files and include cycles with their source chain. A containment relationship runs from owner to child and defines an acyclic hierarchy with one parent per child. Additional memberships use ordinary relationships. A visual frame is a view choice. |
| D10.5 | **Show only what the author selects.** `show ID` includes a node or a relationship. Showing two nodes leaves the choice of links to the author. Showing a relationship with a missing visible endpoint identifies that endpoint and suggests the required selection or a deliberate summary. Provide explicit shortcuts for expanding a subtree or selecting links between shown nodes. Allow `omit` to narrow a bulk selection. Resolve selections before rendering, independent of declaration order, and diagnose contradictory explicit selections. A view can override a label, description, style, port or layout without changing other views. Type, containment and endpoints remain model facts. |
| D10.6 | **Let the agent investigate the level of detail before drawing.** Query by ID for parent, children, ancestors, descendants, incoming and outgoing neighbours, and the views containing an item. Compare the relationships between two selected branches at direct-child or descendant depth. Return direction, type, count of distinct relationships, member and endpoint IDs, and source locations. Distinguish direct model facts, internal links, cross-boundary links and derived summaries. Report which branches are collapsed and where levels are mixed. Support intentional exceptions around the reader's focus. |
| D10.7 | **Make layout intent editable by ID.** Start with automatic placement. In a v2 view, a bare `x=` or `y=` is a soft top-left target in world points. An omitted axis stays free. An explicit `pin` fixes only the supplied axes. Support weighted preferences, relative gaps and alignment where the view permits them. A nudge uses the measured position in an identified drawing and resolves its delta once. Reroute preserves node positions. Reflow recomputes eligible positions subject to hard constraints. Name conflicts and explain protected axes such as time in a sequence or dates in a Gantt chart. Shared model files contain no view coordinates. |
| D10.8 | **Export the placed diagram in a readable form.** Emit a versioned, parseable placed DSL from the same geometry as the inspector. Carry model and view identity, revision, placement engine/settings, units, coordinate frame, node bounds, ports, connector paths and the IDs behind summaries. Identify authored pins, soft requests and measured positions separately. A reader can compare requested and achieved positions, replay the measured geometry, or adopt a named coordinate into the view. Reading an export must leave automatic nodes free on the next reflow. A stale edit identifies the revision it needs. Preserve comments and unrelated source when applying a targeted edit. |
| D10.9 | **Make errors cheap to fix.** For syntax, reference, type, selection and layout errors, return the same stable code and meaning to people and tools. Give file, line and column range, offending token or ID, expected form, and a concrete repair when known. Point to both declarations for conflicts. Recover at the next independent declaration and avoid cascades from one unknown ID. A correction must clear that diagnostic in the next check. The previous valid drawing stays available after a failed edit. |
| D10.10 | **Prove the editor boundary.** Try the existing DSLSH parser-side route using the same Level L tokens, comments, source spans and diagnostics. On a UTF-8 fixture, verify a healthy declaration, an incomplete edit and a correction through DSLSH's parser tester. Require correct highlighting ranges and agreement with command-line errors where both report an error. This is a bounded compatibility trial. A general editor rollout needs a separate decision after the result. [Level L integration boundary](../../research/level-l/PLAN.md) · [DSLSH parser tester](../../compiler/docs/dslsh_integration.md#manual-parser-mode-testing) |

#### A Shop model and two views

For a single diagram the shorthand can be as small as
`component controller x=111 y=222 desc="Handles requests"` under a v2 header
for a kind that admits components. It declares a local fact and supplies
placement preferences for that view. An included model ID is selected with
`show` so that creating a local fact cannot silently shadow a shared one.
When converting v1, preserve the original meaning of positional coordinates,
including exact placements. Translating them into soft targets would change
the drawing. Sequence order, chart values and calendar dates keep their
own typed fields and validation across both forms.
For a mistyped `show publisher xx=111`, a useful diagnostic underlines
`xx`, identifies an unknown field on `show` and suggests `x=111`. The
machine-readable result supplies the same repair and its exact source range.

In this `shop.model` excerpt, publication is a domain term and
containment has a meaning the query engine can follow.

```text
model 2 shop
type publishes meta=relationship desc="Sends an event to a destination"
container checkout label="Checkout" desc="Coordinates each order"
component publisher label="Order publisher"
data-store kafka label="Kafka"
contains owns-publisher from=checkout to=publisher
publishes emit from=publisher to=kafka label="Publishes order"
```

An overview file can ask for one derived connector. Its source is the visible
Checkout box. Its evidence is the real relationship `emit`, whose source is
the publisher inside Checkout.

```text
diagram 2 graph
use "shop.model"
show checkout
show kafka
summary order-events from=checkout to=kafka type=publishes label="Publishes order"
```

A separate drill-down file uses the underlying relationship directly. Changing
its local description or pinning Kafka has no effect on the overview.

```text
diagram 2 graph
use "shop.model"
show publisher desc="Encodes the completed order" x=111
show kafka
show emit
pin kafka y=222
```

#### How relationship summaries guide the LLM

Start with a set of visible model IDs. Attribute each relationship endpoint
to its nearest shown ancestor, counting itself first. Keep edges whose ends
map to the same box as internal detail. Report unmapped endpoints as outside
the selection. Group crossing edges by the ordered visible endpoints and
relationship type. An explicitly requested summary must have matching
evidence. Preserve undirected semantics for symmetric types and
count each underlying ID once. A stored parent relationship has its own ID.
A summary exposes its member IDs and whether each is direct or inherited
from detail. Exclude containment from traffic summaries by default.

For example, if two children of A call children of B and one child of B
publishes an event back to A, the result has two groups. A reader following
event delivery may care more about the single publication. Return labels,
descriptions and any authored criticality alongside counts. Expose the
view's purpose, audience and reading questions to the same query consumer
so the LLM can choose what to show. Queries return candidates.
Only an explicit selection or summary draws a line.

Index IDs, hierarchy membership and incoming/outgoing relationships once
per model revision. A scoped query should visit the selected branches and
their incident relationships without scanning unrelated edges. Keep model
storage independent of the renderer's per-view limits. Check grouped results
against hand-enumerated cases with parallel, reverse, internal and outside
edges, and test that an edit invalidates affected answers. Return groups and
members in stable ID order so an agent can compare revisions. Use a larger
model with unrelated branches to check traversal cost and selective rendering.

### STEP11 · Inspector signals and LLM round-tripping

At the intended output size, give the agent findings for the selected view,
the affected model and mark IDs, the measured evidence and an edit it can
try. Include choosing a different level of detail. Verify the complete loop
from authored source through render, inspection, a scoped edit, source
write-back and rerender. Use an independent reader to check whether the
chosen edit improved the answer to the original question.

#### How an agent reviews a drawing today

1. Read the evidence, model facts and question. Use `guide skill`,
   `brief --source FILE` and the chosen view's `guide review KIND`.
2. Draw and export at the publication width. Trace the main route and
   an alternative before reading the assessment. Identify facts hidden by
   summaries with `query` and `view-evidence`.
3. Choose a composition. Inspect the chosen drawing with `assess`,
   `scan` and targeted crops. Compare a trial with the same facts and scale.
   Use `improve` for near-box clearance trials and `branch` for ordered
   geometry changes. A tie keeps the earlier choice.
4. Review the source diff. Redraw and polish. Keep the initial, preferred
   and final sources. Report unmeasured marks and ask a reader the original
   question when an independent reading is available.

#### Where the loop still needs work

- **A readable view can omit the answer.** Ask “Which component publishes
  the completed order to Kafka?” The Shop overview shows Checkout → Kafka.
  Its `order-events` arrow carries the member ID `emit`, but the reader
  cannot see Order publisher. The detail shows Order handler → Order
  publisher → Kafka. With the same question and a 640 px width, both views
  pass the inspector's measured checks. The shared-graph profile starts
  with an empty path, which measures all routes. The question text alone
  neither picks a priority route nor checks that the answering component
  is visible. [Overview](examples/astronomy-shop/shared/overview.diagram) ·
  [Detail](examples/astronomy-shop/shared/detail.diagram)
- **The agent chooses which facts matter.** From the Shop source directory,
  the first command below identifies `publisher` as the source of `emit`.
  The second returns the answering marks and their source locations for the
  candidate views. In the overview, `emit` is summarized by `order-events`
  and `publisher` is absent. In the detail, both have direct marks. For a
  service-level question the overview can be preferable because it shows
  Checkout itself. Check the wording as well as the IDs. Both arrows say
  “Publishes order”. The reader gets the word “completed” from the question.

  ```sh
  crexx-diagram query overview.diagram between checkout kafka
  crexx-diagram view-evidence overview.diagram publisher emit kafka --view-file detail.diagram \
    --question "Which component publishes the completed order to Kafka?"
  ```

- **Different edits have different routes back to source.** On a v2 shared
  graph, `place-edit` writes node placement. To expose a hidden component
  or change a summary, edit a copy of the view and submit it with
  `view-edit SOURCE PLACED CANDIDATE`, then redraw. Strict
  notations protect axes with semantic meaning, such as dates in a Gantt
  chart. The bounded `improve` command tries clearance edits and gives you
  an editable candidate. Use `branch` and `scan` for other routing trials.
  Choose between them at the same width before writing the result back.
  [Authoring and replay](examples/authoring.md#named-fields-and-shared-models) ·
  [Inspector and edit commands](#inspect-and-improve-a-drawing)

#### Following the Checkout publication and pricing paths

The [starting view](examples/astronomy-shop/shared/checkout-paths.diagram)
and [revised view](examples/astronomy-shop/shared/checkout-paths-revised.diagram)
use the same Shop model. A fresh designer selected this depth because it
shows both the handoff to Order publisher and the separate call to Money
arithmetic. In the starting drawing the two arrows share their departure
from Order handler. At 640 px their captions appear next to the opposite
branches. Changing the words alone still leaves shared stroke.

The revised view routes pricing from the south side of Order handler into
the north side of Money arithmetic and keeps publication on the horizontal
line to Kafka. A blind reader could assign both captions to their destinations.
The longer handoff caption reduces the fitted text size, and the four pinned
positions may need revisiting if labels grow. The changes belong to this
view. Replaying the placed file or redrawing the bundled sources recovers
each version. [Replay the example](examples/authoring.md#trying-a-shared-view-source-edit)

### STEP12 · Output formats and Canvas

Draw a source once and use its directory for every export. The command checks
the rendered SVG against the inspector geometry before changing the publication
size. Positions, routed paths and chart marks stay in the drawing's coordinate
system. Run these commands from the package directory.

```sh
tool=cmake-build-debug/bin/crexx-diagram
work=$(mktemp -d)
"$tool" draw examples/astronomy-shop/shared/checkout-paths-revised.diagram "$work/checkout" --placed
"$tool" export "$work/checkout" "$work/checkout.png" --format png --width 640
"$tool" export "$work/checkout" "$work/checkout.pdf" --format pdf --width 640
"$tool" export "$work/checkout" "$work/checkout.html" --format canvas --width 640
```

PNG and vector PDF use `rsvg-convert` when requested. At 640 CSS pixels the
PNG has 640 pixel columns and the PDF page is 480 points wide with extractable
text. Inspecting the PDF at 96 dpi gives the same publication width. For
macOS drawings that request `system-ui`, PDF export uses Pango's Fontconfig
and FreeType backend to embed the selected system font weight. This requires
a librsvg installation with that Pango backend. The browser export check
compares the width and weight of “Example checkout outcomes” with the SVG
at 640 px. The PDF check also reads the heading as text and inventories
embedded images so a flattened chart cannot pass.

The offline HTML paints the SVG into a Canvas at
device resolution. A transparent copy of the SVG uses browser hit testing to
identify a clicked box, route, caption or chart mark. The selector also works
from the keyboard. This is an inspection view. The [UI scene contract](#ui-and-inspection-boundary)
owns future editing gestures.

See [export and inspection checks](examples/alpha-exports.md). The optional
browser test requires Chromium, Node and Poppler on the test machine. Run
`bash tests/check_alpha_exports.sh cmake-build-debug/rxvm-bundle --browser`
to check text, clipping and Canvas selection at two widths and device scales.

#### Editable Miro boards

To try the drawing mechanism, export a file and import it into Miro. This
example reads the shared Shop model and draws Order publisher, Kafka and the
relationship between them.

```sh
"$tool" draw examples/astronomy-shop/shared/publish-event.diagram "$work/publish-event" --placed
"$tool" miro-file "$work/publish-event" "$work/publish-event.vsdx"
```

In a Miro board choose **Shapes and lines → More shapes → Import diagram**,
select the file and choose **Go to board** when the import completes. Move
Kafka and check the arrowhead at its border. The file stores both boxes,
their text and the arrow as editable drawing objects, with a connection
record for each endpoint. Miro controls rerouting and caption placement.
Miro lists plan eligibility in its [Visio import guide](https://help.miro.com/hc/en-us/articles/11842818558738-Import-Visio-diagrams-to-Miro).

The [Checkout view before the board edit](examples/astronomy-shop/shared/checkout-paths-revised.diagram)
and the [view after the edit](examples/astronomy-shop/shared/checkout-paths-miro.diagram)
show a placement round trip. For this example, the four labelled rectangles
are identifiable in Miro's PNG export. The three stationary centres establish
the scale and origin. At whole-point precision the fourth centre moves 101 pt
down. Applying that delta with `place-edit … nudge publisher --dy 101 --pin`
changes one field. On redraw the two publisher arrows follow their ports and
the pricing route and its caption keep their coordinates. This file-based
check measures placement visually. The board app below tracks item identities.

##### Optional board app and source review

The first editable export supports shared-model graph views drawn with plain
rectangles and directed connectors. Each box becomes a Miro shape and each
arrow attaches to two shape IDs at the measured fractional port positions.
The app converts world points to Miro units at 4/3 dp per point. Miro controls
font fit, caption placement and the route between attachments. For a bent path
the app requests an elbowed connector. Frames, styled shapes, bundled routes
and embedded charts need separate mappings. The exporter reports unsupported
content before writing the bundle.

From the package directory, reuse the Checkout drawing above and serve just
its exported app directory. The included `app-manifest.yaml` supplies the
local URL and the two board scopes for registration in a Miro developer team.
Open the registered app from the toolbar on a fresh board and select
**Insert diagram**. Use **Zoom and navigation → Fit to screen** to see the
whole drawing. Collect a review before editing to check for an empty diff.
Then move a shape or edit the caption of an attached arrow.
[Miro Web SDK setup](https://developers.miro.com/docs/build-your-first-hello-world-app) ·
[App manifest](https://developers.miro.com/docs/app-manifest)

```sh
"$tool" miro-export "$work/checkout" "$work/miro-app"
# Serve only $work/miro-app on the registered origin for a live trial.
```

If the installed app is missing from **Tools**, check the app frame on the
board. Chrome can show `ERR_BLOCKED_BY_LOCAL_NETWORK_ACCESS_CHECKS` there
even when the same localhost URL loads in its own tab. That error occurs
before the app registers its toolbar button. An HTTPS host reachable by the
board can serve the four runtime files (`index.html`, `panel.html`,
`board.mjs` and `scene.json`) using the existing registration's App URL.

Select **Collect review** and **Download JSON**. The app compares the seven
original Miro item IDs in Checkout with their creation baselines and detects
copied metadata, missing originals, reconnected arrows and unsupported edits.
The report contains drawing-relative movements in world points and plain-text
caption changes. Run the following commands with the original view, the placed
file used for export, and the downloaded review. The first command writes a
new candidate and prints its diff. Run the second only after accepting that diff.

```sh
view=examples/astronomy-shop/shared/checkout-paths-revised.diagram
"$tool" miro-propose "$view" "$work/checkout/diagram.placed" miro-review.json "$work/candidate.diagram"
"$tool" view-edit "$view" "$work/checkout/diagram.placed" "$work/candidate.diagram"
"$tool" draw "$view" "$work/revised"
```

A move pins the axes that changed. A caption edit updates the visible item's
explicit local `show` declaration. Both operations preserve the shared facts
and all other authored text. A stale drawing or any unresolved board issue
blocks the proposal. For a visual check, read the caption *and* trace both
ends of the line. Moving Order publisher toward Kafka shortens the space for
“Publishes order event”. Moving Kafka farther right gives the caption room.

Use one insertion per board and app and one editor to perform the insertion.
Miro's metadata API has no atomic multi-client reservation. An interrupted
insertion reports partial state and blocks another insert on the same board.
The first mapping covers movements and plain captions on original items.
Changing a relationship endpoint, editing chart data or promoting a local
rename into the shared model requires a separate decision. Run
`bash tests/check_alpha_board.sh cmake-build-debug/rxvm-bundle` with Node
on the path to exercise the CLI and an SDK stand-in. The separate broker
check also redraws the changed DSL. On a live developer-team board, moving Order publisher to the Money
arithmetic row produces the [same one-field view edit](examples/astronomy-shop/shared/checkout-paths-miro.diagram).
The SDK reports the displacement in points. Miro's straight connectors turn
diagonal as the publisher moves. The DSL redraw uses the view's square routing
and keeps the pricing arrow and caption in place.

##### Separate broker test environment

From this package directory, run the example with the built diagram command.
The optional broker, transport client and fault-injection tests still use
Python's standard library. The client asks the common cREXX command for
the scene, edit proposal, source update and redraw. The local editor uses Node and the
same insertion and review functions as the board app, with an in-memory board.
The source client applies edits to a temporary copy of the Checkout DSL.

```sh
python3 tests/check_checkout_broker.py cmake-build-debug/bin/crexx-diagram \
    --output cmake-build-debug/slice/checkout-broker
```

The trial publishes the four-box scene, checks an empty initial review and
moves Order publisher down 101 points. The source client records the revision
it accepted. A loopback forwarder then drops its acknowledgement before the
broker receives it. A fresh source client receives the same proposal, returns
the recorded result and acknowledges delivery. The trial checks the source file
was written once and the editor received one result. It also submits a different
move against the old drawing and attempts to join with an expired pairing code.
The output directory contains `before-640.png`, `after-640.png` and
`publisher.diff`. [Generic broker protocol](../session-broker/README.md)

##### Hosted Miro round trip

On Adrian's Mac, the supervised broker and the Dev team Miro app share
`https://board-pilot.sutherlandonline.org/app/`. Start from a terminal with
the operator's Google Cloud sign-in. The Checkout launcher copies the editable
DSL and its imports into a private local workspace, draws the scene, creates
a session and publishes the four boxes and three connectors.

```sh
checkout-demo start --copy-code
```

Open **cREXX Checkout** on a fresh Dev team board, paste the one-use code and
choose **Pair this board**. The invitation stays open for an hour from creation.
If you pair during that hour, the session continues until eight hours from
creation. Reopening the panel in the same board tab resumes the paired session.
To retrieve the code again during the invitation window, use
`checkout-demo code | pbcopy`. Use `checkout-demo info` for the local workspace
and expiry times. The checkout also provides the launcher at `./checkout-demo`
in this package directory.

Running `start` again reuses a live session and its drawing. If the invitation
expired before anyone paired, or the broker restarted and cleared the session,
`start` prepares a fresh demo and preserves the previous generation's files.
If the broker is temporarily unreachable, retry once it is available.

Use **Receive scene** and **Insert diagram once** on a fresh board. Check that
the initial review shows zero changes and zero issues. After dragging Order
publisher onto the Money arithmetic row, use **Inspect board**, confirm the
single move and choose **Send proposal to source**. Run `checkout-demo apply`
locally to accept the waiting edit in the working copy and redraw it at 640 px.
Choose **Check application result** on the board to see the accepted revision.
Use `checkout-demo close` to end the session and retain the local DSL and
redraw. The broker stays available for the next demo. For the four-box
Checkout, the resulting DSL matches the [publisher move example](examples/astronomy-shop/shared/checkout-paths-miro.diagram).

## Reading the Astronomy Shop C4 views

Start with the [system context](examples/astronomy-shop/c4-context.diagram).
The boundary is the shopping system. The human shopper places orders and
the demo's Load Generator exercises checkout as an external test client.
Open the same `shop` identity in the [container view](examples/astronomy-shop/c4-container.diagram).
Follow the human request through the proxy and web frontend to Checkout.
Trace the card-charge call to Payment and the order publication to Kafka.
This projection selects the web checkout path in the full demo configuration.
The examples follow the upstream [test client](https://github.com/open-telemetry/opentelemetry-demo/blob/449b6a4a4761e71848a6e70230a30022c48c7d09/src/load-generator/locustfile.py),
[frontend order handler](https://github.com/open-telemetry/opentelemetry-demo/blob/449b6a4a4761e71848a6e70230a30022c48c7d09/src/frontend/pages/api/checkout.ts)
and [Checkout implementation](https://github.com/open-telemetry/opentelemetry-demo/blob/449b6a4a4761e71848a6e70230a30022c48c7d09/src/checkout/main.go).

Continue from Checkout into the [component view](examples/astronomy-shop/c4-component.diagram)
and the [Go methods](examples/astronomy-shop/c4-code.diagram) of its order handler.
Those components group responsibilities within the Checkout process. The
[system landscape](examples/astronomy-shop/c4-landscape.diagram) places the
Shop alongside its test and observability systems. The [dynamic view](examples/astronomy-shop/c4-dynamic.diagram)
orders selected calls on a successful checkout. The [deployment view](examples/astronomy-shop/c4-deployment.diagram)
shows which Docker container hosts each process in the [upstream Compose configuration](https://github.com/open-telemetry/opentelemetry-demo/blob/449b6a4a4761e71848a6e70230a30022c48c7d09/compose.yaml).

Check the focus of each drill-down, ordered interactions and physical-to-logical
mappings. Read the exported image at the intended width and check for cards
that hide part of an arrow. The gallery checks the expected C4 endpoints
and visible relationship labels.
The [chart examples](examples/authoring.md#reusable-charts) use fictional
checkout test data. Each datum has a stable ID and can be inspected after the
chart is embedded in a larger graph or moved with a parent frame.

From the package directory, build the command and open `shop-c4/index.html`.
Each figure has links to the source and 640 px assessment.

```sh
cmake --build cmake-build-debug --target rexx_diagram_tools
cmake-build-debug/bin/crexx-diagram gallery shop-c4 --section c4
cmake-build-debug/bin/crexx-diagram guide syntax c4-deployment
cmake-build-debug/bin/crexx-diagram guide review chart-pie
```

## Staged approach: RXPA first

The first proof is a native RXPA component with class factories and methods
called directly by a cREXX example. Native C++ classes and dependencies are
allowed behind the existing C RXPA ABI. Recommend Graphviz for initial placement
and libavoid for orthogonal, port-aware routing in this first integration.
The selected configuration and source-install platforms form the AC02 baseline.

Start with external library reuse and focused modernization where needed,
retaining provenance. A complete Graphviz fork or ELK port is not commissioned.
The initial Rexx caller uses the native classes. The STEP05 shapes and text
format extend that foundation through the same public document API.

The source assessment covers upstream tags 15.0.0 and
[16.1.2](https://gitlab.com/graphviz/graphviz/-/releases/16.1.2). The latter remains
an upgrade candidate; the initial local slice uses 15.0.0. Use the actual chosen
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

Graphviz's C API is compatible with the native C/C++ provider direction:
[VPSC](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/vpsc/CMakeLists.txt)
uses C++ for `ipsepcola`; the [orthogonal implementation](https://gitlab.com/graphviz/graphviz/-/blob/16.1.2/lib/ortho/CMakeLists.txt)
is C. Audit the selected dependency closure. Graphviz's
[EPL licensing](https://graphviz.org/license/), source notices and third-party
obligations remain part of that selection; retain upstream provenance.

## Proposed native RXPA boundary

This describes the wider design; the STEP03 contract below fixes the initial
surface, while later classes remain proposals. Publish native
document/diagram, layout-settings, result and diagnostic classes directly through
RXPA factories/methods. Nodes, children, edges and constraints may be copied
records or owner-bound handles; settle their detailed representation later.
Keep stable application IDs and bulk geometry operations. Backend C++ classes,
Cgraph structures and pointers remain private; do not expose numeric pointers
as the Rexx API.

Follow the [native object contract](../../docs/ai-context/CREXX_LIBS.md),
[RXPA object fixture](../../tests/rxpa/rxpa_objects.c) and
[typed llama provider](../../lib/plugins/llama/typed.h): declare classes before
dependent signatures, publish native factories/methods, and check `SETOBJECTTYPE`
after constructing valid values. Require the size-checked host type service
through `RXPA_PLUGIN_SESSION_WITH_HOST`. Do not add forwarding Rexx factories.

Use the owning VM session and existing native-payload copy/finalize hooks for
resource lifetime. Define owner copy/alias/close behavior and safe failed
construction; no second ownership registry or runtime algorithm is needed.
Result/diagnostic snapshots should own their data and remain readable after the
document closes. Borrow VM value handles only for the active call; they are not
transferable worker handles. Contain C++ exceptions at the C linkage boundary,
clean partial native state and translate failures into the declared signals or
diagnostics. The initial copy/error/finalization rules are fixed below;
additional owner kinds need their own reviewed contracts.

The model needs node parent/size/obstacle geometry, port identity and connection
geometry, edges and measured label extents. Diagnostics identify the relevant
objects, ports and constraints. Engine capabilities must describe combinations
of layout, pins, containment, labels and routing, with explicit refusal when a
selected combination is unsupported.

The initial Rexx example already calls these classes. Later Rexx-authored
diagram languages and shape definitions supply measured geometry to the native
provider; shape drawing consumes resolved geometry above the solver. Do not
enter Rexx callbacks inside placement/routing algorithms. Formats share this
engine. Exact extension syntax and persistence grammar remain undecided.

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
| [ELK Layered](https://eclipse.dev/elk/reference/algorithms/org-eclipse-elk-layered.html) | Reference for selected native C++ phase ports or native implementations/improvements of layered algorithms, especially ports, labels and compound/cross-hierarchy diagrams. | Upstream code is EPL-2.0; Java/JavaScript runtimes are excluded. No complete port is commissioned. |

Adaptagrams source references below use commit
`840ebcff20dbba36ad03a2160edf7cbaf9859984`; audit actual selected headers and
license obligations before adoption. C++ is allowed; exact dependency, source,
configuration and license choices still need to be recorded.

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

Recommend Graphviz placement plus libavoid routing for the first RXPA proof,
with constrained stress/VPSC a candidate for richer hard/soft control. ELK's
[layered phases](https://eclipse.dev/elk/blog/posts/2025/25-08-21-layered.html)
cover cycle breaking, layer assignment, crossing minimization, coordinate
placement and routing. Graphviz `dot` is already layered; target concrete gaps
such as port-aware ordering, compound/cross-hierarchy behavior, previous-layout
constraints and label-aware compaction/routing rather than duplicating every
phase. Geometry and routing layers remain replaceable.

A bounded native ELK phase port is a future selection, not a Java/JS backend.
Native code ports retain upstream EPL provenance; a literature-based
implementation records papers and its own code provenance and verification.
HOLA's
[orthogonal layout work](https://www.adaptagrams.org/documentation/namespacedialect.html)
may inform a later undirected-diagram evaluation.

Mermaid's [current layout documentation](https://mermaid.js.org/config/layouts.html)
describes ELK as bundled/default from v12. Pin the Mermaid version and layout
configuration for comparison; selecting ELK cannot itself establish superiority.

## STEP03 development contract: simple end-to-end slice

This completed local foundation serves AC03 and provides a direct
Rexx-to-RXPA-to-layout/routing-to-SVG path. Default no-argument `layout()` uses
Graphviz `dot`, left to right, supplied rectangular node sizes and no Graphviz
edge routing. Libavoid produces orthogonal connectors through named boundary
ports. The STEP04 contracts below extend this foundation with editable
positions, weighted targets and container hierarchies. Edge labels and
native ELK phases remain open.

### Concrete RXPA surface

The provider identity is `rxdiagram`, imported as `diagram`. Declare concrete
classes `diagram.document`, `diagram.result` and `diagram.diagnostic` before
dependent signatures. Publish these factories/methods directly; no Rexx facade
or numeric pointer API. The proposed initial signatures are:

| Receiver / factory | Arguments | Return and behavior |
| --- | --- | --- |
| `.diagram..document()` | none | New mutable document, initially empty. |
| `document.add_node` | `id=.string,label=.string,width=.float,height=.float` | `.int` status; add a measured rectangular node with standard `west`/`east` ports. |
| `document.add_edge` | `id=.string,source=.string,source_port=.string,target=.string,target_port=.string` | `.int` status; add an edge using existing node IDs and declared port names. |
| `document.set_edge_style` | `id=.string,style=.string` | Returns status. Sets the line and any arrowhead to `default`, `accent`, `muted` or `warning`. |
| `document.set_edge_clearance` | `id=.string,points=.float` | Requests 8 to 512 pt from the centreline to unrelated node boxes for an ordinary node-to-node edge. Returns status. A blocked request produces a routing diagnostic at layout or reroute. |
| `document.set_edge_palette` | `accent=.string,muted=.string,warning=.string` | Returns status. Sets three `#RRGGBB` strokes for future drawings. `set_theme` controls the default stroke. |
| `document.layout` | none | `.diagram..result`; success or an initialized failed result with diagnostics. |
| `document.last_result` | none | `.diagram..result`; last successfully published snapshot, or `no_result`. |
| `document.diagnostic` | none | `.diagram..diagnostic`; snapshot of the latest document operation. |
| `document.close` | none | `.int`; idempotent close shared by all aliases. |
| `result.status`, `result.svg`, `result.geometry` | none | `.int`, counted UTF-8 SVG `.string`, versioned JSON `.string`, respectively. |
| `result.diagnostic` | none | `.diagram..diagnostic`; immutable operation diagnostic. |
| `result.compare_graphs` | `other=.diagram..result,title=.string,first=.string,second=.string,note=.string` | Returns a new immutable `.diagram..result` with paired views. Supply an empty title or note to omit it. |
| `diagnostic.code`, `diagnostic.operation`, `diagnostic.object_id`, `diagnostic.message` | none | `.int` code and three counted UTF-8 `.string` fields. |

Codes are `0` success, `-1` invalid input, `-2` closed document, `-3` backend or
geometry failure, `-4` resource failure and `-5` no previous result. Expected
validation/backend errors use statuses/diagnostic objects. Uninitialized method
receivers retain RXPA's ordinary guard. Failure to construct/publish a valid
return value raises `failure`; C++ exceptions never cross the C ABI. Failed
result SVG/geometry are empty. No result/diagnostic factory or close is needed.

Document copies alias one VM-owned mutable resource. Mutations and diagnostics
are shared; closing any alias closes that resource. Result and diagnostic copies
share immutable owned snapshots, independent of later edits and document close.
Finalizers release the payload's owner/session, never a TLS current-session
pointer. Copy hooks retain once and release that reference if payload install
fails. Keep the owning session alive until its last resource is finalized.
Factory failure must clear reused return payload state safely. Require counted
string-view/publication host services and checked object typing; raw VM handles
remain borrowed call-local values and are not transferable between workers.

Validate an edit completely before committing it. Failed edits leave model and
last successful result intact. Compute layout, routing, serialization and RXPA
publication into temporary owners; replace `last_result` only after successful
publication. Layout/publication failure preserves that snapshot. Close releases
mutable model data; existing snapshots and `last_result` remain readable.

Compare two completed flat graph snapshots, even after closing their source
documents. Use the same theme, font, connector style and spacing. At least
one node ID must match. All shared boxes must have the same sizes and
relative positions. The provider translates the two layouts as a whole
and prefixes IDs with `before.` and `after.`. A heavier line marks a visible
relationship that was added, removed or changed endpoints or arrowhead.
Incompatible inputs and copy that cannot fit return a failed result with
a diagnostic. Both original snapshots remain readable.

### Geometry, text and routing contract

Use double logical points, x right/y down, fixed origin, rectangle top-left
positions and supplied sizes. Convert Graphviz center/y-up output privately;
the SVG viewBox may frame the output without rebasing exported geometry.
Each artifact auto-fits that geometry with a margin. Changing graph bounds can
therefore change a pinned object's apparent pixel position or scale between
previews even while its world coordinates remain exact. Pins and deltas apply
to exported logical coordinates; a viewer needing stable screen placement keeps
its viewport separately rather than treating auto-fit pixels as world geometry.
JSON schema version 1 contains units/orientation, bounds, nodes with IDs, labels,
rectangles and named port positions, and edges with endpoint IDs/ports and
ordered point arrays. Do not expose Graphviz records or its JSON schema.

IDs are nonempty case-sensitive UTF-8 strings, unique within their node/edge
kind, at most 256 bytes. Labels are single-line UTF-8, at most 4096 bytes.
Reject invalid UTF-8, embedded NUL and XML-forbidden controls explicitly; labels
also reject LF/CR to enforce a single line. Do not truncate. The caller supplies
measured label/box sizes; the example uses modest
labels fitting its boxes. Use counted input/output services, XML escaping for
SVG text/attributes and proper JSON string escaping. Generate backend/SVG IDs
from internal indices, with escaped application IDs in data attributes/JSON.

Limit this slice to 128 nodes and 256 edges. Require finite positive dimensions
no greater than 100000 points, valid existing endpoint IDs and `west`/`east`
ports; reject self-edges and unknown ports. `west` and `east` are the middle of
the corresponding box sides. Route endpoints match those positions; the source's
next-minus-first vector and target's penultimate-minus-last vector point outward
from their selected sides. The routing waypoints form a finite orthogonal path
that avoids unrelated node rectangles with eight-point clearance by default.
With `set_edge_clearance`, the provider checks the jointly routed path
first. Only a deficient path is rerouted with wider obstacles. The other
paths retain their coordinates. The requested margin also constrains curve
smoothing. It applies to ordinary edges between nodes and does not change
connector spacing, reporting groups or shared trunks. A rerouted path may
approach another connector, so inspect the other paths after an edit.
Terminal escape/entry segments may cross their own node's clearance region.
Validate these postconditions independently with a 1e-6-point geometry tolerance;
report the failing edge/node ID rather than publishing an invalid route.

Graphviz entry/cleanup/error-handler operations stay globally serialized.
Layout/routing objects are temporary per computation; all snapshot geometry,
SVG and JSON are owned before backend cleanup. Render simple boxes, centered
node labels and directed connectors; no external images or GUI are needed.

### Example, build boundary and selected checks

`examples/rexx/layout_lab.crexx` imports `diagram` and `rxfnsb`, constructs the
native document, adds `client`, `api`, `worker`, `cache`, `db`, `audit` and their
dependency edges through east/west ports, checks status, lays out and uses normal
Rexx file I/O to write `diagram.svg` and `diagram.json`. It must also demonstrate
that its result remains readable after document close. Outputs are transient;
maintained source inputs and expected geometry checks are the retained assets.

Add package-local CMake integration behind `BUILD_REXX_DIAGRAM=OFF`; enabling it
requires external Graphviz and libavoid and does not fetch dependencies or alter
core defaults. Reuse RXPA provider helpers for dynamic/static artifacts and
metadata; the first consumer uses the dynamic provider. Initial development
qualification targets the available macOS ARM64 host only. Record the evaluated
configuration with Graphviz 15.0.0 (`libgvc` pkg-config) and libavoid/VPSC source
commit `840ebcff20dbba36ad03a2160edf7cbaf9859984`. Accept explicit local include
and library inputs for libavoid/VPSC; do not require a global install or libavoid
pkg-config file. STEP06.5 covers local source installation on the first two
platforms. Binary redistribution and release qualification have separate gates.

The execution worker owns one normal component build and one VM's end-to-end
`rxc`/`rxas`/`rxlink`/`rxvm` consumer. Maintained checks cover independent documents,
repeated layout, copy/alias/close behavior, immutable snapshot lifetime, payload
finalization, invalid dimensions/references/ports/text, long counted output,
escaping, failure preservation, route endpoints/directions and clearance.
Native ownership checks are focused on this provider; no whole-repository QA is
commissioned. Review coherent provider source and first representative RXAS
before broadening; the wider acceptance criteria stay open.

Owned files: package `CMakeLists.txt`; `native/diagram_engine.hpp` and
`.cpp` for model/layout/routing/rendering; `native/diagram_rxpa.cpp` for bindings
and payload/session lifecycle; `examples/rexx/layout_lab.crexx`; maintained
`tests/diagram_slice.crexx`, a geometry/output checker and package-local test
driver; this README. One optional root CMake registration is the only edit
outside the package. No SDK, compiler, VM or shared-runtime source was changed.

## STEP04.1 contract: pluggable positioning and exact edits

**Status: implemented and locally qualified under the selected normal Debug checks.**
This development increment serves parts of AC04/AC06/AC07. It adds native
`dot`/`neato` and a Rexx-authored DAG positioner behind one typed interface,
same-input comparison, exact move/pin/reroute and seeded reflow. STEP04.3
through STEP04.5 extend this contract with relations, preferences and child objects.
Reuse the existing local dependencies, Debug tools, one VM and shared router/
renderer; no SDK, compiler, VM, Java/ELK or additional solver work is planned.

### Positioner and snapshot API

Declare native interface `diagram.positioner` with `name()=.string`,
`capabilities()=.int` and
`position(input=.diagram..layout_input)=.diagram..positions`.
Native `.diagram..dot_positioner()` and `.diagram..neato_positioner()` implement
it through RXPA `ADDINTERFACE`/`ADDIMPLEMENTS`. The Rexx class
`.diagram_positioners..layered_positioner()` implements the identical contract;
there is no JSON parsing or native forwarding implementation of its algorithm.

| API addition | Contract |
| --- | --- |
| `.diagram..layout_settings(seed=.int,use_previous=.boolean)` | Immutable settings; seed in 1..2147483647. Deterministic algorithms record but do not use the seed. |
| `document.capture(settings=.diagram..layout_settings)` | Immutable `.diagram..layout_input` containing document identity, model revision, measured graph, working previous positions, hard pins and settings. |
| `input.node_ids`, `input.widths`, `input.heights` | Copied `.string[*]` / `.float[*]` arrays, one-based in Rexx, stable insertion order. |
| `input.edge_sources`, `input.edge_targets` | Copied `.int[*]` arrays of one-based node indices for node-to-node edges. STEP04.6 adds owner and port IDs for every edge. |
| `input.previous_x`, `input.previous_y`, `input.pin_x`, `input.pin_y`, `input.pinned` | Copied arrays aligned with node IDs. `pinned()` reports 1 for any pinned axis and 0 otherwise. `pin_axes()` gives the individual bits. Missing previous geometry uses zero-filled arrays and `has_previous()=false`. |
| `input.document_id`, `input.revision`, `input.seed`, `input.use_previous`, `input.has_previous`, `input.has_cycles` | Immutable scalar getters: string identity, integer revision/seed and booleans. |
| `.diagram..positions(input=.diagram..layout_input,algorithm=.string,capabilities=.int)` | Mutable candidate bound to that exact input/settings snapshot; no pointer/identity lookup registry. |
| `positions.set(id=.string,x=.float,y=.float)` | `.int`; one finite top-left position per known node ID. Unknown/duplicate IDs or invalid coordinates make the candidate fail explicitly. |
| `positions.point(id=.string)` | Independent `.float[*]` array containing the assigned top-left `x` and `y` for the node. Returns an empty array for an unknown or unassigned ID, or for a failed candidate. A point can be read before reflow. |
| `positions.reject(object_id=.string,message=.string)` | `.int`; explicit unsupported diagnostic for an algorithm/combination it cannot handle. |
| `positions.status`, `positions.diagnostic` | Integer status and immutable diagnostic; failed candidates cannot be published. |
| `document.reflow(input=.diagram..layout_input,positions=.diagram..positions)` | Shared validate/route/render finish, returning `.diagram..result`. Existing `layout()` remains default fresh `dot` placement. |
| `document.move(id=.string,dx=.float,dy=.float)` | `.int`; exact delta on complete working geometry, validating non-overlap before commit. Moving a pinned node also moves its anchor. |
| `document.pin(id=.string,x=.float,y=.float)`, `document.unpin(id=.string)` | `.int`; set/remove two-axis anchor intent without moving working coordinates. Allowed before first layout; contradictory pinned rectangles fail. Reroute requires working coordinates to match anchors; reflow enforces them. |
| `document.reroute()` | `.diagram..result`; route/render current complete working positions with no positioning step and no movement of other nodes. |

The caller performs `capture -> positioner.position(input) -> reflow(input,
candidate)`. Positioner calls are ordinary typed calls outside Graphviz/libavoid
locks; no per-node callback enters a solver and no VM handle is retained.
An algorithm may call native candidate setters while it runs in Rexx, bounded
by the existing 128-node limit. This uses existing RXPA arrays/member bindings.
Inputs/settings/results remain immutable owned values; candidate copies alias
their builder, while finish copies accepted positions into an immutable result.

Capture **one** input and use it for all three comparison candidates, regardless
of which alternative result was published first. Finishing a layout changes the
last result/working geometry but not topology/pin revision. Actual node/edge,
move/pin/unpin edits advance revision; no-op edits do not. Reflow checks open
state, source identity, revision and the candidate's exact input binding after
the algorithm returns. A foreign document with identical IDs is still foreign.
Reentrant edits/close, escaping signals and failed finish preserve the previous
valid result. Getters preserve the underlying operation diagnostic as before.

Candidate completeness, finite bounded coordinates, node non-overlap and every
exact pin are checked before routing. Retain the eight-point routing contract.
Positions are bounded to +/-100000000 points and checked at 1e-6-point tolerance.
Never clamp an overlapping node or silently relax a pin. Unsupported profiles
use code `-6`; stale/foreign/incompatible inputs use `-7`; malformed candidates
use `-1`. All failures are transactional, including result publication failure.

### Capabilities, algorithms and comparison

Capability bits are cycles=1, requested previous-position seeding=2, hard pins=4,
seed-sensitive layout=8. `use_previous=true` requires complete previous geometry
and the corresponding capability. A supplied seed is recorded for every
algorithm; `seed_used=false` is explicit for deterministic unseeded algorithms.
Fixed-seed checks establish repeatability on the selected build. A seed option
being applied/consulted does not promise a particular RNG-call count or that
different seeds always produce different layouts.

| Positioner | Capabilities and behavior |
| --- | --- |
| `dot` | 1: directed cycles supported; fresh layered placement. Refuse hard pins and requested previous-position seeding explicitly. |
| `neato` | 15: cycles, previous-position seeds, exact pins and explicit random seed. Use `neato-major` without hard pins and `neato-KK` with any hard pin, bounded by `maxiter=1000`; independently validate final anchors and non-overlap. |
| Rexx layered | 0: deterministic DAG Kahn order/longest-path ranks, insertion-order stacking, measured widths/heights; 72-point layer gap and 36-point vertical gap. Explicitly refuse cycles, pins or requested previous-position seeding. |

The Rexx algorithm owns its actual placement loops. Shared finish owns all
geometry validation, libavoid routing and rendering for every positioner.
The neato profile is selected deterministically from hard-pin presence, not by a
hidden retry. Graphviz's [KK and majorization paths](https://gitlab.com/graphviz/graphviz/-/blob/15.0.0/lib/neatogen/neatoinit.c)
are separate; the pinned KK profile avoids majorization's centering/precision
effects. Input points/inches and y orientation, `notranslate`, normalization,
aspect and overlap behavior remain controlled by the adapter. It performs no
translation fitting, rotation, scaling or individual-node clamping. The same
1e-6 pin, bounds and non-overlap checks run before routing and metrics.
Manual candidate flow uses the same builder/finish path, can preserve an exact
pin, and is followed by a `neato` reflow proving that anchor persists. A manual
move is exact geometry, not a soft preference or force-directed objective.

Extend JSON with algorithm/profile/capabilities, seed and seed-used flag, previous-seed
setting, document identity/revision and metrics: bounds area, route length,
bend count and summed node movement from the captured previous geometry (or an
explicit unavailable flag). Comparisons use identical content/settings/input;
report feature fit and visible results without a blanket winner or performance
claim. Existing geometry fields remain available to consumers.

### Selected checks and source ownership

Keep STEP03 consumer/lifecycle coverage valid. Add one comparison/edit fixture
and independent checks for same-input provenance, all three real interface
implementations, repeatability with fixed settings, exact move/no-other-movement,
pin/unpin and pin-preserving neato reflow, route directions/clearance, stale/
foreign/partial/duplicate/overlapping candidates, unsupported combinations and
signal/reentrant-close preservation. Review coherent engine/interface source and
first representative RXAS early; execution remains owned by the Sol 6 worker.
This is component QA on the existing local configuration, not milestone QA.

Native owner: this README, engine/provider, package CMake and driver. Rexx owner:
`rexx/diagram_positioners.crexx`, comparison/edit examples, fixtures and independent
Python oracle. The selected component checks cover this contract, including
fractional two-anchor reflow. Stable AC01–AC09 and STEP01–STEP06 remain; completion
of STEP04.1 does not close the wider STEP04/AC04/AC05 outcomes.

## STEP04.2 contract — connector styles

`document.set_connector_style(style=.string)` returns an integer status and
selects `square` (the default), `rounded` or `flowing` for subsequent
`layout`, `reflow` and `reroute` results. The selection belongs to the
document's rendering preferences. Captured positioning inputs and previously
returned results remain valid. An unknown style returns `-1` and preserves the
previous selection and result. A closed document returns `-2`.

For a document that already has positions, select a style and reroute.

```rexx
status = document.set_connector_style("flowing")
if status \= 0 then return status
result = document.reroute()
```

All styles start from the same libavoid route. Square draws its orthogonal
segments. Rounded replaces a right-angle turn with a cubic of up to 12 points
in radius. Flowing can span two opposing turns with one cubic, leaving
straight runs at the ports. Each style meets the same named ports with their
specified directions. Only the straight exit and entry
at their own endpoints may use the eight-point node buffer. The fitter bounds
each cubic by its control points and subdivides it when those bounds overlap a
buffer. If it cannot prove clearance, it tries local rounded bends and keeps
any tight turn square. This lets a single edge combine curves and straight
segments around different obstacles. Straight connections stay straight.

Version 1 JSON adds the top-level requested `connector_style` and an edge
`path` containing absolute commands `["M",x,y]`, `["L",x,y]` and
`["C",cx1,cy1,cx2,cy2,x,y]`. The SVG uses the same commands. Orthogonal
`points`, route length and bend count continue to describe the routing
waypoints. The [Rexx comparison](examples/rexx/compare_positioners.crexx) pins
Worker and moves Audit into the original Worker → Database path. The independent
checker intersects each drawn path with the node rectangles before and after
the edit, checks the port directions and pin, and verifies that every other
node retains its position.

## STEP04.3 contract — refining a layered layout

Start from a document with resolved positions. `document.add_above(id,upper,lower,gap)`
records a named hard equality. The upper and lower rectangles have the same
horizontal centre, and the distance from the upper rectangle's bottom to the
lower rectangle's top is exactly `gap` logical points. Constraint IDs are
case-sensitive and unique within the document's set of up to 256 relations.
The two nodes must exist and the gap must be finite and nonnegative. A relation
may be registered before positioning. `document.remove_constraint(id)`
removes that intent. Both edits use the usual status, revision and stale-input
rules. Version 1 geometry includes the named constraints in each successful
snapshot.

`document.refine()` returns a result using the current working positions.
Solve connected above relations together. Exact pins take priority. Otherwise
keep the lower reference at its current position (for several references, use
stable document order). Isolated unpinned nodes keep their positions. Report
incompatible relations, pins or an overlap at the chosen placement with their
IDs. Publish geometry only after validating all constraints and rerouting
with the selected connector style. Manual moves may leave a pending relation;
plain reroute and ordinary reflow validate it, and refine resolves it. A
failed refinement preserves working positions and the last successful result.

```rexx
status = document.pin("api", api_x, api_y)
if status \= 0 then return status
status = document.add_above("cache-above-worker", "cache", "worker", 36.0)
if status \= 0 then return status
result = document.refine()
```

The public Rexx example starts with the original dot positions and pins API.
Compare all node deltas, changed route IDs and proper crossings of the square
connectors before and after adding the 36-point Cache-above-Worker relation.
Also start from a deliberately nudged Cache to exercise an actual correction.
Use one viewport for the paired diagrams. Check unequal widths, chained
relations, conflicting IDs, removal and snapshot preservation in the local
component suite. STEP04.4 adds weighted placement and STEP04.5 adds containers.

## STEP04.4 contract — soft placement preferences

Use the existing positioner interface for an adjustable request. The RXPA
factory `.diagram..preferred_positioner(node, x, y, weight)` specifies a
node's desired world-space top-left position in points and a finite,
nonnegative weight. Both target coordinates use the existing world range
of ±100,000,000 points. Call `position(input)` on a capture with previous positions
enabled, then publish through the usual `document.reflow(input, candidate)`.
Reusing one capture gives each alternative the same starting positions,
pins, relations and movement cost. Rerouting preserves the published positions.

First satisfy the hard pins and above relations as in `refine()`. A free
group connected by above relations can translate as a unit. Each member has
unit resistance to movement from this hard solution. For a group of size
`n` and preference weight `w`, translate by `w / (n + w)` of the vector
from the requested node to its target. This minimises the sum of squared
member movements plus `w` times squared target distance along the permitted
translation. A group with a hard pin stays fixed. Limit translation at the
world bounds or the first rectangle contact that would lead to overlap
along the movement direction. Other groups keep their hard solution. The
common finish stage separately checks connector routing and its eight-point
clearance, and preserves the last result on failure. The `layout.preference`
object in the result JSON records the node ID, desired point, weight and
remaining straight-line distance to the target.

```rexx
input = document.capture(.diagram..layout_settings(17, 1))
weak = .diagram..preferred_positioner("worker", worker_x + 30.0, worker_y, 1.0)
strong = .diagram..preferred_positioner("worker", worker_x + 30.0, worker_y, 8.0)
weak_result = document.reflow(input, weak.position(input))
strong_result = document.reflow(input, strong.position(input))
```

In the service example pin API, keep Cache centred 36 points above Worker,
and capture the original dot positions once. Set Worker's target 30 points
to the right. Compare the original with weight 1 (weak) and weight 8 (strong)
on a single viewport. Inspect per-node movement and changed connector paths
against the original. Check a pinned target, a blocked request, invalid input
and repeated evaluation from the same capture in the local component suite.

## STEP04.5 contract — child objects and container movement

`document.add_container(id,label,padding)` declares a named frame.
`document.set_parent(child,parent)` assigns a node or container to one
container, preserving current world positions. An empty parent ID detaches
the child to the root. Container and node IDs share a namespace. Reject
unknown IDs, self-parenting and cycles. Membership is captured with the
graph and advances its revision when changed. A Rexx positioner can read
`input.node_parents()` in node order, and `input.container_ids()`,
`input.container_parents()` and `input.container_padding()` in container
declaration order. The parent arrays use an empty string for a root object.
You can assign several children consecutively. The enclosing geometry is
checked when moving objects or publishing the resulting layout.

Size each frame to the union of its direct children with the given padding
on each side and a further 20-point title band at the top. Nested frames
are measured from the inside out. A fitted frame needs a child before
publishing geometry. An optional `document.set_container_extent(id,x,y,width,height)`
gives a frame minimum world bounds, including its title band. The frame
encloses the union of those bounds and its padded children, so empty lanes
remain visible. Moving the frame translates its minimum extent as well as
its descendants. Snapshots and replay retain the `minimum_extent` rectangle.
Frames must fit
the world coordinate range and may enclose only their descendants.
`document.move(container,dx,dy)` translates every descendant exactly once.
Child offsets are measured from the immediate frame's top-left. A nonzero
group move that changes a pinned descendant coordinate fails. Validate the move
before committing it, preserving the last successful snapshot on failure.

Route connectors through the existing named child ports. The boundary of
an endpoint's ancestor frame is traversable. Unrelated frames act as
obstacles. STEP04.6 adds frame ports and STEP04.7 adds automatic cluster
placement. Emit frame bounds, parent IDs and local positions alongside
world geometry, and draw labelled frames behind their children. With frames
present, the JSON includes a top-level `containers` array. Each node and
frame has a `parent` ID (null at the root) and a `local` coordinate pair.

After the initial dot placement, API pin and above relation, the example
groups the children at their existing positions.

```rexx
call require document.add_container("service", "Service", 12.0) = 0, "add Service"
call require document.set_parent("worker", "service") = 0, "group Worker"
call require document.set_parent("cache", "service") = 0, "group Cache"
before = document.reroute()
call require document.move("service", 24.0, 60.0) = 0, "move Service"
after = document.reroute()
```

In the existing dot example, pin API, preserve the Cache-above-Worker
36-point gap and group both in Service. Move only Service by (+24,+60)
points, then reroute. Compare the two actual renders in a common viewport,
including frame and child deltas, child ports, changed route IDs and
crossings. Check nested translation, invalid membership, pins, overlap,
and routing around an unrelated container in the package component suite.

## STEP04.6–STEP04.8 contracts

**STEP04.6 — Named frame ports (AC05).** Declare a port with
`document.add_port(frame,name,side,fraction)`. The fraction ranges from zero
to one along a west/east edge from top to bottom, or a north/south edge from
left to right. Use the same `add_edge` endpoint ID and port-name arguments
for nodes and frames. Fit frames before resolving their ports. Report the
world point, side and fraction in owned geometry, draw the named attachment
and enforce the outward direction and clearance on the actual route. Verify
frame movement, nested boundaries, invalid ports and snapshot preservation.
Keep node-only Rexx positioners' graph indices valid and expose the original
endpoint identities separately for compound-aware consumers.

For an external edge the terminal segment meets the frame from the outside.
An edge from a frame to its own descendant uses the inner face and stays
inside the enclosing rectangle. Each approach has an eight-point straight
run. Child nodes retain their ordinary east and west ports. Frame ports
appear under `containers[].ports[name]` with `side`, `fraction` and world
`point`. The corresponding SVG circle carries `data-frame` and `data-port`.
Capture methods `edge_ids()`, `edge_source_ids()`, `edge_target_ids()`,
`edge_source_ports()` and `edge_target_ports()` cover every edge in insertion
order. `edge_sources()` and `edge_targets()` give one-based indices for
node-to-node edges. The supplied Rexx DAG positioner diagnoses frame endpoints.

**STEP04.7 — Automatic compound placement and adjustable refinement (AC04,
AC05).** Start grouped diagrams with native dot clusters. Preserve measured
leaf boxes and fit owned frames. Reject unsupported placement combinations
explicitly. On resolved positions support x/y pins, centre alignment,
ordered minimum edge separation, and weighted preferred edge lengths in
addition to the existing exact move, full pin, above and soft target.
Hard constraints take priority over soft forces. Expose adjustable movement
resistance, validate hard postconditions and publish only fully routed
geometry. Check a numerical spring example, pin/constraint conflicts,
compound initial placement, and the previously qualified operations.

Native dot builds nested Cgraph clusters. During ranking, a frame endpoint
uses its first descendant node in document order. The router attaches to the
declared frame port after measuring the actual frame. The placement profile
in JSON is `dot-clusters`. Dot reserves padding and title space with a
symmetric cluster margin. [Graphviz cluster margins](https://graphviz.org/docs/attrs/margin/)

| Rexx document method | Effect |
| --- | --- |
| `pin_axis(node,axis,value)`, `unpin_axis(node,axis)` | Fix or release the world x or y coordinate. The other axis retains its state. `input.pin_axes()` reports x as 1, y as 2 and both as 3. |
| `add_alignment(id,axis,first,second)` | Match the node centres along x or y. |
| `add_separation(id,axis,first,second,gap)` | Keep at least the requested edge-to-edge gap, with the second node to the right or below the first. |
| `add_edge_length(id,edge,length,weight)` | Prefer a centre-to-centre distance for a node-to-node edge. Zero weight disables the spring. |
| `set_movement_weight(node,weight)` | Set the positive resistance to displacement from the captured node position. Default 1. |
| `remove_constraint(id)` | Remove a named above, alignment, separation or edge-length request. |

Use lowercase `"x"` or `"y"` and measure distances in points. Apply the
requests with `refine()` after initial layout. The solver balances squared
displacement and weighted squared preferred-length errors while enforcing
hard pins and relations. It starts from the current positions and makes
bounded, deterministic local improvements. Infeasible hard requests, failure
to converge, overlapping boxes or an unroutable result return diagnostics
and preserve the last published geometry. Exact `reroute()` checks hard
constraints at the working coordinates. JSON retains the historical full-pin
`pinned` field and adds `pin_axes` for a partial pin. The [controlled layout example](examples/rexx/controlled_layout.crexx)
applies the public methods to reserve a channel between Worker and Database.

**STEP04.8 — Visual inspection and repeatable edits (AC06).** From the moved
Service diagram, a human and a vision-capable LLM each specify edits by
stable ID. Replay each from the same baseline through the public Rexx API,
reroute and compare emitted SVGs at one scale. Include frame-port movement
as a separate pair. Show actual node and route changes, crossings, bends
and route length. Verify repeatable geometry and ID mapping. STEP05 authoring
extensions and STEP06 Mermaid and delivery qualification retain their own gates.

The comparison target writes `slice/compare/visual-edit-comparison.html`.
Its two editing cases start at the moved Service layout. The human request
opens space to the right of Service by moving `db` right. The LLM request
aligns `db` and `audit` with the child rows by moving them down. The third
pair shows an edge ending on `service.request` through a frame move.
The [Rexx example](examples/rexx/compare_positioners.crexx) accepts additional
`ID DX DY` triples for an independent replay from the same baseline. For
example, from the package directory with the prepared tool directory in
`CREXX_TOOLS`:

```sh
build="$PWD/cmake-build-debug"
mkdir -p "$build/slice/custom"
CREXX_PROVIDER_PATH="$build/bin" "$CREXX_TOOLS/rxvm" "$build/slice/compare_positioners-linked" \
  -a "$build/slice/custom" db 36 0
```

## STEP04.9 contract — gap-aware connector spacing

`document.set_connector_spacing("adaptive")` lets parallel orthogonal segments
spread towards a 12-point centreline gap. Libavoid finds neighbouring segments
in each horizontal or vertical channel and reduces their separation where the
channel cannot accommodate the target. Each routing pass uses the current
positions, obstacle buffers and ports. Runs that meet at a single port can
still share their final approach. The selected connector style is drawn on
the resulting orthogonal routes.

```rexx
status = document.set_connector_spacing("adaptive")
if status \= 0 then return status
result = document.reroute()
```

`"compact"` selects the original 4-point target and is the document default.
An unknown mode returns `-1`, and a closed document returns `-2`. Switching
modes preserves captured positioning inputs and previously returned results.
Each new geometry snapshot records its mode in `connector_spacing`.

## STEP05 contract — Rexx authoring and appearance

A Rexx shape registers its measured box, named attachment points and a drawing
in local coordinates through the public document API. A separate Rexx reader
turns a small line-oriented format into document operations. Both extensions
run before placement. The existing dot, refinement and routing layers consume
measured boxes and ports, and the renderer places each drawing in its resolved
box. Rectangular bounds provide conservative routing obstacles.

The [Service diagram](examples/service.diagram) keeps Worker and Cache inside
Service. Its [cylinder](examples/rexx/service_shapes.crexx) declares two west
ports at 25% and 75% of its height. The close-up compares both edges arriving
at the midpoint with Cache entering the upper port and Worker entering the lower.
The Daylight and Midnight renders use identical port assignments and coordinates.

### Author a text diagram

Copy the [Service source](examples/service.diagram) and use the
[graph declarations](examples/authoring.md#routed-graphs-and-object-snapshots)
to edit shapes, paint, ports, positions and constraints. The Level B
[text reader](rexx/diagram_text.crexx) returns a laid-out document or
reports the file, line and reason a declaration failed.

### Register another shape or format

Implement the [shape interface](rexx/diagram_shapes.crexx) in a Rexx class.
`name()` supplies the token used by the reader. `add_to(document,id,label,fill,stroke)`
adds the measured node, declares any ports, sets its drawing and returns the status.
Register the instance with `shape_registry.add()`. The
[Service consumer](examples/rexx/service_authoring.crexx) registers its cylinder
alongside the library rectangle. A different Rexx format reader can use the
same registry and document methods.

- `document.add_port(owner,name,side,fraction)` attaches a named port to a node
  or frame. Fractions run left to right along north/south sides and top to
  bottom along west/east sides. Leaf nodes retain the built-in `west` and
  `east` midpoints. Leaf port coordinates appear in `nodes[].ports[name]`.
- `document.set_node_drawing(id,shape,outline,detail,fill,stroke)` accepts
  space-separated absolute `M x y`, `L x y`, `C x1 y1 x2 y2 x y` and `Z`.
  Each path accepts up to 4,096 bytes. Endpoints and control points use
  unit-box decimal coordinates. The outline
  is filled and stroked. The optional detail path is stroked. The shape author
  places ports on a visible boundary that meets the measured box. The SVG and
  JSON carry the shape identity and its drawing. Changing the drawing advances
  the model revision and preserves working positions for rerouting.
- `document.set_theme(canvas,frame_fill,frame_stroke,connector,text)` applies
  diagram paint on the next render. Captured positions and published snapshots
  remain valid. The ordinary document starts with its original appearance.
- `document.set_typeface(family)` selects an available family from
  `document.fonts()`. Pass `system` to restore the provider's system stack.
  Theme changes preserve the family. A fresh layout sizes omitted graph
  widths using the selected font and preserves explicit dimensions.

### Choose fonts and wrap graph labels (STEP16.3b.1)

Run `crexx-diagram fonts` for the default and the list of families. Each
entry reports its name, source (bundle or host), resolved family and
availability. The application defaults to IBM Plex Sans for shared graphs.
The [private font set](fonts/README.md) also includes IBM Plex Sans Condensed,
Serif and Mono. Use `--font 'Times New Roman'` to request an installed face.
An unavailable or unknown family produces an error. Individual characters
can still need fallback. Check `label_run.faces` on the actual node.

In [Referral](examples/referral/wrapping.diagram), `width=124 wrap=balanced`
holds the width and lets the height grow. See the [authoring guide](examples/authoring.md#wrap-a-graph-label)
for the three policies. In a library client, style the document first.
`diagram_drawing..wrap_label(document,label,width,policy)` uses
`document.label_width(text)` for the shaped run and returns the label with
selected spaces replaced by line feeds. An empty result on a nonempty
label signals an invalid policy or too many lines. Measure the block with
`document.label_height(lines)` and use `diagram_drawing..automatic_height`
if the height is free. Add the node with its original wording and apply
`document.set_label_lines(id,lines)` before layout. The provider checks
that replacing line feeds with spaces recovers the original label.

Wrapped nodes keep `label`, `wrapped_label` and the measured lines in
`label_run.lines`. Review `label_fit.wrapped` and the overflow findings in
`preflight` before drawing. SVG and Canvas retain the chosen lines, but
the viewer can substitute fonts. Check the target export at delivery size.

### Inspect a retained drawing (STEP16.3a)

Run `crexx-diagram preflight GRAPH --width 640` to inspect the layout before
the first SVG request. See the [Referral example](examples/alpha-assess.md#check-labels-before-drawing).
The same cREXX queries work with an RXPA result and with saved geometry.

```rexx
/* Import diagram, diagram_drawing and rxjson. result is a successful layout. */
scene = diagram_drawing..from_result(result)
say scene.node("db")
say scene.port("db", "from-cache")
say scene.path("worker-db")
say scene.text_fit("db").evidence()
saved = result.geometry()
reopened = .diagram_drawing..drawing(.rxjson..jsondocument(saved))
say reopened.text_fit("db").status()
```

The result owns the frozen draw order, routes and text. It survives
document edits and close. `result.svg()` paints that snapshot on request.
The Rexx reader indexes nodes and edges by ID. Check `scene.valid()` first.
Unknown geometry queries return an empty string. A text query returns
`pass`, `fail` or `unmeasured` with a reason for unavailable evidence.

The geometry's `drawing` object records the text engine, family, size and
weight. Each centred node's `label_run` includes the resolved families,
baseline, logical bounds and ink bounds in world points. Fit checks both
bounds against the box. The same service measures connector captions for
placement. This stage excludes custom text runs, clipping, occlusion and
final pixel contrast. Redraw old geometry to obtain missing measurements.

### UML objects and sequences (STEP05.1–STEP05.2)

The [Service object snapshot](examples/service.objects) declares four named
instances with underlined headings and slot rows. Plain links are ordinary
port-to-port graph edges with arrowheads disabled. Dot arranges the objects.
[Object authoring](examples/authoring.md#object-cards) ·
[UML instance specifications](https://www.ibm.com/docs/en/dma?topic=diagrams-instance-specifications-in-uml)

The [cache-miss interaction](examples/service.sequence) shows API's
`assemble` self-call as a loop from the outer execution bar to the darker
bar on its right. The Cache write leaves that inner bar. After the Cache
acknowledgement, the dashed `assembled` reply returns control to the outer
bar. In geometry JSON the inner bar has ID `activation-assemble` and owner
`api`. [Sequence authoring](examples/authoring.md#sequences) ·
[UML sequence notation](https://developer.ibm.com/articles/the-sequence-diagram/)

The public document methods used here are:

- `add_node_text(node,id,text,x,y,align,style)` places a named single-line
  run at unit-box coordinates on the node. Alignments are `start`, `middle`,
  and `end`. Styles are `normal`, `heading`, and `underline`. Providing text
  runs replaces the default centred label. Runs are clipped to the measured
  box and follow the node on every render. JSON `nodes[].texts` records both
  the local anchor and resolved point.
- `set_edge_head(edge,head)` selects `none`, `filled` (the default), or
  `open`. The existing obstacle router still owns this edge's path.
- `add_span(id,source,sx,sy,target,tx,ty,label,line,head)` draws a straight
  line between two node-relative offsets in **points** from the top left.
  A lifeline uses the same owner at both ends. Line styles are `solid`,
  `dashed`, and `guide` (a finer, lower-opacity dashed line for reference
  geometry). The optional caption is centred above the midpoint. Spans use the
  selected theme, follow their owners, and can cross other lines or boxes.
  An authored span retains its own ID, owner IDs, offsets and world endpoints
  in `spans[]`.
- `set_span_style(id,style,axis)` selects a straight line, one elbow, or a
  cubic arc using `straight`, `elbow` or `curved`. The first leg or tangent
  follows the `horizontal` or `vertical` axis. Aligned endpoints give a
  straight path. An explicitly styled span exports its requested style,
  axis and rendered `path` commands alongside the world points. Fixed
  self-call loops have their own geometry.
- `set_span_caption_offset(id,dx,dy)` shifts the caption from its computed
  baseline in world points. The offset follows the caption when its owners
  move. Its value and the resulting label position are available in JSON.
- `set_span_stroke_width(id,width)` sets the stroke width in points. Supply a
  positive finite width up to 1000. Solid and dashed spans default to 1.5 pt
  and guides to 1 pt. A custom width is recorded in `spans[].stroke_width`
  and can be replayed using the `span-stroke-width` edit.
- `add_loop_span(id,owner,sx,sy,tx,ty,reach,label,line,head)` uses two local
  endpoints on the same node. Its two bends sit `reach` points to the right of
  the farther endpoint. The endpoints must differ in height and reach must
  be positive. SVG and `spans[].points` expose the same four-point path.
- `add_anchored_box(id,owner,x,y,width,height,fill,stroke)` attaches a
  rectangle to the owner's top left in points. Supply a positive size and
  `#RRGGBB` colours. JSON `anchored_boxes[]` records the owner, local offset,
  resolved rectangle and colours. In a drawing with boxes, guide spans draw
  first, followed by boxes in declaration order and then message spans.
  Both rectangles and spans follow the owner when moved. Graph positioning
  and routed-edge metrics operate on graph edges only.

## Decisions for later increments

AC02 is complete for the current native architecture and source-install
platforms. Evaluate additional engines, solver capabilities and delivery
targets against a named requirement and fixture. For example, a compound
diagram that defeats the current port ordering could justify comparing a
native ELK phase with the current layered layout. An added dependency needs
its build, provenance and distribution terms recorded.

The current RXPA contract covers serialized Graphviz calls and owned
snapshots. Cancellation, reentrant layout and new native owner types need
their own contracts if commissioned. The source installation covers macOS
ARM64 and Ubuntu ARM64. Binary redistribution remains a separate decision.
Additional notations need their own reading comparisons. The agreed first
visual corpus remains the Service dependency graph and cache-miss sequence.

## Proposed future layout

The native component, Rexx positioner, examples and tests are present. Later
The library and its examples have the following responsibilities:

```text
packages/rexx-diagram/
  README.md          scope, contracts, decisions and current plan
  native/            C/C++ engine integration and RXPA class provider
  grammar/           Level L grammar shared by all authored diagram sources
  rexx/              Rexx positioners, shape registry and text reader
  examples/rexx/     first RXPA consumer and evolving iteration example
  tests/             fixtures/oracles, lifecycle checks and optional native harness
```

## Local component build and run

Use CMake 3.24 or later, the owning cREXX tools and the selected external
dependencies. Use a matching SDK with `rxc`, `rxas`, `rxlink`, `rxvm`,
`rxfnsg`, the standard libraries, `rxfs` and the `_hash` provider and its
`contracts/rx_hash.rxbin`. Install `rsvg-convert` to export PNG and PDF.
The source readers also require `rxlang` to generate the grammar
and the matching `rxfnsl.rxbin` Level L runtime in the tools directory.
Set `CREXX_TOOLS` to their `bin` directory, `AVOID_COLA` to the pinned Adaptagrams
`cola` include root, and `AVOID_LIBRARY`/`VPSC_LIBRARY` to prepared archives.
Install the development files for Graphviz and PangoCairo. Both `libgvc`
and `pangocairo` (1.44 or newer) must be discoverable through pkg-config.
Both app launchers configure the bundled fonts. Direct library clients
can use the [installed font map](fonts/README.md) before initialising Pango.
Install any additional host fonts you intend to measure. The component
has been built with Graphviz 15.0.0 on macOS ARM64 and Ubuntu 26.04's
14.1.2 packages on Linux ARM64. Supply the graph layout plugins at runtime.

```sh
cmake -S packages/rexx-diagram -B packages/rexx-diagram/cmake-build-debug \
  -DCMAKE_BUILD_TYPE=Debug \
  -DREXX_DIAGRAM_TOOLS_DIR="$CREXX_TOOLS" \
  -DREXX_DIAGRAM_AVOID_INCLUDE_DIR="$AVOID_COLA" \
  -DREXX_DIAGRAM_AVOID_LIBRARY="$AVOID_LIBRARY" \
  -DREXX_DIAGRAM_VPSC_LIBRARY="$VPSC_LIBRARY"
cmake --build packages/rexx-diagram/cmake-build-debug --target rexx_diagram_tools
cmake --build packages/rexx-diagram/cmake-build-debug --target rexx_diagram_example
cmake --build packages/rexx-diagram/cmake-build-debug --target rexx_diagram_compare
cmake --build packages/rexx-diagram/cmake-build-debug --target rexx_diagram_authoring
cmake --build packages/rexx-diagram/cmake-build-debug --target rexx_diagram_uml
cmake --build packages/rexx-diagram/cmake-build-debug --target rexx_diagram_check
```

The `rexx_diagram_check` target exercises the native Rexx consumers. On
macOS use `rexx_diagram_vm_check` to exercise the actual command, and
`rexx_diagram_review` for the offline gallery. The [packaging recipe](examples/forge-alpha.md)
adds the RXForge build and the direct comparison between both commands.

The historical gallery pages, browser measurements and regression oracles
below belong to a separate test build. Only that build needs
`-DREXX_DIAGRAM_PYTHON_TOOLS=ON`. Its targets are `rexx_diagram_reference`,
`rexx_diagram_reference_check` and `rexx_diagram_reference_review`. Its
private entry point is `bin/diagram-reference`. It never supplies a fallback
to either public command. Never distribute its test outputs as product files.

The example target compiles, assembles, links and runs the Rexx consumer and
writes `slice/example/diagram.svg` and `diagram.json` below that build directory.
The comparison target compiles/assembles the Rexx positioner module and writes
three same-input diagrams plus move/reroute/reflow outputs in `slice/compare/`.
Open `slice/compare/connector-styles.html` to compare the six dot SVGs. Each
`connectors-STYLE-before.svg` and `connectors-STYLE-after.svg` has a matching
JSON snapshot with the actual path commands.
Open `slice/compare/refine-comparison.html` to see Cache before and after
correcting a deliberate nudge, with per-node movement and changed connector
paths. Expand the original dot comparison to inspect the already-satisfied
constraint. Both comparisons use the corresponding SVG and JSON snapshots.
Open `slice/compare/preference-comparison.html` for the original, weak and
strong positioning preferences. The same directory contains its SVG overview
and the three SVG/JSON pairs generated by the Rexx example.
Open `slice/compare/container-comparison.html` to compare the Service move,
inspect parent-relative positions and see which child ports and paths moved.
Its before and after SVG/JSON pairs use the same object IDs.
Open `slice/compare/connector-spacing.svg` for a close-up of the Service
outputs in compact and adaptive modes. Both columns use the same coordinates
and scale. The second row moves Audit right by 48 points to widen the channel.
Open `slice/authoring/service-authoring.svg` for the two-input cylinder
comparison. Individual SVGs and matching JSON are in the same directory.
To render another file using the shapes registered by the example, run the
following from the package directory with an existing output directory.

```sh
build="$PWD/cmake-build-debug"
CREXX_PROVIDER_PATH="$build/bin" "$CREXX_TOOLS/rxvm" "$build/slice/service_authoring-linked" \
  -a "$build/slice/authoring" examples/service.diagram midnight
```

This writes `diagram.svg` and `diagram.json`. Omitting the palette selects
`daylight`.

The UML target writes `slice/uml/objects.svg`, `slice/uml/sequence.svg` and
their geometry JSON. To try edits, run `object_example-linked` or
`sequence_example-linked` from `slice/` with `rxvm` and the same provider path
as above. Pass an existing output directory and the edited input file after `-a`.

### Installing the dynamic provider and using the Service example

Start with the configured component build above and a matching prepared
cREXX compiler, assembler, linker, VM and standard bytecode libraries,
including the Level L SDK. The diagram component installs the compiled
grammar and the adapter used by the readers.
Build the Rexx modules before installing the named component. From
the repository root, a clean consumer can use separate directories for
the diagram installation and its own working files:

```sh
diagram_build=packages/rexx-diagram/cmake-build-debug
diagram_prefix=$(mktemp -d)
consumer=$(mktemp -d)
cmake --build "$diagram_build" --target rexx_diagram_install_artifacts
cmake --install "$diagram_build" --prefix "$diagram_prefix" --component rexx-diagram
cmake -DTOOLS="$CREXX_TOOLS" -DOUTPUT_ROOT="$consumer" \
  -P "$diagram_prefix/share/crexx/diagram/examples/run_installed_service.cmake"
```

The first installation checks use macOS ARM64 with Graphviz 15.0.0 and
Ubuntu 26.04 ARM64 with Graphviz 14.1.2, both with the same Adaptagrams
revision. Host libraries and matching cREXX tools must remain available.
The prefix supplies the RXPA provider, compiled modules, a Rexx-defined
cylinder and the Service input. The consumer compiles, assembles, links and
runs the installed example. Open `service-daylight.svg` and
`service-midnight.svg` in the consumer directory. Each has a matching
geometry JSON with separate Database inputs for Cache and Worker.

The source build uses the host's Graphviz libraries and layout plugins.
Build libavoid and libvpsc from the selected Adaptagrams revision with
position-independent code when supplying static archives. The provider
then contains code from those archives. Binary redistribution needs to
account for the linked code, upstream notices, applicable source and
relinking terms, and Graphviz plugin dependencies. The local installation
procedure covers installing a provider built by its user.
[Graphviz licence](https://graphviz.org/license/) ·
[Adaptagrams source and build instructions](https://github.com/mjwybrow/adaptagrams/tree/840ebcff20dbba36ad03a2160edf7cbaf9859984) ·
[libavoid licence](https://github.com/mjwybrow/adaptagrams/blob/840ebcff20dbba36ad03a2160edf7cbaf9859984/cola/libavoid/LICENSE.LGPL).

### Published measures for diagram quality

- **Graph layout.** Purchase formalised crossings, bends and orthogonality
  among seven graph-drawing criteria. The existing Service galleries count
  crossings and bends. Mooney et al. extend ten metrics to polylines and
  curves and publish a reference implementation. Their approach to crossing
  angles on drawn paths is worth evaluating for the rounded-connector
  inspector. [Purchase, 2002](https://www.sciencedirect.com/science/article/pii/S1045926X02902326) ·
  [Mooney et al., 2025](https://doi.org/10.4230/LIPIcs.GD.2025.30) ·
  [Reference implementation](https://github.com/gavjmooney/geg)
- **Visual complexity.** Rosenholtz et al. measured rendered clutter using
  feature congestion, subband entropy and edge density. These offer an
  experiment for fixed-size crops: does the local measure predict which
  routes readers lose? Service v1 records structural counts separately.
  [Rosenholtz et al., 2007](https://doi.org/10.1167/7.2.17)
- **Path tracing.** In a shortest-path task on spring layouts, Ware et al.
  found that directional continuity and crossings along the path helped
  explain response time after accounting for the number of edges in the path.
  The Service profile checks local ink clearance and arrival separation.
  Summed direction changes in degrees along a declared path are a candidate
  for a future tracing measure. [Ware et al., 2002](https://www.cs.kent.edu/~jmaletic/cs63903/papers/Ware02.pdf)
- **Composition.** Ngo et al. defined measures of balance and proportion for
  screen layouts. Occupied aspect ratio and balance about a frame centre can
  describe same-content renders. A wide sequence diagram or an asymmetric
  dependency graph may reflect the content, so assess these measures against
  the diagram's purpose. Service v1 checks declared peer alignment and spacing.
  [Ngo et al., 2003](https://www.sciencedirect.com/science/article/pii/S0020025502004048)
- **Contrast.** Service v1 uses the WCAG AA minimum of 4.5:1 for ordinary
  text as its label rule. The next check to try is the minimum contrast of
  each required connector and arrowhead against its actual adjacent colours,
  reporting the weakest segment by ID. WCAG AA specifies 3:1 for parts of
  graphics needed to understand the content, subject to its essential
  presentation exception. [WCAG 2.2 §1.4.3](https://www.w3.org/TR/WCAG22/#contrast-minimum),
  [§1.4.11](https://www.w3.org/TR/WCAG22/#non-text-contrast)
- **Colour difference.** Service v1 checks paint consistency within a role and
  whether the role fills differ. CIEDE2000 could report an estimated perceived
  difference between two CIELAB colours under reference viewing conditions.
  Use it to describe swatch differences and use contrast to assess legibility.
  [ISO/CIE 11664-6:2022](https://www.cie.co.at/publications/colorimetry-part-6-ciede2000-colour-difference-formula-1)
- **Palette harmony.** Cohen-Or et al. fit an image's hues to harmonic
  templates. A future Rexx profile could measure fit to an author's chosen
  template on the role swatches. Keep a contrasting warning or storage
  accent intentional, and test whether a closer fit actually improves blind
  preference. [Cohen-Or et al., 2006](https://igl.ethz.ch/projects/color-harmonization/)
- **Colour preference.** Schloss and Palmer measured harmony, preference for
  the pair and preference for the foreground on its background. The ratings
  differed by question, and people varied in how much they liked harmonious
  pairs. Ask reviewers about actual rendered palettes. [Schloss and Palmer, 2011](https://link.springer.com/article/10.3758/s13414-010-0027-0)
- **Diagram purpose.** UML preferences gave different priorities from earlier
  abstract-graph experiments. Keep comprehension tasks and appearance review
  specific to the notation and the reading task. [Purchase et al., 2002](https://www.jgaa.info/index.php/jgaa/article/view/paper54)

#### Measures for a client-facing diagram

A useful report gives the reviewer a place to look and a question to answer.
These design traditions motivate the measurements. The tolerance for calling
two boxes nearly aligned is an engineering choice for this inspector.

| Design question | Basis | What to inspect |
| --- | --- | --- |
| Do the parts share a visible order? | Vitruvius describes sizing parts relative to a common module. Swiss graphic designers used flexible grids to organise type and space. [Vitruvius, Book III](https://textbookofarchitecture.com/read/vitruvius/3/1) · [Poster House, The Swiss Grid](https://swissgrid.posterhouse.org/) | Inspect repeated edges and centres, almost-aligned boxes, and the clear gaps between adjacent peers. Check whether the extra space signals a genuine boundary. |
| Is a proportion useful for this commission? | Ngo, Teo and Byrne model screen regularity, density and balance. Experimental work on rectangle preferences finds considerable individual variation. [Ngo et al.](https://doi.org/10.1016/S0020-0255(02)00404-8) · [McManus et al.](https://www.ucl.ac.uk/medical-education/sites/medical-education/files/2010-PACA-BeyondTheGoldenSection.pdf) | Read the actual frame and box aspect ratios. Use an explicit width-to-height target when the publication calls for one. A golden rectangle is one possible brief. |
| Can readers distinguish names, types and captions at final size? | The US Web Design System uses a type scale and normalises sizes for the typeface. [USWDS font sizes](https://designsystem.digital.gov/design-tokens/typesetting/font-size/) | Compare fitted font sizes and weights among peers, heading-to-body ratios, visible glyph height and actual contrast. Different strings at the same size can have different ink heights. |
| Does colour consistently encode a role? | ColorBrewer distinguishes palettes for categories, ordered values and divergence. WCAG treats contrast and reliance on colour as distinct accessibility questions. [ColorBrewer schemes](https://colorbrewer2.org/learnmore/schemes_full.html) · [WCAG text contrast](https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html) · [Use of colour](https://www.w3.org/WAI/WCAG22/Understanding/use-of-color.html) | Inspect variations within a role, reused swatches and the weakest text or graphic against its actual backdrop. Check that a name, shape or stroke also identifies an important distinction. |

Use `assess DRAWING --width 640 --aesthetics --compact` in the current
command. See [assessment](examples/alpha-assess.md) for the checks and
measurement limits and [exports](examples/alpha-exports.md) for detail views.

<details>
<summary>Earlier browser measurements and connector comparison fixtures</summary>

The following checks use the optional reference build. Its compact JSON
comes from `assess --hints`. It gives the
reading task, requested path, display size, suggested edits with stable IDs,
appearance advice, totals and every failed or unmeasured reading check. An
empty requested path assesses the whole diagram. Use `--aesthetics` for the underlying observations, or omit
both switches for the full reading report. Editable coordinates use points.
Projected gaps, deviations, type sizes and visible ink use fitted CSS pixels.

```sh
view=cmake-build-debug/slice/kubernetes/overview-before
cmake-build-debug/bin/diagram-reference assess "$view/reading-profile.json" \
    "$view/diagram.svg" "$view/diagram.json" --width 640 --hints
```

After choosing a composition, keep its source and start the polish pass with
ordinary `assess --hints`. Its `alignment_review` gives the number of inferred
warnings. The first `inferred-alignment` prompts name the offending box, a
reference, the evidence and a possible edit. A connected continuation can
reveal a drifting centre past a hub. Neighbouring branches with corresponding
shapes and relationships can suggest common rows or columns. If two branches
end in comparable boxes and both ends show nearly the same displacement, the
inspector can also flag a stagger wider than its ordinary near-alignment
tolerance. It reports the terminal edges, their signed offset and a trial that
moves the boxes together. This requires a shared neighbourhood, similar
branch spacing and a unique match. A repeated
exposed edge can reveal a small step in an outer margin. The signed deviations
are in points and fitted pixels. In `alignment_review.edit_trials`, each distinct
move sequence appears once in execution order. The trial identifies the guides
it serves and any competing suggestion with a different offset on the same box
coordinate. An ordinary near-guide suggestion also
identifies exact alignments it would break. Interpret the candidates against
the reader’s task. The proposed box motion checks pins, surrounding boxes and
frame boundaries. Render a trial to check how its connectors and captions land.
Ambiguous branch matches can remain for visual review. Sequence, timing, Gantt and strategy positions carry
ordering or data meaning and skip these structural inferences.

To follow an inferred guide across future edits, save its `suggested_guide`
in the `guides` array. Add other guides that follow from the reading task.
Assess both proofs at the same display width. For example:

```json
{"guides":[{"id":"client-worker-column","anchor":"centre","reference":"kubernetes-api","members":["kubectl","kubelet"]}]}
```

```sh
view=cmake-build-debug/slice/kubernetes/publication/balanced-capacity
cmake-build-debug/bin/diagram-reference assess "$view/reading-profile.json" \
    "$view/diagram.svg" "$view/diagram.json" --width 640 \
    --guides examples/kubernetes/polish-guides.json --hints
```

Each guide names a reference box and sibling members. Choose `left`, `centre` or
`right` for a column and `top`, `middle` or `bottom` for a row. The `polish_guides`
report gives each member’s signed displacement from the reference, its projected
distance in pixels and the source move that would put it on the guide. This
also measures pairs and boxes outside the automatic near-guide window. Choose
which adjustments to try. Rerender and check captions, symbols and secondary
paths at publication size before accepting a local improvement.

- `review_prompts` gives the marks and evidence for a possible edit. An
  alignment hint supplies signed offsets to a shared guide. A spacing hint
  gives candidate moves to equalise edge gaps while holding the outer boxes
  fixed. An inferred column can be a coincidence. Check it against the purpose
  in the profile.
- For a straight UML usage arriving alone at the midpoint of an interface
  side, the inspector tests a shorter, less oblique attachment on the same
  side. The candidate keeps the source fixed and clears other box bounds and
  connector centrelines. Its suggested Level L token, drawing coordinates
  and projected saving let an LLM try that edit directly. Rerender to measure
  the actual caption and arrowhead. Independent hints may interact.
- For a visible component caption, `caption-association` checks its fitted glyph
  bounding rectangle against its own segment and unrelated boxes. A caption
  more than two glyph heights from the segment, or closer to an unrelated box
  within a third of a glyph height, deserves a visual check. These clearances
  are lower bounds on the distance to actual ink. The test complements the
  raster checks for glyphs covered by boxes or touching connector strokes.
- `layout` gives horizontal and vertical guides, signed deviations, same-shape
  peer dimensions, adjacent gaps in continuous rows and columns, frame
  proportions and area-weighted box balance. The report includes the geometric
  tolerances, exclusions and unavailable comparisons. Box coverage uses the
  union of the eligible bounding rectangles and excludes label and connector ink.
- `typography` describes font family, fitted size and weight by role, differences
  among peers, heading/body ratios and observed glyph height. The rendered
  measurements depend on the local fonts, browser and publication width.
- `palette` lists the swatches drawn in each role, deviations from the peer
  majority, and perceptual distances (ΔEOK) between solid role fills. Compare
  a subtle colour drift with a deliberate accent. Text contrast uses the
  rendered backdrop. [CSS Color 4 colour difference](https://www.w3.org/TR/css-color-4/#color-difference-OK)
- A reading profile can optionally set `"preferred_canvas_ratio": [4, 3]`
  for an actual documentation slot. The composition section reports the signed
  difference between the drawing’s width/height and that target. Visual
  preferences do not contribute to the reading profile's pass/fail counts.

### Connector review for routed graphs

At the intended publication width, run the ordinary graph `assess --hints`
command. Its `graph_connector_review` identifies the owners and member edges
of shared ports, sustained parallel runs in the rendered paths, and shorter
unobstructed routes between facing attachments. Follow two neighbouring
lines from their origin to their arrowheads. The group evidence gives their
IDs, the clear distance between the strokes and the length of the measured run.

The current defaults flag an ink gap below 6 CSS pixels over 18 CSS pixels
of parallel track, or 10 CSS pixels at an endpoint. Within a nearby group
of three or more tracks the spread between adjacent ink gaps is compared
with 1.5 CSS pixels. These are publication-scale design thresholds. Rounded
corners use their rendered geometry. Curved portions do not contribute to
the sustained straight-run length.

**Possible unnecessary doglegs.** Read `review_prompts` in `assess --hints`
even when every check passes. The development inspector includes the count
under `review_prompt_count`. Look for `connector-dogleg` or
`graph_connector_review.doglegs` when a two-turn route joins the midpoints
of facing sides. A stepped route can be shortest for the current ports.
Equal left edges still leave a 12 pt offset between boxes 104 and 128 pt wide.

The step must span at least 2 CSS pixels at the requested width and at most
a quarter of both the forward distance and the smaller box dimension across
the route. At least one centre line must clear other boxes and rendered
connectors. The test uses the routing points to recognise a step under
square, rounded or flowing ink. It skips off-centre ports, cross-frame
routes and declared trunks. The report gives candidate centres for comparison.
It cannot guarantee that resizing a box will preserve the rest of the layout.

Keep the connector style fixed while comparing aligned centres or equal
widths in a column (heights in a row). Retain pins and meaningful ports.
Redraw, inspect the neighbours and read the labels again. Apply the style
guide separately. Where the author has a choice, compare which route is
easiest to follow at the publication width. A curve alone incurs no penalty.

An explicit directed trunk suits a family whose source, direction and meaning
are shared in the overview. Use separate ports and tracks when tracing individual
relationships matters or their roles differ. The inspector verifies trunk
membership, attachments, stem, bus and branches against the visible paths.
Only verified common ink receives group treatment. Each arrow and contact
with unrelated ink remains eligible for inspection. A facing-port suggestion
identifies any ports to add and checks the proposed corridor for obstacles.
In the [original Shop overview](examples/astronomy-shop/overview.diagram),
Checkout publishes orders and calls six services from the same port. The
[trunk alternative](examples/astronomy-shop/trunk.diagram) groups those six
calls. The [spaced alternative](examples/astronomy-shop/spaced.diagram) gives
each its own port. Both separate order publication from the calls and keep
the same services, containment and directed relationships. The designer chose
the trunk for recognising Checkout’s service family. An independent reader
preferred the spaced figure for following individual calls. The example
uses the OpenTelemetry Authors’ [service descriptions](https://github.com/open-telemetry/opentelemetry.io/tree/3b0b6fe0968d394bbf14c9fc4c2b5704c6f88dde/content/en/docs/demo/services)
and [checkout handler](https://github.com/open-telemetry/opentelemetry-demo/blob/449b6a4a4761e71848a6e70230a30022c48c7d09/src/checkout/main.go).

From the package directory, reproduce all three with the same inspector
and viewport. The [graph syntax reference](examples/authoring.md) describes
the supported trunk geometry and how to add directional ports.

```sh
tool=cmake-build-debug/bin/crexx-diagram
for variant in overview trunk spaced; do
  out="cmake-build-debug/slice/shop-connectors/$variant"
  "$tool" draw "examples/astronomy-shop/$variant.diagram" "$out"
  "$tool" assess "$out" --width 640 --aesthetics
done
```

</details>

### Inspecting the Service routes into Database

Use `scan` for the routed paths in a pair of drawings. Use
[`scorecard`](examples/alpha-scorecard.md) for clearance against the
container and other connectors at Database.

```sh
tool=cmake-build-debug/bin/crexx-diagram
for variant in compact adaptive; do
  "$tool" scan "cmake-build-debug/slice/compare/spacing-db-$variant.json" --width 640
done
```

<details>
<summary>Earlier Database overlays from the optional reference build</summary>

The comparison target writes `slice/compare/database-inspection.svg`. Each
panel uses the original SVG. The outlined region in the overview is enlarged
below it, at an identical scale for both versions. From the package directory:

```sh
plots=cmake-build-debug/slice/compare
python3 examples/diagram_inspector.py "$plots/spacing-db-compact.svg" \
  "$plots/spacing-db-compact.json" db
python3 examples/inspect_comparison.py \
  "$plots/spacing-db-compact.svg" "$plots/spacing-db-adaptive.svg" \
  --target db --labels Compact Adaptive --output "$plots/database-inspection.svg"
```

The first command reports incoming edge IDs, attachments, stroke widths and
projected parallel runs in world points. Each run identifies its segments,
direction, interval and bounds. Centreline distance measures the two track
positions. Subtracting half of each stroke width gives signed clearance between
the two strokes. Other marks, including a container border between the routes,
can occupy this space. For each incoming route the inspector also reports
parallel borders of its enclosing frames within 12 pt, including the length
beside the border and the signed stroke clearance. A negative value means
the two strokes overlap. Shared terminal runs have their own classification.
The comparison defaults to the longest matching separated run for the two
incoming routes. Supply `--edges ID ID` to choose a pair or add
`--segments N N` to zoom to specific zero-based segments in that order.
The inspector reads matching SVG and JSON path commands, retaining their
indices. It measures the straight portions of both square paths and the
native rounded elbows after the corner cutbacks. For each rounded bend it
also reports its local closest approach to the other incoming paths and to
each visible side of an enclosing frame. Each reading includes the two
world-coordinate witnesses, their path parameters, centreline distance and
signed stroke clearance. Adaptive cubic subdivision bounds the closest
distance error to 0.02 pt. Free-form and flowing cubics outside the supported
elbow geometry carry an explicit reason and retain their endpoints.
Counts distinguish graph edges, guide spans and anchored
boxes. A generic authored span requires format information to identify it as
a sequence message.

For a blind reading, rasterize the two full `spacing-db-*.svg` diagrams at
the same 920 px width. Give separate readers one anonymously named image
apiece and withhold the source, metrics, crops and mode names. Ask which
boxes feed Database, where each line arrives, which box feeds Audit and
where a route becomes difficult to follow. Record answers and uncertainties
before showing the other image. Collect preferences for tracing and overall
appearance separately. Then reveal the inputs and inspect the routes.
In these fixtures Cache and Worker both feed `db.west` and Worker also feeds
Audit. The later Service cylinder example has separate named inputs.

</details>

### Running the deterministic Service scorecard

`rexx_diagram_compare` runs the [Rexx profile](examples/rexx/service_score_profile.crexx)
and writes `slice/scorecard/service-profile.json`. Use the same profile on
all four drawings. The sibling SVG supplies paint evidence where available.

```sh
slice=cmake-build-debug/slice
tool=cmake-build-debug/bin/crexx-diagram
for view in compare/spacing-db-compact compare/spacing-db-adaptive authoring/service-daylight authoring/service-midnight; do
  "$tool" scorecard "$slice/scorecard/service-profile.json" "$slice/$view.json"
done
```

The Rexx profile owns the object selection, paint roles, comparison operators
and targets. The evaluator supplies the named measurements. A rule contributes
one pass, one failure or one unmeasured result to its group. The denominator
always includes all rules in that group. The JSON retains the inputs, units,
observations and thresholds so an author can explain a change. Complexity
is reported as raw counts. There is no weighting across groups.

- **Required** checks API's pin and the membership of Cache and Worker in Service.
- **Composition** measures the horizontal centre difference of the two peers
  and deviation from their requested 36 pt vertical gap (0.5 pt tolerance).
- **Traceability** asks for at least 4 pt between connector strokes, 1 pt
  from the frame stroke and 8 pt between arrivals. Gap rules consider runs
  with at least 24 pt of common projection. These are Service authoring
  choices. A named frame is measured at any distance. This allows the rule
  to score a parallel track beyond the default 12 pt neighbourhood. Local
  closest approaches at rounded bends are available in the evidence. Only
  the sustained parallel runs contribute to the two clearance scores.
- **Palette** checks the weakest node-label contrast, consistency of fill
  and outline among ordinary boxes, and a distinct storage fill. Exact paint
  differences, as used here, do not quantify perceived colour separation.
  The 4.5:1 contrast rule applies to the rendered opaque node labels on
  their own body fills. It covers a specific part of accessibility.

Read the pairs independently. Compact and adaptive share the plain rectangular
Database with one input port. Daylight and midnight use the same cylinder and
separate ports, with identical paths. The comparison verifies the expected
invariants before it renders the scorecard.

For a controlled authoring edit, compare `slice/authoring/service-shared`
with `slice/authoring/service-daylight`. Both are daylight drawings from
`service.diagram`. The first uses the same west input for both incoming
routes. The second selects the authored `from-cache` and `from-worker`
ports. Use the same public scorecard command above on each SVG/JSON pair.
Read their unannotated drawings first and compare the reported arrivals
and stroke clearances afterwards.

### Comparing the cache-miss sequence with Mermaid

The review pairs [the Rexx sequence](examples/service.sequence) with
[the Mermaid input](examples/mermaid/service.mmd). The latter uses the
built-in neutral theme, classic rendering and a single row of participant
headers. Calls open the receiver's activation, including the API self-call.
Each dashed reply closes its sender's current activation. Keep each
renderer’s ordinary arrowheads, activation boxes, spacing and text placement.

Use the `rexx_diagram_uml` build target above to create the native sequence
SVG. The external baseline uses Mermaid 12.4.1, Mermaid CLI 12.2.0 and
Puppeteer 25.19.0 with an explicitly supplied Chrome executable. These are
optional comparison tools. From the package directory, set `CHROME` to that
executable and run:

```sh
review=cmake-build-debug/sequence-review
mkdir -p "$review"
blind=$(mktemp -d "$review/reading.XXXXXX")
review_tools=$(mktemp -d)
PUPPETEER_SKIP_DOWNLOAD=true npm install --prefix "$review_tools" --ignore-scripts \
  --no-audit --no-fund @mermaid-js/mermaid-cli@12.2.0 mermaid@12.4.1 puppeteer@25.19.0
node -e 'console.log(JSON.stringify({executablePath:process.argv[1],headless:true}))' \
  "$CHROME" > "$review_tools/browser.json"
"$review_tools/node_modules/.bin/mmdc" -p "$review_tools/browser.json" -s 1 \
  -i examples/mermaid/service.mmd -c examples/mermaid/sequence-config.json \
  -b white -o "$review/mermaid-sequence.svg"
node examples/mermaid/render-review.mjs "$review_tools" "$CHROME" \
  cmake-build-debug/slice/uml/sequence.svg "$review/mermaid-sequence.svg" \
  examples/service.sequence "$review" "$blind"
```

The review renders both images in the same browser at 920 CSS pixels wide
and device scale 1. Each keeps its own aspect ratio. The check compares
ordered messages, their directions and activation marks in the two sources,
then checks the visible labels, their minimum displayed size and whether
their boxes fit the SVG viewport. Give a reader one anonymous PNG from the
fresh reading directory at a time. Ask who requested
the lookup, which API execution writes to Cache and when Client receives its
reply. Obtain the reading before showing the second image, and reverse the
order for the other reader. Record tracing and appearance preferences
separately. Font and browser changes can affect the measurements.

### Comparing the two Service flowcharts

The [Mermaid flowchart](examples/mermaid/service-flowchart.mmd) uses ELK
with the neutral theme. The graph has the same nodes, directed edges,
Service membership and Database cylinder as the cREXX daylight example.
The baseline gives ELK the layout decisions. The cREXX author also
specifies positions, a pin and named upper and lower Database inputs.
Compare which **owners** feed Database across diagrams. The arrival
order in each rendering is an observation.

Reuse the tools and browser configuration from the sequence comparison:

```sh
review=cmake-build-debug/service-review
mkdir -p "$review"
blind=$(mktemp -d "$review/reading.XXXXXX")
"$review_tools/node_modules/.bin/mmdc" -p "$review_tools/browser.json" -s 1 \
  -i examples/mermaid/service-flowchart.mmd -c examples/mermaid/flowchart-config.json \
  -b white -o "$review/mermaid-flowchart.svg"
node examples/mermaid/render-review.mjs "$review_tools" "$CHROME" \
  cmake-build-debug/slice/authoring/service-daylight.svg "$review/mermaid-flowchart.svg" \
  examples/service.diagram "$review" "$blind"
```

The check compares directed links, storage shape, node labels and frame
membership. At review size it counts the six graph connectors separately
from sequence messages, lifelines and activation bars. Ask each reader
which nodes feed Database and Audit, which line enters Database higher up
and where they first hesitated. The public cREXX inspector can then explain
a particular routing choice at the zoomed scale shown above.

The check target also runs the maintained lifecycle/error and positioning
fixtures with independent SVG/JSON geometry/metrics oracles. `rexx_diagram_slice`
registers that same bounded component check.
The default root build is unchanged; enable `BUILD_REXX_DIAGRAM` only when these
dependencies are supplied. A package-private copy of `crexx_version.h` avoids
putting broad repository/generated directories on C++ header search paths.

The local component has measured boxes, extensible named ports, native dot,
neato and preferred-position implementations, and a Rexx DAG positioner.
Refine enforces hard pins and named above relations on resolved positions.
A weighted target can move a free group while preserving these constraints.
Neato's KK profile also supports pins during placement. Moving a frame
translates its descendants. Named frame ports, compound dot placement, axis
pins, alignment, separation and weighted edge lengths are described above.
Rendering uses ordinary host
fonts; no cross-platform font or identical-pixel guarantee has been qualified.
Unverified acceptance criteria below remain open.

### Iterating on a parcel dispatch diagram

Which checks release an order? Which two events reach the ledger? The
[parcel dispatch example](examples/rexx/parcel_iterations.crexx) draws the
same twelve steps and fifteen transfers three times. Start with these two
questions and switch between the drawings.

1. **Automatic layout.** Dot lays out the workflow from left to right.
   Three checks reach Release order through the same west port. Follow the
   lines back from the single visible arrowhead to identify the checks.
2. **Folded layout.** Rexx places picking, packing and dispatch on a return
   row to fit a narrower page. The connectors still leave east and enter
   west, so some double back and cross. The two ledger entries are
   particularly hard to follow here.
3. **Named ports.** Every node stays in place. The three check routes leave
   Order intake and enter Release order at separate heights. The two ledger
   entries now arrive from different sides. Compare the junction close-ups
   to see the change at the ends of the connectors.

From this directory, using the configured component build, run

```sh
cmake --build cmake-build-debug --target rexx_diagram_parcel
```

Open `cmake-build-debug/slice/parcel/parcel-iterations.html` to switch
between layouts at a common scale. Select **Fit each layout to width** to
compare how the drawings read on the same page. The adjacent
`parcel-iterations.svg` shows all three at a common scale and magnifies the
intake and release junctions. Each tab links to its native SVG and geometry
JSON. Crossings and bends describe the orthogonal routes before corner
rounding. The attachment counts use endpoints from the rendered paths, so
three routes sharing an arrow tip count as one arrival point.

### Inspect and improve a drawing

Use this sequence from the package directory after building
`rexx_diagram_tools`. The portable bundle uses the same commands.
Choose fresh output directories. The commands use the working copy in
`Case` so the original examples stay untouched.

```sh
tool=./cmake-build-debug/bin/crexx-diagram
"$tool" capabilities --json
"$tool" guide skill
"$tool" guide kinds
"$tool" guide review swimlane
"$tool" guide syntax swimlane --example > checkout.diagram
"$tool" check checkout.diagram
"$tool" init Case --example Clinic
"$tool" brief --source Case/desk-proposal.diagram
"$tool" draw Case/desk-proposal.diagram original --placed --theme lagoon --font Helvetica
"$tool" export original original.png --width 640
"$tool" assess original --width 640 --aesthetics
"$tool" scan original --width 640
"$tool" inspect original --edge reuse-details --crop route.png --width 640
"$tool" improve Case/desk-proposal.diagram trials --width 640 --theme lagoon --font Helvetica
"$tool" placed-replay trials/selected/diagram.placed reproduced
```

The [assessment guide](examples/alpha-assess.md) explains the thresholds
and coverage. The improvement command tries a bounded set of routing
clearances. Retain the result only after checking the other routes and
reading the exported image. For changes to a view, see
[placement and source edits](examples/authoring.md#trying-a-shared-view-source-edit).
For independent geometry trials, see [branch and replay](examples/alpha-branch.md).
A placed drawing includes its source and imported model text. Use
`--placed` only when the recipient may see that information.

#### Historical reviews and comparison fixtures

The following experiments describe the original reference measurements.
Their `$tool` is `cmake-build-debug/bin/diagram-reference` in an opt-in
reference build. For the public interfaces, use the commands above.

The original inspector reports editable alignment trials for positioned boxes.
For layouts governed by a hierarchy, projection, event order, time or strategy
data it keeps the descriptive geometry in `--aesthetics`. Explicit guides on
eligible boxes can still measure deviations. The view guidance describes what
the author can change in the source. On a grid-based UML view, use point offsets
to choose a legal cell and measure the new rendering. For low contrast the hints
give the weakest sampled position and the number of samples below threshold.
For a state transition or activity flow, a caption that touches another
connector identifies both the affected text and the competing route.
Verified joins of timing steps and ticks, class generalization triangles and
component realization triangles are measured with their attached stroke accounted for.

Build `rexx_diagram_kind_reviews` and open
`cmake-build-debug/slice/kind-reviews/index.html` for the catalogue-wide visual
tests. Each pair starts from a runnable syntax example, shows both editable
drawings at 640 CSS pixels and links to its actual findings. The gallery records
why the designer chose the notation and a drawing, how a fresh reader chose
from the purpose alone, and what another reader could trace in the anonymous
proofs. Where these judgments differed the designer reconsidered the choice.
To replay a single pair, run
`python3 tests/check_kind_reviews.py "$tool" --case state-machine` from the
package directory. Use `--case archimate` for both example projections or
`--case archimate-service-delivery` for one.

**Finding a problem.** The scan ranks edges by detour and reports their
orthogonal spine length, Manhattan distance between ports, shared endpoints,
nearby tracks and crossings. Use `inspect` with a node, frame, named port,
edge, UML span, directed route between owners, or world rectangle. The returned JSON
locates the evidence in points. The accompanying SVG crops the original
artwork and fades surrounding marks. Reports describe which parts of a
curved route each measure covers.

**Trying one edit.** Start with an editable JSON file like the
[print-proof graph](examples/print-proof.json), or a native geometry snapshot
whose model and paths the command can reconstruct. An editable source
can omit all node positions to start with dot. Named node and frame ports
declare a side and a fraction. A branch always starts from the supplied
source, which makes alternatives independent. This request separates the
two arrows entering Release proof.

```json
{"layout":"reroute","edits":[
  {"op":"rebind","id":"copy-release","target_port":"copy-in"},
  {"op":"rebind","id":"art-release","target_port":"art-in"}
]}
```

Save the request as `ports.json` and run
`"$tool" branch proof-original/editable.json ports.json proof-ports`.
The branch writes the original and revised renderings, a common-coordinate
overlay, a JSON difference, the editable result and a portable replay
manifest. To compare two existing iterations, run
`"$tool" compare proof-original/diagram.json proof-ports/diagram.json proof-diff`.
Moves use point offsets. Pins use absolute positions. `reroute` keeps the
working positions, `refine` applies the active constraints, and `reflow`
runs a fresh dot placement. The native method
`document.rebind_edge(id,source_port,target_port)` changes the bindings of
an existing edge. An empty string keeps that endpoint. Invalid operations
return a diagnostic and leave the input and previously published outputs intact.
Current geometry records the side and fraction of a named corner port.
For older geometry that supplies only the point, replay needs the editable
source to recover which side the author chose.
Transient preferred-positioner goals also require an explicitly authored
source to describe the intended constraints.

**Reading at the intended size.** The [Rexx profiles](examples/rexx/reading_profiles.crexx)
set a reading question, graph or sequence notation, a viewport in CSS
pixels, and thresholds. Use `CHROME` to select the local Chrome/Chromium
executable if discovery needs help. The browser fits the SVG into the
viewport, measures glyphs, arrows and strokes on their painted backgrounds,
and distinguishes label clipping from occlusion. The graph profile accepts
an ordered edge path. The sequence profile accepts messages in chronological
order and reports nested activations and labels obscured by them. An empty
path covers all graph edges or sequence messages. Read each finding by
its metric, object ID, value, units and status. Unresolved curve contacts
and coincident dashed runs carry an explicit reason when they prevent a verdict.

**Choosing an iteration.** A task names one measurable objective. Use
`arrival_separation` at a node or frame, or `route_length` or
`routing_detour` on an edge. `protect_routes` sets per-edge growth
allowances in points. Supply exact candidate edit lists, or let the
command try port and placement alternatives for that objective. It tries
up to six candidates by default. It keeps the original on a tie or if all
alternatives fail. A candidate must preserve graph meaning, existing pins
and constraints. The comparison also checks for new shared endpoints,
crossings and regressions against the supplied display profile.

Open `proof-review/comparison.svg` for the same-scale before and after.
`decision.json` records the objective, each attempted edit, its consequences
for protected routes, and the reason for a rejection. The `selected`
directory can be replayed, shared with its adjacent baseline source, or
used as the starting point for another round. For an independent visual
read, show the original and selected SVGs at the same width under anonymous
names and withhold the decision until the reader has answered the task.

The [parcel ledger task](examples/parcel-ledger-task.json) tries moving
Ledger and changing its ports independently. Run it on `$slice/parcel/ports.json`
after building `rexx_diagram_parcel`. The target `rexx_diagram_reference_review`
exercises inspection, edit failure and replay, display profiles and the
held-out graph through the configured local command.

### Following a workload through Kubernetes

Open `cmake-build-debug/slice/kubernetes/index.html` after running this command
from the configured package directory. The target uses local Chrome or Chromium
to check both figures at a 640 CSS pixel documentation width.

```sh
cmake --build cmake-build-debug --target rexx_diagram_kubernetes
```

The client overview follows a Deployment from the API client to a representative
worker. The gallery builds its editable source from the [original diagram](examples/kubernetes/overview-before.diagram)
and the [designer's selected edits](examples/kubernetes/publication-edits.json). Select **kube-scheduler** in
the figure to open the [placement activity](examples/kubernetes/scheduler.diagram).
It shows where a Pod can stay unbound, when a reservation must be released,
and when the API records the selected node. The return link lands on the same
component. Both pages include editable source, native SVG, geometry, reading
questions, LLM review hints and a scorecard. Select **See the design iterations**
for the original, competing whole-page layouts, reader feedback and the
selected figure. Each trial identifies its parent, displays the drawing at
640 CSS pixels and links to all findings. The original and final findings
have a design decision beside each one. The earlier alignment and
caption studies remain available from that page. The proof at the top compares
the selected composition with the polished version. Toggle the guides to see
the references the designer chose, or expand the table for the measured
displacements. Both figures also open as an unannotated side-by-side SVG.

Open `cmake-build-debug/slice/kubernetes/journey.html` for a fresh designer’s
independent run through both stages. Its starting materials were the original
component source, figure, geometry, audience and reading questions, with the
public inspector. The designer froze a composition before beginning polish.
Each 640-pixel figure links to its editable source and measurements. Open its
warning decisions to see which suggestions it used, tested, left in place, or
superseded by choosing a different layout. A separate reader’s blind comparison
appears alongside the designer’s choice. The gallery rebuilds each figure from
the [recorded journey](examples/kubernetes/journey.json) and its named parent.
The **Revisiting the provider baselines** section shows what the same designer
did when the ordinary inspector first flagged the stagger between etcd and
Container runtime. Open `journey-stagger.svg` beside the gallery for the two
drawings at 640 CSS pixels each. The [follow-up record](examples/kubernetes/stagger.json)
replays those edits and distinguishes newly surfaced warnings from the
designer’s original decisions. The designer chose a shared baseline for the
two providers. The blind reader preferred the stagger because it separated
the storage path from the worker path and gave two captions more room.

Component realization checks verify that the three hollow-triangle strokes
form the expected mark at the interface. The contrast measurement removes
the verified adjoining strokes of that same mark from its backdrop. Other
objects and strokes remain in the sample. A displaced, faint or hidden stroke
retains its own reading check.
Networking, volumes and cluster provisioning are
outside this workload trace. The upstream references describe the
[Kubernetes components](https://kubernetes.io/docs/concepts/overview/components/)
and [scheduling framework](https://kubernetes.io/docs/concepts/scheduling-eviction/scheduling-framework/).

### Choosing and reading a UML diagram

The gallery uses a single library-lending domain so you can choose a view by
the question it answers. If the reader asks how long a reminder waited, the
timing view shows the interval from day 2 to day 8. If they ask when a copy
can be withdrawn, the state machine shows the transition from Available to
Withdrawn and its `[damaged]` guard. Each example has a purpose, an
audience and three questions specific to its drawing.

| Family | Available views |
| --- | --- |
| Structure | Class, object, component, composite structure, deployment, package and profile |
| Behavior | Use case, activity and state machine |
| Interaction | Sequence, communication, interaction overview and timing |

Build a gallery from the package directory. Open `lending/index.html`
for the editable examples and their questions.

```sh
tool=./cmake-build-debug/bin/crexx-diagram
"$tool" gallery lending --section uml
"$tool" brief --purpose "How long does a reminder wait before dispatch?" --audience "Circulation manager"
"$tool" draw examples/uml/timing.uml lending-time
"$tool" assess lending-time --width 640
"$tool" draw examples/uml/state-machine.uml copy-states
"$tool" inspect copy-states --span withdraw --crop withdrawal.svg
```

The [diagram source reference](examples/authoring.md) links all fourteen
examples to their supported declarations. Classes can use `layout auto`
to rank their relationships with dot or specify coordinates and attachments.
Other positioned structural views use authored coordinates. Behavioral
graphs use an editable grid. Message order and event times drive the
sequence and timing layouts.

**Selecting the important route.** The [diagram review skill](../../.agents/skills/crexx-diagram-review/SKILL.md)
starts with the request, audience and documentation context. An LLM uses
`brief` to compare plausible views, reads the unannotated drawing, then
checks the source relationships and stable IDs. It can usually choose the
priority path itself. Ask the reader when a missing fact would change the
decision. On the parcel workflow, a release auditor follows the direct
Release order → Order ledger entry. A dispatch supervisor follows Book
carrier → Dispatch → Order ledger and needs the packing input to remain
distinct.

For routed graphs, record the decision in the improvement task. This
parcel task tries straightening the booking input while protecting both
ledger entries. The command validates the directed path, checks
that the objective belongs to it and saves the rationale with the result.

```json
{
  "version": 1,
  "task": "Make the booking input to Dispatch easier to trace.",
  "intent": {
    "purpose": "Explain how a booking reaches the dispatch ledger",
    "audience": "Dispatch supervisor",
    "kind": "graph",
    "rationale": "The booking handoff must stay distinguishable from the packing input.",
    "priority_path": ["carrier-dispatch", "dispatch-ledger"]
  },
  "objective": {"metric": "route_length", "id": "carrier-dispatch"},
  "protect_routes": {"release-ledger": 0, "dispatch-ledger": 0},
  "candidates": [
    {"layout": "reroute", "edits": [{"op": "move", "id": "carrier", "dx": 0, "dy": -31.5}]}
  ]
}
```

For a UML message, transition or timed segment, `inspect --span ID`
isolates the original mark and its endpoint owners. Change the semantic
source and render it again to adjust those marks. The display profile
measures their labels and strokes at the intended reading size. A stroke
sample at a deliberate join, such as a waveform step or a hollow arrowhead,
can report low contrast. Check that location in the drawing before deciding
to change its colour.

The business reading profiles recognise shared primary reporting lines and
compound ArchiMate relationship ends. The scorecard measures the reporting
bar and central drop, verifies symbol ownership and construction, and checks
relationship captions against the rendered strokes. The
[business guide](examples/business.md) explains the evidence and the
display-size tolerance.

The activity and state-machine gallery entries let you switch a single
relationship between straight, elbow and curved on the same node positions.
The SVG, editable source and geometry links follow the selection. For a
style preference, add e.g. `"connector_preferences": {"cancelled": "curved"}`
to the state-machine reading profile. `assess` reports the match in
`appearance_advice` and can flag a straight diagonal for visual comparison.
Readability checks such as crossings and shared strokes still use the actual
path. In a communication view, the advisory identifies each numbered
arrow's underlying link and measures the perpendicular distances of its
midpoint and caption baseline anchor from the link line, in world points.

**Measuring flowing connectors.** `scan` and `assess` examine the rendered
line and cubic Bézier paths. They count transverse crossings once at a join,
distinguish touches from crossings and report lengths of coincident runs,
including reversed and subdivided curves. `scan` reports shared centreline
lengths in points, numerical tolerances and any unresolved pairs.
The search uses a 0.001 pt root box and targets 0.001 pt error in shared
curve length. The reading profile leaves coincident dashed ink unresolved
when dash phase matters. The improvement loop checks candidate routes for
new crossings, additional shared length and newly unresolved contacts.

## Acceptance criteria

IDs are stable. **Done (local slice)** is limited to reviewed development
contracts and macOS ARM64 normal Debug checks. **Open** requires stated verification.

| ID | Status | Outcome and verification |
| --- | --- | --- |
| AC01 | Done | Create the subproject directory and this single setup plan. Review the file and changed paths: README only, no implementation or dependency changes. |
| AC02 | Done for the current baseline | AC02 complete for the current native architecture and source-install platforms. Evaluate additional engines, solver capabilities and delivery targets against a named requirement and fixture. See the [positioner contract](#positioner-and-snapshot-api) and [source installation](#installing-the-dynamic-provider-and-using-the-service-example). |
| AC03 | Done (local slice) | A minimal RXPA class provider and direct cREXX consumer produce placement, named-port routing, owned geometry and SVG. Normal Debug `rxc`/`rxas`/`rxlink`/`rxvm` checks cover independent documents, reuse, invalid input, signals/diagnostics, payload copies/finalization, failure preservation and snapshots surviving document close; the independent oracle checks escaped output and geometric invariants. |
| AC04 | Done (local slice) | Automatic positioning and connector routing work with absolute anchors, relative anchors, nudges and adjustable forces. Maintained fixtures check these features, conflicts, explicit refusal of unsupported engine combinations and rerouting after edits against independent expected constraints. |
| AC05 | Done (local slice) | Child objects, container coordinates, bounds and ports remain coherent through layout and edits. Fixtures check nesting, parent movement, boundary connections and invalid containment. |
| AC06 | Done (local slice) | Render artifacts and geometry retain stable model identities through the inspect/edit/rerender loop. A human and a vision-capable LLM each inspect rendered output, make ID-based structured adjustments and rerender. Check deterministic edits and documented repeatability without an embedded LLM service or required GUI. |
| AC07 | Done (local slice) | The reusable RXPA-backed library and Service consumer use a Rexx-defined text format and independently registered shapes without changing the native layout algorithm. The local cREXX toolchain exercises file parsing, shape dispatch, named ports, palette selection and owned SVG/JSON output. |
| AC08 | Done for the agreed two-example corpus | Same-content comparisons with Mermaid on the agreed corpus meet objective readability checks and Adrian's visual acceptance. Check label legibility, unintended overlaps, crossings, connector ambiguity and spacing; record remaining limits without a blanket superiority claim. |
| AC09 | Done for diagram delivery. SAN-016 reported to RXVM. | The installed example passes four-tool consumption on macOS ARM64 and Ubuntu ARM64. The Linux dot and snapshot-lifetime fixture passes. Memcheck reproduces the shared allocator finding with and without the provider. At the next cREXX update containing the RXVM fix, rerun the installed diagram lifecycle consumer under Linux Memcheck. RXVM owns SAN-016 and its closure checks. |
| AC10 | Done (local slice) | Render an editable representative of each of the fourteen UML diagram kinds. Each has its own authoring vocabulary, at least three reading questions and a purpose-based selection guide. Check rendered notation, stable identities, changed inputs and rejected invalid inputs. |
| AC11 | Done (local slice) | A vision-capable LLM can choose a diagram kind and a priority route from the purpose and available model facts, explain its choice and feed it to the improvement loop. Check contrasting purposes on the same graph. |
| AC12 | Done (local slice) | Count transverse contacts and measure shared runs on flowing connectors from the rendered paths. Distinguish coincident paths, touches and crossings, disclose numerical tolerances and unresolved cases, and verify analytic examples. |
| AC13 | Done (local slice) | One Level L syntax front end serves the graph and UML sources. All views support the same versioned header and source conventions, preserve existing sources, and identify syntax errors with physical source locations. Verify direct Rexx and command-line input, malformed files and a clean installed consumer. |
| AC14 | Done (local slice) | Level L supplies parsed declarations and field locations to the new Rexx readers. Verify field boundaries, UTF-8 captions and source-located failures through the CLI. |
| AC15 | Done (local slice) | The plain and partitioned library checkout have the same activity and flow identities, guards and outcomes. Check membership, rejected assignments, handoff routes and a side-by-side reading at the same scale. |
| AC16 | Done (local slice) | An org chart places primary reports under their managers and distinguishes advisory connections. Check multiple levels, parent uniqueness and reporting cycles. |
| AC17 | Done (local slice) | A Gantt chart draws date-scaled tasks, milestones and finish-to-start dependencies. Check intervals, calendar dates, inconsistent dependencies and row-order independence. |
| AC18 | Done (local slice) | Rexx strategy templates interpret typed slots and values. Verify Five Forces, SWOT, PESTLE, Ansoff, the growth-share matrix, strategic comparison and roadmap, including invalid slots and meaningful positions. A Rexx caller can supply a new template using the same Level L syntax and layout. |
| AC19 | Done (local slice) | Two named ArchiMate views share one typed enterprise model. Check stable identities, selected membership, relationship direction and rejection of unsupported triples. |
| AC20 | Done (local slice) | Recognise intended reporting trunks and compound ArchiMate endpoints in the reading scorecard. Diagnose split reporting bars and avoidable jogs below a manager, check symbol integrity and contrast, and retain findings for unrelated strokes. Compare the original and revised library examples at equal scale. |
| AC21 | Done (local slice) | At a 640 CSS pixel documentation width the scorecard detects undersized legacy assignment dots. Both revised Service delivery dots meet the existing 4-pixel minimum, retain their source attachment and contrast, and preserve the other relationships. Compare both enterprise views at equal width and identify remaining reading issues. |
| AC22 | Done (local slice) | A reader can trace a workload through a public system architecture, select the scheduler in the overview, follow a placement decision and a retry in the detail, and return to the same component. Verify the editable sources, projected relationships, navigation and readability at documentation width against the upstream architecture. |
| AC23 | Done (local slice) | At the stated display width, an LLM can identify which peer boxes drift from common guides, how size and gaps vary, and which type or paint roles differ. The inspector reports measured edit candidates. Compare two editable, semantically identical Kubernetes overviews, replay a proposed connector attachment and verify that reading and navigation survive the edit. |
| AC24 | Done (local slice) | Give a fresh LLM the original Kubernetes overview and public inspector. Show its actual edit choices at one publication width, the outcome for the watch caption, and the effects on a second reading task. A reviewer can move a component relationship caption independently and remeasure the drawn ink. |
| AC25 | Done (local slice) | Starting with the local command, a human or LLM can discover supported kinds and their purposes, read the review instructions, and retrieve syntax with a usable example for a chosen kind. Check catalogue coverage and a source round trip without consulting the checkout manually. |
| AC26 | Done (local slice) | Starting from the original Kubernetes overview, an LLM can redesign the whole composition, justify its response to the inspector's findings and deliver a documentation candidate that an independent reader can trace at 640 CSS pixels. Show the actual iterations, including their box movements, at equal width. |
| AC27 | Done (local slice) | After selecting a composition, a reviewer can name its intended row and column guides, measure the drift of each box, and try a separate polish pass. Compare the selected and polished Kubernetes figures at 640 CSS pixels. Verify the reading tasks, connector and caption clarity, and stable model identities. |
| AC28 | Done (local slice) | An ordinary reading assessment proactively identifies plausible missed alignments from the drawing. Each warning explains the structural or visual evidence, affected marks, display-size drift and a possible edit. Compare the selected and polished Kubernetes proofs without supplying any guides. Check positive cases and counterexamples. |
| AC29 | Done (local slice) | A fresh LLM independently completes composition and polish from the original Kubernetes drawing with the public inspector and the earlier designs withheld. A replayable gallery shows every rendered trial at 640 CSS pixels, its parent, the selected composition and final choice, and what the reviewer did with each warning. Verify the content and a separate blind reading. |
| AC30 | Done (local slice) | The ordinary inspector surfaces the stagger between comparable terminal providers in the journey’s chosen diagram. The designer receives the warning without guide input, renders an alternative and explains its choice at 640 CSS pixels. Independent fixtures distinguish a translated pair of matching branches from unrelated levels. |
| AC31 | Done (local slice) | From the reader’s purpose an agent can discover and select any supported view, retrieve its own composition and polish guidance, and receive consistent advice from the ordinary inspector. Replay a same-width visual comparison for every concrete catalogue choice, including swimlanes, each strategy template and both example enterprise projections. Preserve the question and the facts, explain which proof the reviewer chose and why, and check that proposed edits respect positions that encode meaning. |
| AC32 | Done (local slice) | At publication width the graph assessment groups crowded ports and sustained close tracks, verifies intentional directed trunks and flags avoidable facing-port detours. Compare an explicit trunk with independent evenly spaced tracks on the original Shop overview, preserve its relationships and record a fresh designer’s choice and independent trace. |
| AC33 | Done (local slice) | Each of the four core and three supporting C4 views is discoverable, authorable through Level L and renderable through the public tool. Check the scope and relationships at each level, dynamic interaction order and deployment instance placement. At 640 px a reader can find Checkout in the overview and follow it into a matching source-backed detail. |
| AC34 | Done (local slice) | Render the same pie, bar and line chart definitions standalone and embedded in a generic graph. Check values, labels, units and IDs against fixture data, including pie shares and rejection of negative slices or a zero total. Move a parent containing a chart and verify child movement, connector clearance and inspection of an individual data mark. |
| AC35 | Done (local slice) | Two diagram files select different subsets of one shared model. Change a shared fact once and see it in both views. Expand a container, trace a projected relationship to its member IDs and verify that a local placement edit affects only its view. Diagnose missing references, duplicate IDs, missing or cyclic includes and containment cycles at their source locations. The focused `rexx_diagram_shared_views` test covers syntax equivalence, query results and placement replay. |
| AC36 | Done for the local Shop trial | A fresh agent can choose a view and its depth, inspect it, write back a targeted edit and replay it from source. Compare at equal width, verify the intended model or view diff and recover the previous version after a rejected edit. An independent reader checks the primary and competing paths. |
| AC37 | Done for the local macOS ARM64 Shop fixtures, including PDF typography | For each selected output target, render one common scene containing text, a routed edge and a chart. Check declared size, bounds, labels, ports and data marks against the SVG/geometry reference. For Canvas, verify that selecting a scaled mark returns the same stable ID as the inspector. |
| AC38 | Done for the local macOS ARM64 two-client trial | Two local clients exchange a Checkout scene and an edit through a generic broker. After acceptance, lose the acknowledgement and reconnect. Verify one publisher pin change, both attached arrows and the unchanged pricing branch. Reject a new stale edit and an expired pairing code. |
| AC39 | Done for the hosted Checkout pilot | Pair a real Miro board with the local source after checking Hub headroom. Verify an empty initial review, the publisher move, the DSL diff and both connector routes at 640 px. Stop the pilot broker, verify Hub health and retain the public route and DNS record for future demos. |
| AC40 | Done on the operator's Mac and London Hub | With the hosted broker already running, one command on the operator's Mac starts Checkout and publishes its scene. The invitation stays usable for one hour or until paired, and the paired clients can reconnect during the session. Verify the public app loads, private issuance works twice without restarting the service, and another message kind travels through the same channel. |

## Implementation steps

1. **STEP01 — Done: setup.** Establish this directory and plan (AC01).
   No prerequisite; no product implementation in this increment.
2. **STEP02 — Current architecture and source-install baseline complete (AC02).**
   Depends on STEP01. The baseline records the native components, provenance,
   positioner and routing interfaces, build and supported source installations.
3. **STEP03 — Done for local slice: prove the RXPA boundary.** Depends on STEP02.
   Native classes and direct cREXX example provide Graphviz placement, libavoid
   routing, owned results/diagnostics and focused lifecycle checks (AC03).
4. **STEP04 — Done (local slice). Controlled layout and iteration.** Depends on STEP03.
   Add the agreed constraints, child/port behavior, artifact/geometry mapping
   and structured adjustment loop in bounded increments (AC04–AC06).
   **STEP04.1 — Done (local slice):** pluggable dot/neato/Rexx positioning,
   same-input comparison and exact move/pin/reroute/reflow under the contract
   above, including fractional hard anchors; depends on STEP03.

   For the six-node service diagram Adrian prefers dot, followed by the Rexx
   layered positioner, then neato. Keep dot as the starting layout for directed
   examples, Rexx as the editable layered alternative, and neato available for
   free placement and the existing pinned reflow.

   **STEP04.2 — Done (local slice). Curved connectors (AC04, AC06).** The Rexx
   example renders square, rounded and flowing paths on the same dot positions,
   then moves Audit into a connector's path and reroutes. The SVG and JSON
   expose the same checked geometry under the connector styles contract above.

   **STEP04.3 — Done (local slice). Refine a layered layout after an edit
   (AC04, AC06).** Named above relations and hard pins refine existing positions.
   The dot example compares the original layout and a deliberately nudged Cache,
   including rerouted connectors, node movement and proper crossings. The
   component fixtures check conflict diagnostics and preservation of the previous
   result.

   **STEP04.4 — Done (local slice). Soft placement preferences (AC04, AC06).**
   From one captured dot layout, the Rexx example compares the original with
   weak and strong requests to move Worker 30 points right. Both preserve the
   API pin and Cache's 36-point gap. The gallery identifies moved boxes and
   changed connector paths. STEP04.7 adds adjustable edge lengths and movement resistance.

   **STEP04.5 — Done (local slice). Child objects and movable containers
   (AC05, AC06).** Move Service in the dot example, retain child offsets and
   reroute through their ports. The comparison shows both renders at one
   scale. The fixtures also check nesting and routing around unrelated frames.
   STEP04.6 adds connections to ports on the frame itself.

   **STEP04.6 — Done (local slice). Named frame ports.** Resolve, route and
   render edges to all four sides, including edges inside nested containers.

   **STEP04.7 — Done (local slice). Compound placement and adjustable
   refinement.** Place nested dot clusters and refine resolved positions with
   axis pins, alignments, minimum gaps, springs and movement resistance.

   **STEP04.8 — Done (local slice). Visual inspection and edit replay.**
   Apply the human and LLM edits to the moved Service example, export their
   common-scale comparison and verify replay through the public Rexx interface.

   **STEP04.9 — Done (local slice). Gap-aware connector spacing (AC04, AC08).**
   Let Rexx select adaptive spacing for the next routing pass. Use libavoid's
   channel bounds and neighbouring segments to spread parallel runs up to a
   readability target and compress them where obstacles leave less room.
   Keep the existing compact routing as the default. Compare the two modes
   after moving Database right, then widen the bottleneck at Audit to check
   the response. Measure actual parallel runs at identical node positions
   for each pair and preserve exact port attachments and obstacle clearance.

5. **STEP05 — Done (local slice). Rexx authoring.** The text reader,
   shape registry, Service cylinder and theme comparison use the STEP03–STEP04
   library and geometry contracts (AC07).
   **STEP05.1 — Done (local slice). UML authoring examples (AC07).** Object
   instances and chronological interactions use generic text runs and anchored spans.
   **STEP05.2 — Done (local slice). Nested activations and self-calls (AC07).**
   The cache-miss interaction shows API assembling and caching a summary during
   a nested execution before replying to Client. In `activations on` mode Rexx
   pairs synchronous calls and replies, offsets nested executions and attaches
   messages to the facing side of the active bar.
   Node-relative rectangles and rightward loop spans carry the drawing through
   RXPA into SVG and geometry JSON. The package checks cover nesting, movement
   with the owning node, invalid call stacks and existing sequence files.
6. **STEP06 — Agreed visual corpus and diagram delivery complete.** Depends on
   STEP04–STEP05. AC08 covers the Service flowchart and cache-miss sequence.
   The dynamic source install and functional checks pass on both selected
   systems. RXVM tracks the Linux allocator finding under SAN-016.

   **STEP06.1 — Done for the agreed corpus. Reading and inspecting diagrams (AC08).**
   The compact/adaptive Service inspection is implemented. STEP06.4 covers
   the cache-miss sequence and STEP06.6 covers the Service flowchart.
   Record a few reading questions and their answers from the source, including
   which connector reaches each Database port and which API execution writes
   to Cache. Present each render on its own at its intended display size.
   A vision model answers from the image before it sees source, geometry or
   the other rendering. Check answers against the source and allow uncertainty.

   Give the reviewer a second pass with a read-only inspector over SVG and
   geometry. Count graph edges, messages, lifelines and activations separately.
   Return local findings with object IDs, bounds and units so the reviewer can
   zoom to a cramped run, identify a clipped label or check an endpoint.
   Measure drawn paths and rendered text at the review size. Distinguish shared
   ports, guide crossings and intentionally overlapping activation bars from
   collisions. Report parallel clearance together with the length over which
   it persists. Judge alignment against a declared rank, group or lifeline.
   Record text size after fitting to the viewport and space available for labels.

   Try the inspector on the existing compact/adaptive routing variants first.
   For the external comparison, pin Mermaid's version and configuration, match
   semantic content and use the same display budget. Record unsupported
   notation explicitly. Compare anonymous A/B renders in both orders, allow a
   tie, and collect Adrian's independent preference. Compare readability and
   appearance separately. Use common rendered measurements for both systems;
   cREXX-specific diagnostics can then explain a finding and guide one edit.
   STEP06.4 and STEP06.6 record the visual choices on the two example pairs.
   Qualifying any larger corpus requires its own comparison.

   **STEP06.2 — Done for the first local Service scorecard (AC08).** A
   versioned, executable Rexx profile declares the Service identities, paint
   roles, thresholds and rules. Report required constraints, raw complexity
   and independent composition, traceability and palette scores. Every rule
   retains its measured value, units, affected IDs and outcome. An unsupported
   measurement stays visible in the denominator. The maintained examples
   compare compact with adaptive on identical nodes, and daylight with
   midnight on identical paths. The checks cover reproducibility, changed
   policy, a lost pin and a deliberately degraded label. The controlled
   edit scores the shared-port and named-port daylight drawings separately.
   In the blind reread, the two arrowheads became individually traceable
   after selecting the named ports. The four other edge paths and all node
   coordinates are identical. STEP06.4 and STEP06.6 cover the paired
   Mermaid comparisons and Adrian's choices.

   **STEP06.3 — Done for the local rounded Service example (AC08).** The
   existing clearance rules measure the trimmed parallel segments of the
   emitted paths. The inspector reports local bend proximity separately.
   The daylight and midnight Database close-ups show the limiting geometry.
   Checks cover independently calculated stroke gaps, interior Bézier
   witnesses, display coordinates and the minimum qualifying run length.

   **STEP06.4 — Done for the cache-miss sequence pair (AC08).**
   Use the existing four participants, ten messages and nested API activation
   as the first sequence pair. Match the messages, activation ownership and
   display width on a pinned Mermaid render. Read each anonymised rendering
   before comparing the pair in both orders. Check answers against
   `examples/service.sequence`. Adrian preferred the cREXX rendering for
   tracing the nested Cache write and for documentation appearance. Keep
   the matched inputs and reproduction instructions with the example.
   Readers can distinguish the parent and child executions at the ends
   of the cREXX self-call and self-return. The review tool also reports
   which message-label bounds intersect an activation rectangle.

   **STEP06.5 — Source installation complete, allocator finding reported (AC09).**
   The component installs the dynamic provider, four Rexx modules and the
   runnable Service example. A separate consumer uses the installed files
   to produce and check both Service themes on macOS ARM64 and Ubuntu
   ARM64. Linux also runs the automatic dot and snapshot-lifetime fixture.
   The provider-free control reproduces the Linux Memcheck finding in the
   VM allocator. When the diagram component adopts a cREXX version containing
   the repair, repeat the installed Linux lifecycle check under Memcheck.

   **STEP06.6 — Done for the paired Service flowcharts (AC08).** The daylight
   example and the pinned Mermaid ELK baseline match on the six labelled
   nodes, six directed edges, Service membership and storage cylinder.
   The baseline leaves incoming port order to its layout. Both complete
   drawings use the same display width. Adrian preferred cREXX for tracing
   the Database and Audit inputs and for documentation appearance.
   Blind readers agreed about the endpoints and differed on ease of
   tracing. A future edit can target the brief shared departures from
   API and Worker, while preserving the clear Database arrivals.

   **STEP06.7 — Done for the local parcel dispatch example (AC06, AC08).**
   The comparison preserves the business graph and paint across dot's
   initial placement, a narrower folded layout, and a port edit that
   separates branch departures and arrivals with all nodes fixed. The
   gallery shows all three on a common scale with matched junction details.
   This example extends the gallery beyond the accepted two-example visual corpus.

   **STEP06.8 — Done for local whole-diagram inspection (AC06, AC08).**
   Discover difficult routes without a target ID. Inspect an object, port,
   directed path or region with an SVG crop and measurements in world points.
   Distinguish travel imposed by endpoint positions from routing detours.

   **STEP06.9 — Done for local reversible edits (AC04, AC06).** Branch from
   an editable source, apply ID-based edits through Rexx, reroute or reflow,
   and replay a chosen branch. Compare all moved objects, changed ports and
   drawn routes in common world coordinates. Preserve the baseline on failure.

   **STEP06.10 — Done for local graph and sequence reading profiles (AC08).** Apply Rexx
   reading profiles to fitted graph and sequence drawings. Return measured
   evidence for text, arrows, contrast, shared runs, crossings and sequence
   labels near activations. Report unsupported measurements explicitly.

   **STEP06.11 — Done for the local improvement loop on unseen input (AC06, AC08).**
   One local command compares bounded alternatives with the baseline and
   retains a replayable choice and editable source. An independent editor
   used it on the print-proof graph. A blind reader identified the separate
   arrivals at Release proof and the unchanged dependencies of the archive
   and press. The agreed Mermaid comparison corpus stays as defined in AC08.

7. **STEP07 — Done (local slice). UML suite and purpose-led review.** Use the
   [OMG UML 2.5.1 specification](https://www.omg.org/spec/UML/2.5.1/)
   as the notation reference. Deliver the suite as documented authoring
   subsets with working examples. Broader UML semantics and interchange
   require separate qualification.

   **STEP07.1 — Done (local slice) (AC12).** Extend inspection and reading checks
   from straight runs to the visible flowing paths.

   **STEP07.2 — Done (local slice) (AC10).** Add class, component, composite
   structure, deployment, package and profile views alongside object diagrams.

   **STEP07.3 — Done (local slice) (AC10).** Add use case, activity, state machine,
   communication, interaction overview and timing views alongside sequences.

   **STEP07.4 — Done (local slice) (AC10, AC11).** Give the LLM the purpose,
   decision questions, notation-specific reading questions and route evidence.
   Keep the reason for its choice with the executable task. Verify the suite
   through the local command and compare contrasting purpose-led decisions.

   **STEP07.5 — Done (local slice) (AC10, AC11).** Audit the v1 source reference
   against the Rexx readers and identify their relationship to the Level L
   toolkit. Give authors a choice of straight, elbow and curved lines on
   activity flows and state transitions. Let reviewers weigh that choice
   against the reading task. Bring numbered communication arrows closer
   to their link while preserving direction, order and legibility. Check
   the three rendered examples and the geometry used by the inspector.

   **STEP07.6 — Done (local slice) (AC10, AC13).** Use Level L to read the authored
   diagram languages through a common syntax front end. Preserve the
   existing source examples, Rexx extension points and notation-specific
   semantic checks. Document common conventions, exercise malformed input
   through the public readers and verify that diagnostics identify the
   source location and the expected syntax.

8. **STEP08 — Done (local slice). Process, organisation, schedule, strategy and enterprise views.**
   Extend the common Level L language and native diagram output. Preserve the
   meaning of ownership, reporting lines, time, strategic categories and
   enterprise relationships as the presentation changes.
   - **STEP08.1 — Done (local slice) (AC14, AC15).** Pass source-located declarations to Rexx. Add
     lanes and automatic activity placement. Compare the library checkout with
     its partitioned version and trace the restricted handoff.
   - **STEP08.2 — Done (local slice) (AC16).** Add an automatically placed reporting hierarchy with
     secondary advisory relationships.
   - **STEP08.3 — Done (local slice) (AC17).** Add calendar-date bars, milestones and finish-to-start
     links with schedule validation.
   - **STEP08.4 — Done (local slice) (AC18).** Add category, radial and matrix strategy layouts with
     named Rexx templates.
   - **STEP08.5 — Done (local slice) (AC19).** Render two projections of a bounded ArchiMate 4 model
     and validate its supported relationship subset.

   - **STEP08.6 — Done (local slice) (AC16, AC19, AC20).** Draw a common bar for primary
     reports and align the central report where possible. Assess the rendered
     branch and ArchiMate endpoint marks as groups. Keep a defective drawing
     as a regression and inspect both enterprise projections at reading size.
   - **STEP08.7 — Done (local slice) (AC20, AC21).** Use Rexx to draw larger assignment dots
     with the existing five strokes per mark. Support stroke width in native
     spans and replay. Recognise both constructions and use the measured ink at
     the documentation width to judge their size.
   - **STEP08.8 — Done (local slice) (AC22).** Use the Kubernetes control plane and a worker
     as a published example. Pair a component overview with an activity view
     for scheduling, link them by component ID and qualify the reader's path.
     Distribute coincident arrivals along a shared side of a UML component interface
     so usage chevrons and provider triangles retain distinct tips.
   - **STEP08.9 — Done (local slice) (AC23).** Extend the public reading assessment with
     alignment, peer dimensions, spacing rhythm, proportion, typography and
     colour evidence. Use the Kubernetes overview for a same-width before
     and after. Qualify small counterexamples and keep design preferences
     advisory alongside the existing reading thresholds. Allow a component
     relationship to name a percentage along its target interface side in
     Level L. Preserve existing automatic arrivals. Have the inspector
     propose a kubelet watch attachment, render the candidate, then verify
     that only its connector changed and the arrival hint cleared.
   - **STEP08.10 — Done (local slice) (AC24).** Expose the native span caption offset through
     the component language as `caption-offset RELATIONSHIP DX DY`. Level L
     parses signed coordinates and Rexx resolves the relationship. Let the
     reviewer select, try and retain edits from the original with the prior
     revision withheld. Show each rendered trial at 640 CSS pixels with its
     decision, relationship identities and measured readability trade-offs.
   - **STEP08.11 — Done (local slice) (AC25).** Expose the owning selection catalogue, review
     skill and language reference through the diagram command, preserving
     its existing JSON discovery interface.
   - **STEP08.12 — Done (local slice) (AC26).** Review layout, caption association, visual
     hierarchy and all reading findings under the whole-page commission.
     Verify compound realization contrast against its real backdrop. Compare
     original, trials and selection with the original profile, then obtain a
     blind reading before presenting the recommended version.
   - **STEP08.13 — Done (local slice) (AC27).** Separate composition selection from final polish.
     Give the reviewer a way to measure chosen guides even when a box lies
     outside the automatic near-alignment tolerance. Use the selected composition
     as the control, replay the local edits, and compare the two proofs at reading size.
   - **STEP08.14 — Done (local slice) (AC28).** Infer likely continuations, parallel branch rows
     and recurring outer edges from box and relationship geometry. Surface
     actionable advice in the ordinary hints and verify which warnings clear after polish.
   - **STEP08.15 — Done (local slice) (AC29).** Use one fresh designer for both stages. Freeze the
     composition before polish. Record its edits and warning decisions, replay its
     renders with the same profile and show the final proof to a fresh reader.
   - **STEP08.16 — Done (local slice) (AC30).** Recognise displaced but structurally equivalent
     terminal branches. Reinspect the previous final figure, keep the original
     six-stage decisions attributable to their author, and show the designer’s
     follow-up decision beside the 640-pixel proofs.
   - **STEP08.17 — Done (local slice) (AC31).** Reconcile discovery, the brief, review skill,
     reading profile and inspector. Test the review rules against editable
     pairs at documentation width and expose the decisions in a gallery.
   - **STEP08.18 — Done (local slice) (AC32).** Expose connector groups and their member IDs, clear ink gaps, run lengths and edit choices through ordinary assessment and hints. Author shared versus separated fan-out through the public graph workflow. Exempt only verified shared ink. Exercise false connectivity, independent tracks, short joins, publication scale and a simple detour before the Shop trial.

9. **STEP09 — Done (local slice) (AC33–AC34).** Start
   with a C4 system context and container pair, then add component and code
   drill-downs and the three supporting views. Start chart support with one
   pie object used standalone and embedded, then exercise the same contract
   with bar and line charts. Give each addition syntax help, notation-specific
   guidance, a source fixture and a publication-width reading test.
   - **STEP09.1 — Done (local slice), system context and container (AC33).** Register both kinds in
     the common Level L reader, Rexx renderer and public authoring/review
     commands. Keep Checkout a capability of the Shop at context level and a
     named application inside the same Shop boundary at container level.
     Check scope errors, relationship identity and direction, both renders at
     640 px, and whether a reader given only the pictures can follow the handoff.
   - **STEP09.2 — Done (local slice), remaining C4 views (AC33).** Follow Checkout into its components
     and Go code, then show the landscape, the order of interactions on a
     successful checkout and the deployment of named instances. Verify source
     identities, boundary membership, interaction numbers and instance mappings.
   - **STEP09.3 — Done (local slice), chart objects (AC34).** Author pie, bar and line figures in Rexx,
     then place those same definitions in a generic diagram. Verify the marks,
     quantities, bounds, error cases and a container move with connector rerouting.
   - **STEP09.4 — Done (local slice), palette reading (AC33–AC34).** Publish at 640 px, inspect each
     view for its reader's question and have an independent reader trace the
     architecture and interpret the charts.
10. **STEP10 — DSL and shared-model revision (AC35).** STEP10.1–10.5 are
    complete in the local macOS Debug component.
    - **STEP10.1 · Language, help and diagnostics, done locally (D10.1–2, D10.9).** Test
      v1 preservation, v2 field order, conversion and repair on a Shop view
      and a view with a semantic axis. Replay representative v1 palette files.
    - **STEP10.2 · Model and views, done locally (D10.3–5).** Share Shop facts across two
      files. Check local overrides, import identity, invalid types, unresolved
      endpoints and cycles against the relevant source spans.
    - **STEP10.3 · Discovery and summaries, done locally (D10.6).** Exercise queries
      through the public tool and Rexx. Verify exact group membership,
      direction, drill-down and traversal of a scoped part of a larger model.
    - **STEP10.4 · Placement and replay, done locally (D10.7–9).** Place automatically,
      nudge one item, pin one axis and compare reroute with reflow. Reparse
      the placed DSL and compare bounds, ports and paths with the published
      geometry at its declared precision. Reject a stale edit and name a
      forbidden edit on a semantic axis.
    - **STEP10.5 · DSLSH compatibility trial, done locally (D10.10).** Use the v2 Level L
      token stream and Rexx field checks on DSLSH's live buffer. Project their
      ranges into the DSLSH parser result. Exercise the Shop detail in one
      parser-tester session, introduce a field typo and an unfinished quote,
      then restore the source. Compare Unicode ranges, messages and suggested
      field repair with the public CLI. Wider editor integration is separate.
11. **STEP11 — Inspector and editing revision complete for the local Shop trial (AC36).** Use shared
    model and view IDs from STEP10 to scope findings, source edits and replay.
    Compare the agent’s selection, composition and final polish on unseen input.
    - **STEP11.1 · Current workflow and limitations, documented.** The
      [walkthrough](#how-an-agent-reviews-a-drawing-today) follows the Shop
      overview into its detail and identifies the gaps between inspection,
      source edits and verification of the reader's answer.
    - **STEP11.2 · View evidence comparison, done in the local component (AC36).**
      Given the reader's question and agent-selected model IDs, distinguish a
      directly visible mark, a relationship carried by a summary arrow and
      an absent fact. Match declarations across import aliases and identify
      the marks and source locations to inspect. Check the Shop overview and
      detail against their drawn marks, including an unrelated same-spelling
      ID and an unknown ID. The agent retains the choice of view.
    - **STEP11.3 · Source edit and recovery, done for the Shop trial (AC36).** Give a fresh
      designer the Shop publication and pricing paths and the public tools.
      Compare the chosen view before and after its edit at 640 px. Accept
      a candidate version of that view only after checking its drawing
      revision, resolving the DSL and laying it out. Verify the source diff,
      unchanged shared facts and replay; exercise a rejected edit and have
      a blind reader trace publication and its competing pricing branch.
12. **STEP12 — Output targets and editor round trips (AC37–AC40).** Use the shared scene and
    the STEP11 inspection contract to evaluate PNG, PDF and Canvas. Select
    and qualify each backend against the same fixtures.
    - **STEP12.1 · Local export comparison, done on macOS ARM64.** Render both Shop fixtures from
      their resolved drawings. Check the publication size, visual fidelity
      and scaled Canvas selection. Keep platform and wider notation checks open.
      The PDF font check compares the chart heading's visible width and ink
      density with SVG at 640 px. It also checks text extraction, vector
      artwork and the 480-point page.
    - **STEP12.2 · Editable Miro graph export implemented.** Export resolved
      rectangles and directed connectors with their attachment fractions and
      captions. Check original item identities, moves and label edits in the
      local SDK contract. The registered app's insertion of four shapes and
      three attached connectors, empty initial review and readback of a single
      publisher move are verified on a live Miro developer-team board.
      **File-based drawing verified for the Shop publishing and Checkout views.** The
      [Shop publishing view](examples/astronomy-shop/shared/publish-event.diagram)
      exports two native rectangles and their labelled connector. Miro's Visio
      importer creates the board from that file. Moving Kafka reroutes the
      imported arrow and preserves both named endpoints. The
      [branched Checkout view](examples/astronomy-shop/shared/checkout-paths-revised.diagram)
      imports as four rectangles and three labelled connectors. Moving Order
      publisher down to the Money arithmetic row reroutes its incoming arrow
      from Order handler and its outgoing arrow to Kafka. The separate
      Totals prices arrow stays in place.
    - **STEP12.3 · Board changes back to source, first slice implemented.**
      Translate moves and plain captions into a revision-bound view candidate.
      Review the diff, accept it with `view-edit` and redraw. Check that imports
      retain their original bytes and that stale, copied and reconnected items
      cannot silently change a view. Both the registered app and the file-based
      Checkout trial reproduce the same vertical pin change and preserve the
      pricing branch on a fresh layout. Chart data,
      structural edits and shared model changes remain open.
    - **STEP12.4 · Local two-client broker (AC38), done for Checkout.** Pair a source
      client and an editor through a loopback HTTP service with single-use codes,
      bounded session state and replay of unacknowledged messages. Keep payload
      semantics and revision checks in the clients. Use the four-box Checkout
      to exercise lost acknowledgement, reconnect and rejection. Hosting and
      browser integration are separate decisions.
    - **STEP12.5 · Hosted Checkout pilot (AC39), done.** Measure spare memory, CPU
      and disk on the Hub micro instance under ordinary traffic before starting
      the broker behind the demo HTTPS route. Pair one local source client and the app on a
      fresh Miro board. Verify an empty initial review, move Order publisher,
      accept its revision-bound edit, redraw at 640 px and check both publisher
      attachments and the pricing branch. Stop the pilot service and verify Hub
      health. Web Hosting and Outreach retains the public route and its DNS record
      for subsequent PoCs and demos.
    - **STEP12.6 · Always-available demo broker and local session start (AC40), done.**
      Keep the supervised, capped loopback broker on the existing route. Use
      the operator's existing private access to start a session, write a private
      local handoff and publish the four-box example in one command. Let users
      retrieve their pending invitation and finish a session locally. Preserve
      kind-tagged JSON, application-owned semantics and the Miro adapter.
      Verify invitation expiry, single use, reconnect, a non-diagram exchange
      and the standing service independently of the production Hub.

Each implementation increment selects checks for its changed mechanism.
STEP06 records the agreed visual and source-installation boundaries. Release,
binary redistribution and further platform or notation claims have separate gates.
