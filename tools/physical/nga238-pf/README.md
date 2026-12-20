# Bare-metal ICL shader recovery

This component takes the recorded Gen12LP translation of the Ice Lake
`fillBatch` compute program and recovers its unsigned index multiplier, seed
multiplier and XOR mask. It checks the entire supported SIMD32 layout, the
two SIMD16 halves, the GPU buffer operations and thread termination. It
rejects other layouts, including the ICB-qualified variant of this shader.
The recovery supports variants with different constants within the encoded
integer ranges.

The launcher generates OpenCL C from the recovered operation. The existing
physical Xe-LP backend compiles the source and exports or reopens its
validated OpenCL executable through WEXCL. The recorded Gen12LP bytes are
only disassembled. ICB allocation and Metal Binary Archive compatibility
remain outside this component.

The comparison uses two real Xcode ICL fixture builds. The known coefficients
are used only in acceptance checks, while the launcher derives its values
from the input binary. Two seeds and sentinel padding test the physical
dispatches. An independently compiled variant must miss the original cache.

Use the existing NGA-23.7 translated output directory, NootedYellow
`nyxlate` and the IGA disassembler built by `nga237-icl-isa`.

```sh
tools/physical/nga238-pf/build.sh /tmp/wex-pf-fill
python3 tools/physical/nga238-pf/verify.py "$NYXLATE" "$IGA_DISASSEMBLER" \
  "$TRANSLATED_NGA237" /tmp/wex-pf-fill /tmp/wex-pf-evidence 0x1000005fe
```

The regular launcher accepts the disassembler, a single translated ISA file,
the compiled physical backend, the registry ID, a mode `write|read|miss`,
and the path to the WEXCL archive.
