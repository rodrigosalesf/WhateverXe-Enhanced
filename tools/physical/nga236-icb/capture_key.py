"""Read a TGL pipeline key returned inside a debugger-launched test client.

Use a symbol breakpoint with prologue skipping disabled. Run wex-key-before,
step out of the function, then run wex-key-after with a new file path.
No system process is attached and the driver is only inspected.
"""

from pathlib import Path
import shlex

import lldb

DRIVER_UUID = "2B849E57-AC6A-3216-A67B-38E080603585"
PRODUCERS = {
    "-[MTLIGAccelDevice computeFunctionKeyWithComputePipelineDescriptor:options:keySize:]": (3, "r8"),
    "-[MTLIGAccelDevice vertexFunctionKeyWithRenderPipelineDescriptor:options:nextStageVariant:vertexKeySize:]": (0, "r9"),
    "-[MTLIGAccelDevice fragmentFunctionKeyWithRenderPipelineDescriptor:options:previousStateVariant:fragmentKeySize:]": (2, "r9"),
}
SIZE = 216
_pending = None


def stopped_frame(debugger):
    target = debugger.GetSelectedTarget()
    process = target.GetProcess()
    if (target.GetExecutable().GetFilename() not in {"wex_native_icb", "nga234-contracts"}
            or not target.GetTriple().startswith("x86_64-")
            or process.GetState() != lldb.eStateStopped):
        raise ValueError("expected a stopped x86_64 ICB contract probe")
    return process, process.GetSelectedThread().GetSelectedFrame()


def capture_before(debugger, command, result, _internal):
    global _pending
    _pending = None
    try:
        process, frame = stopped_frame(debugger)
        symbol = frame.GetSymbol()
        producer = PRODUCERS.get(symbol.GetName())
        if (command.strip() or producer is None
                or frame.GetModule().GetUUIDString() != DRIVER_UUID
                or frame.GetPCAddress() != symbol.GetStartAddress()):
            raise ValueError("expected the reviewed TGL producer at its symbol entry")
        stage, length_register = producer
        length_out = frame.FindRegister(length_register).GetValueAsUnsigned()
        caller = frame.GetThread().GetFrameAtIndex(1).GetPC()
        if not length_out or not caller or caller == lldb.LLDB_INVALID_ADDRESS:
            raise ValueError("missing length out-parameter or caller")
        _pending = (process.GetProcessID(), frame.GetThread().GetThreadID(), caller, length_out, stage)
    except (OSError, ValueError) as exc:
        result.SetError(str(exc))


def capture_after(debugger, command, result, _internal):
    global _pending
    pending, _pending = _pending, None
    try:
        paths = shlex.split(command)
        if pending is None or len(paths) != 1:
            raise ValueError("run wex-key-before, step out, then run wex-key-after new-file")
        process, frame = stopped_frame(debugger)
        pid, tid, caller, length_out, stage = pending
        if (process.GetProcessID(), frame.GetThread().GetThreadID(), frame.GetPC()) != (pid, tid, caller):
            raise ValueError("expected to stop at the saved caller's return address")
        error = lldb.SBError()
        length = process.ReadUnsignedFromMemory(length_out, 8, error)
        if not error.Success() or length != SIZE:
            raise ValueError("the producer did not return a 216-byte key")
        address = frame.FindRegister("rax").GetValueAsUnsigned()
        region = lldb.SBMemoryRegionInfo()
        if (not address or not process.GetMemoryRegionInfo(address, region).Success()
                or not region.IsReadable() or address + SIZE > region.GetRegionEnd()):
            raise ValueError("the returned key is outside readable mapped memory")
        data = process.ReadMemory(address, SIZE, error)
        if not error.Success() or len(data) != SIZE or int.from_bytes(data[:4], "little") != stage:
            raise ValueError("incomplete key or unexpected shader stage")
        with Path(paths[0]).open("xb") as stream:
            stream.write(data)
        result.PutCString(f"saved {SIZE} bytes from the pipeline key producer")
    except (OSError, ValueError) as exc:
        result.SetError(str(exc))


def __lldb_init_module(debugger, _internal):
    debugger.HandleCommand("command script add -f capture_key.capture_before wex-key-before")
    debugger.HandleCommand("command script add -f capture_key.capture_after wex-key-after")
