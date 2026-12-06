# Retained experimental native adapters

These sources belong to the paused Level L toolchain research. They are excluded
from normal builds, installation and automatic regression panels. Ordinary `rxas`
and `rxlink` have no `--inline-service`, `--inline-prepared` or related research
options. Native metadata codecs, exact-provider relocation and VM contracts keep
their independent owners and permanent production regressions.

The assembler service adapter, linker service adapter and compiler-prepared LP1
splicer are retained here for source review. Their former frontend integration is
preserved as `frontend-integration.patch`, a source input against the ordinary
frontend files. It is not applied by CMake and is not a supported product patch. The patches
use zero-context hunks; source-only validation uses `git apply --check
--unidiff-zero`.
The retained CLI fixtures describe the experimental contracts and are not
registered in the normal test panel. These entry points are currently unrunnable;
resuming research requires an explicit research frontend and its dependencies.

The service-only RXVML callback authority and pinned host-entry API are also
excluded from the ordinary VM. Their private header and fixtures live under
`interpreter/`; `vm-authority-integration.patch` retains the implementation at
its private context boundary. This patch is source for review and future
research integration, and is not applied by the build. Ordinary RXVML contexts
register no `_rxlinkinline` helpers. Public receiver copy/copyback, ADDRESS,
reference handling and executable inline metadata retain their product owners.
Do not apply the patch to the product frontend as a build workaround.

The standalone `llrxaspost-image` helper can be built only from the optional
research build. It describes exact linked images for shared research owners and
does not perform optimisation. The [toolchain plan](../PLAN.md) remains the scope
and acceptance owner; [CONTRACT.md](CONTRACT.md) retains adapter-specific contracts.
