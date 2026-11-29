# Independent argument, receiver and attribute targets

These RXAS programs state the semantic expectations for the
[receiver and value-argument contract](../../docs/inlining_design.md#receiver-and-value-argument-contract).
They are authored independently of compiler output and are shared witnesses for
the changed passing-mode and attribute-access risks, rather than register-by-register goldens for
every source fixture.

| Target | Shared source/golden families | Independent obligation |
|---|---|---|
| [inline_scalar_literal.rxas](inline_scalar_literal.rxas) | `inline_scalar_literal_contract` | Loop-local literal calls yield `9`; signed extremes and Boolean literals remain exact. Writable, register-only and reference-bearing formals retain storage. An omitted default executes once, and first-actual conversion precedes later-actual effects. A dominating right Boolean constant still evaluates the left operand. Integer IF branches consume linked operands before both exit cleanups; ordered calls and constant early/final results retain their outcomes. |
| [inline_call_cost.rxas](inline_call_cost.rxas) | `inline_late_profitability_guard` | Four scalar additions produce `14`; a fresh owned value containing integers `1..64` sums to `2080`. This independent ordinary-return target separates arithmetic/value correctness from the compiler's saved-call allowance and extra-copy retention policy. |
| [argument_value_modes.rxas](argument_value_modes.rxas) | `arg_semantics_scalar`, `inline_test_byvalue_arg_reuse`, `inline_test_object_const_arg_mutation`, and ordinary/inlined typed-value call lowering | Capture each plain actual at its evaluation point. Repeated actuals remain distinct from an EXPOSE alias; later-actual mutation cannot change an earlier value. Mutation of a plain owned object, including its nested state, leaves the original isolated. The target observes `78`, `8`, `78`, `seed`. |
| [receiver_argument_modes.rxas](receiver_argument_modes.rxas) | `receiver_argument_modes` and changed local/imported receiver-binding families | METHOD and explicit EXPOSE use live selected storage. Direct and indexed replacement is immediately visible, indexed selection occurs once, and a returning handler can replace that same receiver. The initialization guard precedes an omitted default's evaluation. The real getter loop reads an array-owning receiver without copying its owner. |
| [typed_attribute_access.rxas](typed_attribute_access.rxas) | `typed_attribute_access` and positive scalar class-slot lowering | Authored integer/boolean, float and owned Unicode string fields use component GET/SET with receiver checks and real method calls. Three loop iterations sum `8+9+10=27`, preserve the receiver's array and report float `3` with string `café`. The source also keeps an ordinary procedure boundary around its inlined field loop. |
| [deferred_live_call.rxas](deferred_live_call.rxas) | `deferred_live_call` and late call-result placement | Both executing AND/OR paths make a real counted METHOD call. Its result occupies owned storage distinct from the LIVE receiver slot until that slot is unlinked; each result is `1` and the caller-owned child remains `7`. The source retains an imported ordinary predicate and is registered through the existing source-import runtime harness. |
| [array_index_live_receiver.rxas](array_index_live_receiver.rxas) | `array_index_live_receiver` scoped-argument indexed METHOD | An array-owning receiver selects its stored Frame once, calls `allow(1)` through that live element and reads back `1`; the independent selection counter is `1`. The larger source retains its earlier array-index controls and observes total selector count `11`. |

`inline_receiver_production_ladder` also passes one array element through its
EXPOSE wrapper to an already-inlined mutating method. Its selected cell must
stay live through the nested receiver alias, then release only the borrowed
pointer; the helper and readback both report `9`. The same fixture's plain
`.Box` formal is isolated: it reports `7` while its caller remains `3`.
These are the shared targets' live-binding and value-isolation duties, not a
new operand-combination panel.

The existing arithmetic, control-flow, results, errors and observation order in
each source family retain their original independent expectations. Refreshed
[`golden/noopt`](../golden/noopt/) and [`golden/opt`](../golden/opt/) assembly files
are regression artifacts; generated output never becomes the semantic oracle.
The runtime expectations and structural assertions must still be assessed
against the source contract and these shared hand targets.

The research G profile has its separate
[local-hand.rxas](../../../research/level-l/compilers/tests/inlining/local-hand.rxas)
beside `local-g.crexx`. It covers admitted scalar procedures, including two
ordinary actuals captured from the same caller value: changing the second
formal yields `78` while the caller remains `7`. It does not imply research
METHOD, object or EXPOSE syntax support.

Register numbers, frame layouts and equivalent temporary transport may differ.
Required value isolation, live bindings, checks, lifetimes and observations may
not. Retained helpers such as `buildBox` can reflect unpriced additional
whole-value transport under the bounded saved-call profitability policy. Such calls are current code
cost, not necessary language semantics; owner diagnostics distinguish that
policy decision from a failed binding or ownership rewrite.
