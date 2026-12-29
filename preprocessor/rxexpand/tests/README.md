# RXEXPAND test boundaries

The [installed SDK checks](../../../cmake/tests/platform-tools/CMakeLists.txt)
run `installed.rxppe` through `crexx` from a path containing spaces. The
adjacent `installed.inc` deliberately contains an unrelated RXPP `norun`
recipe. Check the nested template, script arithmetic and variadic output.
Run the matrix assertions and eREXX features through the installed `rxppe`
with CRLF input on every host. This checks that line endings neither alter
generated guards nor break quoted source maps.

The RXEXPAND checks are deliberately split by ownership. A test belongs in
the smallest graph that exercises its contract; the generic graph must not
silently become an eREXX or COMMAND regression suite.

| Scope | Source | Graph | Contract |
|---|---|---|---|
| Generic core | `../sample.rxppe` | `../rxexpand.graph.build` | Includes, macro registration and rescanning, lazy macro loading, multi-macro bundles, handler-capable `##DALIAS`, `.gen`, `.section`, `.tail`, `##DATA`, callbacks and ordinary Rexx preservation. |
| Fixed-arity macro binding | `macro_keywords.rxppe`, `macro_keywords_bad.rxppe` | `../macro_keywords.graph.build`, `../macro_keywords_bad.graph.build` | `##MACRO` defaults, reordered keywords, mixed positional/keyword binding, quoted `=`, and duplicate-argument diagnostics. |
| eREXX syntax | `../erexx_features.rxppe` | `../erexx_features.graph.build` | Enum, constants, compound assignments, f-strings, C-style `for`, labels, assertions, postfix operators and source-map provenance. |
| Matrix transformer | `../erexx_matrix_assert.rxppe` | `../erexx_matrix_assert.graph.build` | Matrix declarations, indexed access, `.matrix` forms, multiple call sites and handler-style assertions. |
| Matrix diagnostics | `erexx_matrix_*.rxppe` | `../erexx_matrix_negative.graph.build` | Wrong rank, unresolved form and conflicting forms; each must return `8`. |
| Generic block diagnostics | `bad_data.rxppe` | `../data_negative.graph.build` | Shared DATA/DALIAS collector reports a missing terminator and returns `8`. |
| Conditional directives | `conditional.rxppe`, `conditional_bad.rxppe` | `../conditional.graph.build` | Nested `##IF`/`##IFN`/`##ELSE`/`##ENDIF`, `##SET`/`##UNSET`, `=`, `==` and `!=` tests and `{NAME}` substitution; inactive source and macro definitions are skipped; missing `##ENDIF` returns `8`. |
| Optional structure probe | `command_probe.rxppe` | `../command_probe.graph.build` | COMMAND grammar and terminator validation only. It must not be treated as command runtime coverage. |

The COMMAND probe is intentionally outside the generic core acceptance path.
Adding command dispatch or XMAS runtime behaviour must not require changing
the generic sample or its graph.

Each graph builds the RXEXPAND driver and its Level-L grammar locally, so a
passing graph verifies the actual RXEXPAND entry point rather than only a
helper procedure.
