# Compiler and indirect execution on the Acer

From the full repository on the booted Mac with the Xcode Metal toolchain, use
`python3 native/Qualification/Compiler/run.py EXPECTED-WEX-UUID NEW-DIRECTORY`.
Use the candidate Mach-O UUID from dwarfdump. The runner requires one Metal device.
It invokes the physical NGA23 suite outside the CPU test runner. Keep the private
logs local. A nonzero exit includes rejected capabilities. An absent results.json
means the sweep did not finish. Inspect the per-process exits and logs.

The offline Metal 2.3 control compares GPU-generated arguments against direct
compute, color and depth twice, twelve iterations each. It verifies every argument
word and requires rejection of zero repetitions and a corrupt library. The standalone
allocation tests request one command with inherited buffers and PSO. Allocation
is insufficient to establish native execution. The independent native tests request
ICB-compatible synchronous and asynchronous pipelines before encoding. Only a
completed native comparison establishes execution. Archive creation, write, strict
read and miss control run separately. A failed write precludes a reuse claim.

Runtime probes compile the same small kernel with MSL 2.3, 3.0 and 4.0. Two
specializations of one function must return all 64 expected words each after
completion. This tests specialization and numerical output, without implying
full language or GPU family support. The experiments request MTL_DEBUG_LAYER
off and on. The logs show whether the layer actually announced activation.

The accompanying JSON records the original 0.9.0 boot. It is not an EXP1 boot.
