# Ask questions about a shared graph

From the installed `Graph-proofs` or `Booking` directory, add the sibling
executable directory to the current shell before running the examples.

```sh
export PATH="$(cd ../bin && pwd):$PATH"
```

Run `crexx-diagram proof --help` for command syntax. Supply a **diagram 2**
model or a view of one. The command resolves the root and its imports,
validates them and uses the complete model facts. Two views of the same
facts produce the same evidence. A view can provide fewer marks than a
proof needs, and a summary arrow can stand for several model relationships.
Follow the returned model IDs into a suitable detail view or to the
source spans in the JSON.

Name the relationship types that express the question. Include more than
one with repeated `--type`. The graph follows only the selected types.
`--direction forward` follows authored `from → to`. `--direction reverse`
follows `to → from`. Symmetric relationships can be followed either way.
Every witness step gives both its traversal endpoints and the endpoints
as authored.

| Question | Specify | Read the result |
| --- | --- | --- |
| What could a change affect? | `impact --from ID`, repeated for more starting IDs | `nodes` lists the starts and those reached from any start. Each has a shortest typed path. |
| What can we reach, and which nodes can finish? | `reachability --from ID --to GOAL`, with either option repeatable | `reachable` means there is a path from any entry. `can_finish` means there is a path to any goal. Read `unreachable_goals` and `stuck_from_entries` for the named goals and reported dead ends. |
| Must every path to the target visit the gate? | `dominance --from ID --to TARGET --via GATE`, with repeatable entries | `dominated` requires a reachable target. `bypass` gives a path from an entry that avoids the gate. `unreachable` means the selected graph cannot answer whether the gate is required on a route to that target. |
| Which subjects have a direct trace link? | `coverage --source-type TYPE --target-type TYPE` | Each subject is a node of the source type. A link covers it when the directed traversal goes directly to a node of the target type. `missing_in_model` names subjects without such a link. |

Seeds count as reachable from themselves, and a goal can finish at itself.
Those paths contain one node and zero relationships. A gate at an entry or
target counts as visited. Choose a distinct intermediate gate to ask about a
check performed between the endpoints.

Reachability reports all model nodes by default, including isolated nodes.
Repeat `--node-type` to select the types that appear in the report.
Traversal still uses all model nodes and the chosen relationship types.
With multiple entries the results combine their reach. Run one entry per
query when the question requires each entry to reach a goal independently.
For alternatives such as success and cancellation, supply the goals that
count as completion for your question. Can finish means **some path** can
finish. A retry loop can have an exit even when some executions would
keep retrying.

Treat each answer as conditional on `scope`. An omitted entry, target, or
relationship type can change the result. A declared type with no matching
facts produces a warning. Coverage with zero source nodes returns
`unknown`. An unknown ID or type is an argument error. An invalid model
returns its validation diagnostics and `outcome: "unknown"`.
Both failures suppress graph conclusions. Computed outcomes, including
gaps, an unreachable goal, and a bypass, exit with status 0. Model failures
exit with 1 and malformed questions exit with 2.

Shortest witnesses are reproducible. Equal-length routes use the supplied
entry or goal order and the model's canonical relationship ID order.
`node_ids`, `relationship_ids` and `steps` describe the same path in
traversal order. Each step carries its type and the source span of the
corresponding model fact. Node reports also carry source spans. The report
includes each witness in full, so its size grows with the number and length
of the paths.

These operations establish structural properties of the authored facts.
They cannot evaluate guards, conditions on edge sequences, data state,
timing, or whether a real world path can execute. A missing link is missing
in the selected model. A declared inspection or verification link alone
gives no result about whether that check ran or passed.

## Document release

Start inside this directory, or use its path for each source file.
In the model a dependent work step points to its prerequisite. To find
what could change after editing the draft, follow `requires` in reverse.
The path to `release` goes through `review`.

```sh
crexx-diagram proof release.model impact --type requires --direction reverse --from draft
crexx-diagram proof release.model reachability --type next-step --direction forward \
  --from draft --to release --node-type work-step
```

The reachability answer includes the draft retry through review. It also
reports that `archive` is reachable and cannot finish at `release`.
`isolated` is neither reachable nor able to finish. Compare
[the overview](release-overview.diagram) and
[the review detail](release-detail.diagram) by substituting either view
for `release.model` in the same question.

```sh
for model in release.model release-broken.model release-repaired.model; do
  crexx-diagram proof "$model" dominance --type next-step --direction forward \
    --from invited-review --from expedited-entry --to release --via review
done
```

The [baseline](release.model) requires `review`.
The [broken model](release-broken.model) adds `skip-review` from the second
entry to publication. The [repair](release-repaired.model) follows the reviewed
route and adds the missing inspection for illustration rights.

```sh
for model in release.model release-repaired.model; do
  crexx-diagram proof "$model" coverage --type checks --direction reverse \
    --source-type obligation --target-type inspection
done
```

In the first answer `image-rights` lacks an inspection. Its existing
`checks` relationship from the release work step has a different
endpoint type. The repair supplies `check-rights` from `rights-review`.

## Library booking

Run these commands from the bundled `Booking` directory or from
`examples/booking` in the source tree.
Navigation points in the direction a reader can move. Every modeled path
from slot selection to saving passes the availability check in the baseline
and repaired models. The broken model returns evidence of the `bypass-check`
edge from `review-booking` straight to `save-booking`.

```sh
for model in booking.model booking-broken.model booking-repaired.model; do
  crexx-diagram proof "$model" dominance --type navigates --direction forward \
    --from choose-slot --to save-booking --via validate-slot
done
```

Trace links are authored from test cases to criteria. Ask coverage
in reverse to find the tests declared for each criterion. The repaired
model adds `retry-flow` for the previously uncovered `ac-retry`.

```sh
for model in booking.model booking-repaired.model; do
  crexx-diagram proof "$model" coverage --type verifies --direction reverse \
    --source-type criterion --target-type test-case
done
```
