# Level L diagnostics and bounded recovery

Level L distinguishes malformed source, unsupported grammar/backend contracts,
resource exhaustion, strict syntax rejection, accepted forests and recovered
inspection results. A resource stop does not prove that a language is invalid;
a recovered tree does not authorize execution. The [user guide](user-guide.md)
teaches the public surface. The [generic plan](../../research/level-l/PLAN.md)
owns remaining language and diagnostic acceptance; the
[retained-contract boundary](../../research/level-l/toolchain/PLAN.md#retained-contracts)
separates implemented shared services from wider qualification.

## What grammar authors receive

`llfront` uses the generated specification lexer, token stage and LL(1) parser
in the proper L1/L2 readers. The L0 seed retains its deliberately smaller
first-error contract. The frontend owns declaration names, locations, capture
and AST contracts; each backend owns its capability decision. Unsupported
semantics and unproved progress are distinct from construction limits.

Named lexical `malformed`/`otherwise` messages and EOF metadata are delivered.
Nonempty quoted spelling in a parser with `input tokens` is refused: declare a
token, emit it from the lexer and use that token's name. Duplicate token IDs,
invalid Unicode scalars and recursive character sets fail admission.

Both generation routes deliver `tree rule ... kind ... arity ...` projection
schemas and `then tree` AST mappings. Projection checks arity instead of
truncating extra children; AST construction checks field types/cardinality and
retains source ownership. Invalid or ambiguous parse results cannot become a
clean application tree. See [tree and AST use](user-guide.md#application-trees-with-then-tree).

Comment admission checks named forms, delimiters and opacity. Duplicate openers
report their declaration locations. Invalid, nullable, recursive or overlapping
`outside` patterns and unsupported qualifiers are rejected. An unclosed block
or nested comment reports its name and original opening byte range.

## What target-language users receive

Strict parsing keeps the original source bytes and returns an unexpected
lexeme, an expected-token description and the original byte offset. Authored
rule messages use `{found}`, `{expected}` and `{rule}`; substitutions run once,
so source text is never interpreted as another template. Named-rule contexts
belong to the actual failing parse route, not every rule that uses a token.

LR expectations simulate reductions on a private copy of the actual stack
before admitting a shift or EOF acceptance. LL/PEG and Earley use their own
recognition evidence. Diagnostic traversal consumes the parser's work allowance;
exhaustion is a resource result, not a fabricated expected set. Pratt and
regional errors also include the unexpected lexeme, with the region opener
identified when an embedded parse fails.

`llsource..diagnostic` renders an original byte offset as line, Unicode-scalar
column, excerpt and caret. LF, CRLF and CR share the source-index contract.
The default escaped view gives deterministic ASCII marker positions for tabs,
controls and non-ASCII scalars. The optional `unicode` view preserves spelling
but does not promise font-dependent display-cell alignment. Malformed UTF-8 is
reported without decoding damaged bytes. Related ranges and complete
construct-context chains are not a general structured diagnostic API.

An unclosed string can still be reported as an unmatched opening quote; the
library does not infer an arbitrary language's closing delimiter. A complete
quoted string remains opaque to comment recognition under the declared
shielding rule. General nested-string recovery is not supplied implicitly.

## Resynchronization in the product

The proper specification readers can inspect isolated declaration candidates
after syntax damage. Lexical quote/comment damage uses line-aligned declaration
boundaries outside recognized valid strings/comments. Candidate names and
additional diagnostics are inspection data: the original document stays failed,
and generation publishes no artifact. This is not compilation of repaired
source or a general token insertion/deletion search.

`llrecover.request` is the separate target recovery API. Its admitted profile
requires a declared root synchronization token, flat records, no token stages
and a positive error allowance. It can mask malformed UTF-8 only in a working
copy, retain the original damaged ranges and skip the containing synchronization
interval. Regional delimiters keep synchronization inside an expression from
becoming an outer record boundary. Every further attempt must skip tokens or
stop within the declared error allowance. Unclosed target block comments remain
unrecoverable.

Recovery returns distinct clean, recovered, resource, contract, unrecoverable
and forest outcomes. Recovered ASTs retain damage records and recovered origin;
rewriting them does not erase that status. Diagnostic order follows the original
source, independently of which pipeline stage discovered the problem first.
Strict parsing continues to reject malformed encoding. Consumers must require
a clean result before execution.

## Backend and research boundaries

The product supports the admitted DFA, LL(1), canonical LR(1), ordinary packrat,
Pratt and Earley routes, including checked LR/Pratt regions. Earley acceptance
with multiple or cyclic derivations is a forest inspection outcome, not an
automatically chosen tree. Backend conflict messages distinguish a construction
limit, an unsupported profile and a conflict; an LR conflict alone does not
prove grammar ambiguity.

Research LR local repair, labelled PEG recovery, Pika island inspection and
Squirrel/c14 analysis have different objectives. Their research controls do not
provide an automatic product fallback, a global minimum-edit theorem or proof
of useful diagnostics for every source language. Reference semantics and
counterexamples remain in the research owners, including the
[recovery contract](../../research/level-l/RECOVERY.md).

## Remaining work and qualification

Remaining programme obligations include wider nested/token-stage recovery,
captured-message context, structured related locations, display-cell policy and
human assessment of diagnostic usefulness. Local edit search and bounded
ambiguity witnesses require their own admitted contract before delivery. Keep
these obligations in the authoritative plan. The retained diagnostic IDs refer
to these current boundaries, not to the superseded first-error baseline:

| ID | Delivered contract and remaining duty |
|---|---|
| LL-D01 | Lexical diagnostics, EOF metadata and tree/AST mappings are delivered. New declarations must still act as documented or fail admission. |
| LL-D02 | Original byte/scalar coordinates and line endings are implemented. Consistent structured related ranges and richer semantic locations remain programme work. |
| LL-D03 | Unbound token literals and duplicate IDs are refused. Richer conflict explanations and bounded ambiguity witnesses remain separate work. |
| LL-D04 | Unexpected lexemes, rule messages and stack-checked LR expectations are implemented. Captured context and complete construct chains remain open. |
| LL-D05 | Specification resynchronization and explicit flat-record target recovery are implemented. Wider nested/token-stage repair remains open. |
| LL-D06 | Escaped caret presentation is deterministic. Display-cell alignment is outside the current Unicode view. |

Maintained common-surface, tree/AST, diagnostic, comment and recovery fixtures
cover authored messages, literal refusal, projection arity, stack-checked
expectations, encoding/line endings, retained later records, damage provenance,
limits and no artifact/execution after failure. They are independent executable
oracles for these bounded contracts. Their existence is not a claim that a new
source review ran them or completed wider platform/language acceptance.
