# Typed PF pipeline and resource ABI

The source IR describes unsigned 32-bit operations, forward stencil offsets,
read/write resources and explicit stores. Validation rejects missing resources,
invalid directions, duplicate Metal slots or outputs, dead/forward SSA
references and overflowing or short resource views. Callers provide disjoint
storage for all logical resources. The Metal lowering assigns explicit buffer
indices. The OpenCL lowering binds corresponding arguments densely. Neither
API consumes a foreign executable for this path.

From the repository root:

```sh
tools/physical/nga238-pipeline/build.sh /tmp/wex-pipeline
/tmp/wex-pipeline/wex_pipeline --host
/tmp/wex-pipeline/wex_pipeline 0x1000005fe
/tmp/wex-pipeline/wex_pipeline 0x1000005fe /tmp/wex-pipeline/Pipeline.metallib
```

The test checks Metal binding name, type, access and index with reflection and
OpenCL arity through the kernel interface. Both GPU implementations are checked
against a CPU formula including all prefix and suffix guards. A second Metal
layout proves rebinding. In offline-library mode a deliberately stale layout
must also fail reflection before dispatch.
