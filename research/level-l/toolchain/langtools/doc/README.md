# Frozen Level L toolchain reference

These documents retain experimental contracts separated from production Level L.
They describe source retained under `research/level-l/toolchain/`; they do not
establish current build, installation, platform or performance qualification.
The former target-IO integration and experimental native inline commands are
unavailable in the production tools. The [research boundary](../../PLAN.md)
owns any separately selected smoke or future integration.

| Reference | Retained research details |
|---|---|
| [IR analysis](ir-design.md) | Sparse/persistent SSA, typed adapters, passive observation, generic inlining and native RXIR. |
| [RXAS services](rxas-design.md) | Typed target construction, cleanup, physical assembly, postlink consumers and proof observation. |
| [User recipes](user-guide.md) | Historical target-tool and structural-advisory interfaces. |
| [Architecture](architecture.md) | Target and assembler composition. |
| [Generation](generation-design.md) | Historical target-grammar identity, cache and worker policy. |
| [Compiler examples](compiler-guide.md) | Historical research C/G selection and prepared-inline examples. |
| [Compiler-host contract](compiler-host-contract.md) | Separately selected native callable projection. |

Use the [production Level L guides](../../../../../langtools/README.md) for
supported core IR, records, lexing, generation, graph/effect analysis, selected
RXAS records and generic execution.
