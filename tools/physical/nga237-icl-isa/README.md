# Offline ICL to Gen12LP qualification

Use an isolated build of NootedYellow's `nyxlate` and the Intel IGA static
library. The tool extracts the raw compute programs from Xcode-generated ICL
slices, runs NootedYellow translation, and checks the resulting Gen12LP decode,
determinism and instruction-boundary relocation. It exercises the descriptors
with and without the indirect-command-buffer flag. It does not publish a
Metal archive or submit translated instructions to a GPU.

```sh
python3 tools/physical/nga236_toolchain.py /tmp/wex-icl-offline
xcrun clang++ -std=c++17 -O2 -Wall -Wextra -Werror -I"$IGA_API" \
  tools/physical/nga237-icl-isa/disassemble.cpp "$IGA_LIB" -o /tmp/wex-gen12-disassemble
python3 tools/physical/nga237-icl-isa/qualify.py /tmp/wex-icl-offline "$NYXLATE" \
  /tmp/wex-gen12-disassemble /tmp/wex-icl-translated
```
