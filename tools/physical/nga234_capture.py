"""LLDB command for an instrumented development host's explicit capture hook.

Build the host with an extern C wexCaptureSerializedState(const void *, size_t).
Stop at its entry before executing the prologue, then run nga234-capture FILE.
The capture command only accepts the host executable's own hook on x86_64.
"""

from pathlib import Path
import shlex

import lldb

HOOK = "wexCaptureSerializedState"
STATE_SIZE = 216


def validated_frame(debugger):
    target = debugger.GetSelectedTarget()
    process = target.GetProcess()
    if not target.GetTriple().startswith("x86_64-") or process.GetState() != lldb.eStateStopped:
        raise ValueError("expected a stopped x86_64 development host")
    frame = process.GetSelectedThread().GetSelectedFrame()
    image = frame.GetModule()
    if image.GetFileSpec() != target.GetExecutable():
        raise ValueError("capture hook must be in the development host executable")
    symbol = frame.GetSymbol()
    if symbol.GetName() != HOOK or frame.GetPCAddress() != symbol.GetStartAddress():
        raise ValueError("stop at the named hook entry with prologue skipping disabled")
    return process, frame


def capture_file(debugger, command, result, _internal):
    try:
        paths = shlex.split(command)
        if len(paths) != 1:
            raise ValueError("usage: nga234-capture new-state.bin")
        process, frame = validated_frame(debugger)
        pointer = frame.FindRegister("rdi").GetValueAsUnsigned()
        size = frame.FindRegister("rsi").GetValueAsUnsigned()
        if not pointer or size != STATE_SIZE:
            raise ValueError("capture hook did not receive a non-null 216-byte state")
        region = lldb.SBMemoryRegionInfo()
        status = process.GetMemoryRegionInfo(pointer, region)
        if not status.Success() or not region.IsReadable() or pointer + size > region.GetRegionEnd():
            raise ValueError("state is outside a readable mapped region")
        error = lldb.SBError()
        state = process.ReadMemory(pointer, size, error)
        if not error.Success() or len(state) != size:
            raise ValueError("state capture was incomplete")
        with Path(paths[0]).open("xb") as stream:
            stream.write(state)
        result.PutCString(f"saved {size} bytes from {HOOK}")
    except (OSError, ValueError) as exc:
        result.SetError(str(exc))


def __lldb_init_module(debugger, _internal):
    debugger.HandleCommand("command script add -f nga234_capture.capture_file nga234-capture")
