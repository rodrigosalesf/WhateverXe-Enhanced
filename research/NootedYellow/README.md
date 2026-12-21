# NootedYellow research — R1–R8

## Status
Retrospective summary of reported laboratory results; raw archives and scripts are not yet archived in this branch. Do not delete local copies until verified.

Target: Acer Alder Lake-P, Intel Xe-LP 8086:46A3, macOS Tahoe Intel. No installation of NootedYellow. Research only.

| Round | Reported result |
|---|---|
| R1 | Conventional compute 64/64; native ICB allocation nil; ICB PSO rejected; binary archive target unavailable. |
| R2 | Source and compiler inventory; Gen11/Gen12 translation research. |
| R3 | Independent Metal control-flow tests passed; not a qualification of upstream translator. |
| R4 | Cross-process conventional Metal tests passed; native archive reuse not proven. |
| R5 | IGA build blocked by missing generated version header. |
| R6 | Standalone IGA and translator built; synthetic offline translation passed. |
| R7 | Eight compute/render ICB allocation variants returned nil; conventional control passed. |
| R8 | Offline ICL conventional and ICB shader compilation passed; parser stopped on multiple kernel variants before translation. |

## Conclusions
Native ICB allocation and pipeline compilation are distinct blockers. Offline shader generation does not demonstrate native execution. NootedYellow's virtual-function architecture is not directly compatible with the physical-function target. Preserve the working driver and use isolated research tools.

## Next step
Archive sanitized original receipts and scripts; qualify multi-kernel offline analysis without repeating compilation. No native ICB or Binary Archive success is claimed.

Upstream: https://github.com/umeow0716/NootedYellow
