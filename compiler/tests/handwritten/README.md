# Independent argument and receiver targets

These RXAS programs state the semantic expectations for the
[receiver/argument repair](../../../research/level-l/toolchain/PLAN.md#current-action--receiver-and-argument-semantics).
They are authored independently of compiler output and are shared witnesses for
the changed passing-mode risks, rather than register-by-register goldens for
every source fixture.

| Target | Shared source/golden families | Independent obligation |
|---|---|---|
| [argument_value_modes.rxas](argument_value_modes.rxas) | `arg_semantics_scalar`, `inline_test_byvalue_arg_reuse`, `inline_test_object_const_arg_mutation`, and ordinary/inlined typed-value call lowering | Capture each plain actual at its evaluation point. Repeated actuals remain distinct from an EXPOSE alias; later-actual mutation cannot change an earlier value. Mutation of a plain owned object, including its nested state, leaves the original isolated. The target observes `78`, `8`, `78`, `seed`. |
| [receiver_argument_modes.rxas](receiver_argument_modes.rxas) | `receiver_argument_modes` and changed local/imported receiver-binding families | METHOD and explicit EXPOSE use live selected storage. Direct and indexed replacement is immediately visible, indexed selection occurs once, and a returning handler can replace that same receiver. The initialization guard precedes an omitted default's evaluation. The real getter loop reads an array-owning receiver without copying its owner. |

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
not. Retained helpers such as `buildBox` can reflect the existing strict
multi-expansion improvement/profitability policy. Such calls are current code
cost, not necessary language semantics; owner diagnostics distinguish that
policy decision from a failed binding or ownership rewrite.
