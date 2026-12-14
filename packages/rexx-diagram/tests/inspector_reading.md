# Independent reading check

Use this small panel alongside the deterministic [inspection matrix](../examples/alpha-matrix.md).
Each task covers a different reading risk. Draw each source through the public
command and export a fresh, unannotated PNG with `--width 640`. Use A through D
as filenames. Only give the reader the images and the questions in the first
table. Keep the sources, inspector output, interpretations and expected answers
out of the reader's context. Ask the reader to flag any misleading first
impression, uncertain label or alternative interpretation.

| Image | Question |
| --- | --- |
| A | Who acts when borrowing is restricted and where do the paths rejoin? |
| B | Who checks availability, who records a loan and what reply goes back to the desk? |
| C | What happens if only the contact number is confirmed? When can a ride be assigned? |
| D | Who starts this interaction, and in what order do the remaining parties receive requests? What does the last recipient store? |

## Reviewer key

| Source | Required distinctions |
| --- | --- |
| [A](../examples/business/checkout-lanes.diagram) | The Desk explains the limits. The restricted and eligible branches meet at the merge in the Lending service lane before the end. The restricted branch does not issue a copy. |
| [B](../examples/uml/sequence.sequence) | Catalogue handles the availability query. Loan service records the loan in a self-call. The desk receives confirmation of the due date. |
| [C](../examples/clinic/pickup-rules.diagram) | With the contact number alone the desk needs to confirm the pickup point. Both confirmations are required for assignment. |
| [D](../examples/astronomy-shop/c4-dynamic.diagram) | Frontend calls Checkout. Checkout calls Payment, Shipping and Kafka in that order. Kafka stores order events. |

Check each required distinction independently. Report a wrong or missing
answer separately from a correct but hesitant reading. For an error, first
check the source fact and whether it was selected. Then inspect the visible
objects and captions at the same width. A reader disagreement remains open
even if all applicable geometry checks passed. Change one thing, export
again and use a fresh reader for a comparison. Keep the original as a control.
One successful reader establishes a result for these questions only.
