"""Narrow launch policy for E6 qualification and host replay tests.

The checkout, OS toolchain and inherited CI environment remain trusted inputs.
This is not a sandbox against code running as the same user.
"""
from contextlib import contextmanager, nullcontext
import errno
import hashlib
import math
import os
import re
import selectors
import shutil
import signal
import stat
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SubprocessError = subprocess.SubprocessError
MAX_OUTPUT = 20 * 1024 * 1024
DONOR_LIMIT = 0x400000
DONOR_MINIMUM = 0x4f045
DONOR_HASHES = frozenset((
    'c004fc1ac9ee4157e2e12736f40fa6639bde025a279326beeb9dd48c9b445731',
    '115a4616e862228a8c82df6e52ba41ac02b9750f116352ff3575aadcc950888e'))


VIDEO_IRQ_DONOR_LIMIT = 32 * 1024 * 1024
VIDEO_IRQ_DONOR_MINIMUM = 0x4b480
VIDEO_IRQ_DONOR_HASHES = frozenset((
    'bd1a21f5e622aadabdab6441f6b5c38ed73fa3053c783fdf0fb7e4b309f273d0',
    'b4893d74f6a52ba01bcf7c18b019445c61f39b754a7cfab62d9d97ff5b5338a0'))


class OutputLimitError(SubprocessError):
    """The combined stdout/stderr budget was exceeded."""


class SurvivingProcessError(SubprocessError):
    """A successful leader left live or unverified members of its process group."""


class Cancelled(SubprocessError):
    """A cooperative termination request interrupted a qualified launch."""

    def __init__(self, signum):
        self.signum = signum
        super().__init__(f"execution cancelled by signal {signum}")


@contextmanager
def cancellation_scope():
    """Capture normal interruption in the main thread; restore handlers on exit."""
    requested = 0

    def receive(signum, _frame):
        nonlocal requested
        requested = requested or signum

    if threading.current_thread() is not threading.main_thread():
        yield lambda: 0
        return
    signals = (signal.SIGINT, signal.SIGTERM)
    previous = {sig: signal.getsignal(sig) for sig in signals}
    try:
        for sig in signals:
            signal.signal(sig, receive)
        yield lambda: requested
    finally:
        for sig, handler in previous.items():
            signal.signal(sig, handler)


PROBES = frozenset(("e6_color_profile", "e6_color_benchmark"))
# The producer publishes bounded samples on the registry root. A first
# sample per pipe anchors the existing root query, including sibling samples.
SCANOUT_ANCHORS = tuple(f"N97FBColorScanoutPipe{pipe}Sample1" for pipe in range(3))
RESOURCE_TRACE_ANCHOR = "WEXBootResourceTrace1"
IOREG_KEYS = frozenset(("TGLCSB12Live", "TGLPanelDepthLast", "TGLRetainedDepthLast",
                       "WEXE6SpatialPlan", "WEXE6Display13Observed", "WEXE6RoundingPlan",
                       "WEXE6RoundingObserved", "WEXE6ExperimentPlan", "WEXE6ExperimentObserved",
                       "IODisplayEDID", "TGLWEGPort0DDCBase", "TGLWEGPort1DDCBase")) | frozenset(
    f"N97FB{kind}Pipe{pipe}{suffix}" for pipe in range(3)
    for kind, suffix in (("PreGamma", "UploadLast"), ("GammaUpload", "DataLast"))) | frozenset((*SCANOUT_ANCHORS, RESOURCE_TRACE_ANCHOR, "WEXBootResourceRecent", "WEXScanoutZeroRecent")) | frozenset((
        "WEXBootResourceHookReady", "WEXDisplay13ShutdownReady", "WEXBootResourceDecision"))
AUDIO_CLASSES = ("AppleIntelFramebuffer", "AppleDisplay", "IODisplayConnect",
                "AppleHDAController", "IOHDACodecDevice", "AppleGFXHDA",
                "IOAudioEngine", "IOPCIDevice")
SYSTEM_COMMANDS = frozenset((('/usr/bin/kmutil', 'showloaded'),
                             ('/usr/bin/kmutil', 'showloaded', '--list-only'),
                             ('/usr/sbin/system_profiler', 'SPAudioDataType', '-json'),
                             ('/usr/sbin/sysctl', '-n', 'kern.bootargs'),
                             ('/usr/sbin/sysctl', '-n', 'kern.bootsessionuuid'),
                             ('/usr/bin/sw_vers', '-buildVersion')))


def _timeout(value):
    if (type(value) not in (int, float) or not math.isfinite(value) or
            not 0 < value <= 600):
        raise ValueError("invalid subprocess timeout")
    return value


def _process_state_for_test(pid):
    """Inspect one process without signaling an already-exited ps group."""
    if type(pid) is not int or pid <= 0:
        raise ValueError("invalid process id")
    # ps receives a fixed executable and a numeric PID. Unlike a workload,
    # this read-only test observation has no descendant to contain.
    result = subprocess.run(['/bin/ps', '-o', 'stat=', '-p', str(pid)],
                            capture_output=True, check=False, timeout=3,
                            env={"PATH": "/usr/bin:/bin:/usr/sbin:/sbin", "LC_ALL": "C"})
    state = result.stdout.strip()
    if result.returncode == 1 and not state and not result.stderr:
        return None
    if result.returncode != 0 or not state:
        raise RuntimeError("process state inspection failed")
    return state


def _darwin_group_exited(pgid):
    # Darwin can return EPERM for a group containing only unreaped zombies.
    # Inspect the complete process table rather than assuming all EPERM is benign.
    try:
        # Use the same bounded, shell-free launch policy as other diagnostics.
        # Cleanup of the inspection itself must never trigger another inspection.
        # Keep the enclosing cancellation scope active during cleanup.
        snapshot = _run(['/bin/ps', '-ax', '-o', 'pgid=', '-o', 'stat='],
                        capture_output=True, check=True, timeout=3,
                        cancel=lambda: 0, inspect_darwin=False)
        lines = snapshot.stdout.splitlines()
        if not lines:
            return False
        for line in lines:
            group, state = line.split()
            if int(group) == pgid and not state.startswith(b'Z'):
                return False
        return True
    except (OSError, SubprocessError, ValueError, RuntimeError):
        return False


def _terminate_group(proc, *, graceful=False, leader_exited=False, inspect_darwin=True):
    term_sent = False
    try:
        if graceful:
            # Give a registered Python script a bounded opportunity to unwind
            # its own qualified launch before forcibly terminating the stage.
            # Keep the leader unreaped during this grace interval.
            os.killpg(proc.pid, signal.SIGTERM)
            term_sent = True
            time.sleep(2)
        os.killpg(proc.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    except PermissionError as error:
        # Do not generalize the Darwin zombie-group behavior to live groups,
        # an initial denied signal to an unobserved leader, or a reaped leader.
        if (not inspect_darwin or sys.platform != 'darwin' or error.errno != errno.EPERM
                or not (term_sent or leader_exited)
                or proc.returncode is not None or not _darwin_group_exited(proc.pid)):
            raise


def _remaining(deadline, command, timeout, cancelled):
    signum = cancelled()
    if signum:
        raise Cancelled(signum)
    seconds = deadline - time.monotonic()
    if seconds <= 0:
        raise subprocess.TimeoutExpired(command, timeout)
    return seconds


def _forward(stream, data):
    binary = getattr(stream, 'buffer', None)
    if binary is not None:
        binary.write(data)
        binary.flush()
    else:
        stream.write(data.decode(getattr(stream, 'encoding', None) or 'utf-8', errors='replace'))
        stream.flush()


def _read_available(selector, key, buffers, remaining, log):
    try:
        data = os.read(key.fd, min(65536, remaining + 1))
    except BlockingIOError:
        return remaining
    if not data:
        selector.unregister(key.fileobj)
        return remaining
    if len(data) > remaining:
        raise OutputLimitError("combined process output exceeds budget")
    if log is not None:
        _forward(log, data)
    buffers[key.data].extend(data)
    return remaining - len(data)


def _capture_streams(proc, limit, log, remaining_time):
    buffers = [bytearray(), bytearray()]
    remaining = limit
    with selectors.DefaultSelector() as selector:
        for index, pipe in enumerate((proc.stdout, proc.stderr)):
            os.set_blocking(pipe.fileno(), False)
            selector.register(pipe, selectors.EVENT_READ, index)
        while selector.get_map():
            for key, _ in selector.select(min(remaining_time(), 0.1)):
                remaining = _read_available(selector, key, buffers, remaining, log)
    return buffers


def _wait_for_exit(proc, remaining_time):
    # Observe exit without freeing the PID that identifies our process group.
    while True:
        seconds = remaining_time()
        status = os.waitid(os.P_PID, proc.pid, os.WEXITED | os.WNOHANG | os.WNOWAIT)
        if status is not None and status.si_pid == proc.pid:
            return status.si_status if status.si_code == os.CLD_EXITED else -status.si_status
        time.sleep(min(seconds, 0.01))


def _cleanup_failed_launch(proc, graceful, primary, *, leader_exited=False, inspect_darwin=True):
    try:
        try:
            # An unexpected external reap invalidates the numeric identity.
            if isinstance(primary, ChildProcessError):
                raise RuntimeError("child ownership lost; group cleanup not verified")
            _terminate_group(proc, graceful=graceful, leader_exited=leader_exited,
                             inspect_darwin=inspect_darwin)
        finally:
            proc.wait(timeout=5)
    except (OSError, SubprocessError, RuntimeError) as cleanup:
        # Preserve the primary cancellation/timeout and expose cleanup failure.
        raise primary from cleanup


def _run(command, *, timeout, capture_output, check, limit=MAX_OUTPUT, log=None,
         cancel=None, graceful=False, inspect_darwin=True):
    """Bound output and time; independently own each qualified process group."""
    with (cancellation_scope() if cancel is None else nullcontext(cancel)) as cancelled:
        return _run_checked(command, timeout, capture_output, check, limit, log,
                            cancelled, graceful, inspect_darwin)


def _run_checked(command, timeout, capture_output, check, limit, log, cancelled, graceful,
                 inspect_darwin):
    """Internal POSIX launch primitive; callers construct qualified argv.

    Cooperative scripts can unwind one nested checked launch on termination.
    Deliberately detached or uncooperative sessions are not contained.
    """
    # Reject accidental PATH lookup and non-argv launch at the final sink.
    # This is defense in depth; the callers still own operation authorization.
    if (type(command) not in (list, tuple) or not command or
            any(type(arg) is not str or '\x00' in arg for arg in command) or
            not os.path.isabs(command[0])):
        raise ValueError("expected absolute executable and literal string argv")
    command = tuple(command)
    if not all(hasattr(os, name) for name in
               ("waitid", "P_PID", "WEXITED", "WNOHANG", "WNOWAIT", "CLD_EXITED")):
        raise RuntimeError("qualified launches require POSIX waitid/WNOWAIT (Python 3.13+ on macOS)")
    deadline = time.monotonic() + _timeout(timeout)
    if type(limit) is not int or not 0 < limit <= MAX_OUTPUT:
        raise ValueError("invalid output limit")
    def remaining_time():
        return _remaining(deadline, command, timeout, cancelled)

    # Do not inherit PATH, dynamic-loader, compiler/SDK, or Python injection variables.
    safe_env = {"PATH": "/usr/bin:/bin:/usr/sbin:/sbin", "LC_ALL": "C"}
    remaining_time()
    proc = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, env=safe_env, shell=False, start_new_session=True)
    exited = False
    try:
        buffers = _capture_streams(proc, limit, log, remaining_time)
        observed = _wait_for_exit(proc, remaining_time)
        exited = True
        signum = cancelled()
        if signum:
            raise Cancelled(signum)
    except BaseException as primary:
        _cleanup_failed_launch(proc, graceful, primary, leader_exited=exited,
                               inspect_darwin=inspect_darwin)
        raise
    else:
        survivors = False
        try:
            if observed:
                # A failed parent may have closed its pipes. Clean the group
                # while the unreaped leader still pins the numeric identity.
                _terminate_group(proc, leader_exited=True, inspect_darwin=inspect_darwin)
            elif inspect_darwin and not _darwin_group_exited(proc.pid):
                # The unreaped leader still pins the group identity. A zero
                # exit and closed pipes do not prove the group has stopped.
                survivors = True
                _terminate_group(proc, leader_exited=True, inspect_darwin=inspect_darwin)
        finally:
            code = proc.wait(timeout=5)
        # Cancellation can also arrive during the final reap. Never signal
        # the numeric group after the leader has been reaped.
        signum = cancelled()
        if signum:
            raise Cancelled(signum)
        if survivors:
            raise SurvivingProcessError("process group was not verified empty after successful exit; cleanup requested")
    finally:
        proc.stdout.close()
        proc.stderr.close()
    stdout, stderr = map(bytes, buffers)
    if not capture_output:
        _forward(sys.stdout, stdout)
        _forward(sys.stderr, stderr)
        stdout = stderr = None
    result = subprocess.CompletedProcess(command, code, stdout, stderr)
    if check:
        result.check_returncode()
    return result


def system(args, timeout=30):
    if not isinstance(args, (list, tuple)) or not args or not all(isinstance(a, str) for a in args):
        raise ValueError("expected command argument list")
    cmd = tuple(args)
    if cmd not in SYSTEM_COMMANDS and not (
            len(cmd) == 7 and cmd[:-1] == ('/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-k')
            and cmd[-1] in IOREG_KEYS) and not (
            len(cmd) == 7 and cmd[:-1] == ('/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-c')
            and cmd[-1] in AUDIO_CLASSES):
        raise ValueError("unqualified system operation")
    return _run(list(cmd), capture_output=True, timeout=_timeout(timeout), check=False)


def accelerator_snapshot(*, xml, timeout=15):
    """Fixed read-only IOAccelerator query with a combined stream budget."""
    if type(xml) is not bool:
        raise ValueError("expected explicit snapshot format")
    if xml:
        command = ["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-c", "IOAccelerator"]
        limit = 16 * 1024 * 1024
    else:
        command = ["/usr/sbin/ioreg", "-r", "-c", "IOAccelerator", "-d", "1", "-l", "-w0"]
        limit = 4 * 1024 * 1024
    return _run(command, timeout=_timeout(timeout), capture_output=True, check=True, limit=limit)


def _private(directory):
    path = Path(directory)
    if path.is_symlink() or not path.is_absolute():
        raise ValueError("expected private absolute directory")
    path = path.resolve(strict=True)
    info = path.stat()
    if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise ValueError("directory must be owned by caller and private")
    return path


def _regular(path, *, executable=False):
    info = path.lstat()
    if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
            info.st_nlink != 1 or info.st_mode & 0o022 or
            (executable and not info.st_mode & stat.S_IXUSR)):
        raise ValueError("unexpected private file type, ownership or mode")
    return path


def find_compiler():
    # Do not use arbitrary PATH entries. Keep argv[0] clang++ even when the
    # qualified installation is a symlink to the versioned clang driver.
    dirs = ('/usr/bin',) if sys.platform == 'darwin' else (
        '/usr/bin', '/usr/local/bin', '/usr/local/swift/usr/bin')
    found = shutil.which('clang++', path=os.pathsep.join(dirs))
    if found is None:
        raise RuntimeError("clang++ unavailable in qualified directories")
    path = Path(found)
    if path.parent not in tuple(map(Path, dirs)) or path.name != 'clang++':
        raise ValueError("unqualified compiler path")
    target = path.resolve(strict=True)
    for item in (path.parent, target, *target.parents):
        info = item.stat()
        if info.st_uid not in (0, os.getuid()) or info.st_mode & 0o022:
            raise ValueError("compiler installation is writable by another principal")
    if not target.is_file() or not os.access(path, os.X_OK):
        raise ValueError("compiler not executable")
    return str(path)


def compile_host_fixture(directory, arguments, *, object_only=False):
    """Compile trusted repository fixture arguments into a private output."""
    path = _private(directory)
    output = path / ('test.o' if object_only else 'test')
    # Modes and semantic mutants rebuild in the same private directory.
    output.unlink(missing_ok=True)
    command = [find_compiler(), *arguments, '-o', str(output)]
    _run(command, timeout=60, capture_output=False, check=True)
    return _regular(output, executable=not object_only)


def run_host_fixture(directory, *, capture=False, case=None):
    # Shutdown adapter requires an isolated process for each one-shot case.
    if case is not None and (type(case) is not int or not 0 <= case <= 8):
        raise ValueError("invalid isolated fixture case")
    binary = _regular(_private(directory) / 'test', executable=True)
    args = [str(binary)] if case is None else [str(binary), str(case)]
    return _run(args, timeout=15, capture_output=capture, check=not capture)


def stage_video_irq_donor(directory, donor):
    """Authenticate the exact accelerator bytes used by the IRQ replay."""
    path = _private(directory)
    fd = os.open(donor, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, 'rb') as stream:
        info = os.fstat(stream.fileno())
        if not stat.S_ISREG(info.st_mode) or not VIDEO_IRQ_DONOR_MINIMUM <= info.st_size <= VIDEO_IRQ_DONOR_LIMIT:
            raise ValueError("invalid accelerator donor extent")
        payload = stream.read(VIDEO_IRQ_DONOR_LIMIT + 1)
    if len(payload) != info.st_size or hashlib.sha256(payload).hexdigest() not in VIDEO_IRQ_DONOR_HASHES:
        raise ValueError("unqualified accelerator donor")
    verified = path / 'verified-video-irq-donor'
    with verified.open('xb') as stream:
        stream.write(payload)
        os.fchmod(stream.fileno(), 0o400)
    return verified


def run_video_irq_fixture(directory, *, fail_attachment=False, capture=False):
    """Replay only the authenticated staged donor with a fixed optional case."""
    if type(fail_attachment) is not bool or type(capture) is not bool:
        raise ValueError("invalid video IRQ fixture mode")
    path = _private(directory)
    binary = _regular(path / 'test', executable=True)
    donor = _regular(path / 'verified-video-irq-donor')
    if donor.stat().st_mode & 0o222:
        raise ValueError("accelerator snapshot must be read-only")
    # The private workspace and its owner are trusted, but reject an
    # accidentally substituted snapshot before any executable donor replay.
    with donor.open('rb') as stream:
        payload = stream.read(VIDEO_IRQ_DONOR_LIMIT + 1)
    if (not VIDEO_IRQ_DONOR_MINIMUM <= len(payload) <= VIDEO_IRQ_DONOR_LIMIT or
            hashlib.sha256(payload).hexdigest() not in VIDEO_IRQ_DONOR_HASHES):
        raise ValueError("unqualified staged accelerator donor")
    args = [str(binary), str(donor)]
    if fail_attachment:
        args.append('fail-attachment')
    return _run(args, timeout=30, capture_output=capture, check=not capture)


def _offline_fixture(value):
    path = Path(value)
    return str(_regular(_private(path.parent) / path.name))


def offline_probe(name, fixture, *, reference=None, registry_text=False):
    """Run a fixed offline CLI against private test data; no arbitrary argv."""
    if name not in ("display_power_probe", "frame_pacing_probe",
                    "gpu_frequency_probe", "gpu_rc6_probe", "gpu_telemetry_probe",
                    "gpu_memory_probe", "hdmi_hotplug_replay"):
        raise ValueError("unknown offline probe")
    if reference is not None and name != "frame_pacing_probe":
        raise ValueError("unexpected reference fixture")
    if type(registry_text) is not bool or (registry_text and name != "gpu_memory_probe"):
        raise ValueError("unexpected registry text mode")
    args = [sys.executable, str(ROOT / "tools" / (name + ".py"))]
    if name == "gpu_telemetry_probe":
        args.append("--snapshot")
    if registry_text:
        args.append("--registry-text")
    args.append(_offline_fixture(fixture))
    if reference is not None:
        args.extend(("--reference", _offline_fixture(reference)))
    return _run(args, timeout=30, capture_output=True, check=False)


def offline_install_preflight(config, *, darwin, backup=None):
    """Exercise only the read-only install preflight with private fixtures."""
    if type(darwin) is not str or re.fullmatch(r"[0-9]{1,2}\.[0-9]{1,2}\.[0-9]{1,2}", darwin) is None:
        raise ValueError("invalid Darwin version argument")
    args = [sys.executable, str(ROOT / "tools" / "install_preflight.py"),
            _offline_fixture(config), "--darwin", darwin]
    if backup is not None:
        args.extend(("--backup-config", _offline_fixture(backup)))
    return _run(args, timeout=30, capture_output=True, check=False)


def offline_hdmi_audio(eld, edid):
    """Exercise the fixed file-only HDMI audio CLI; no live device commands."""
    args = [sys.executable, str(ROOT / "tools" / "hdmi_audio_probe.py"),
            "--eld-file", _offline_fixture(eld), "--edid-file", _offline_fixture(edid)]
    return _run(args, timeout=30, capture_output=True, check=False)


def git_preview(operation, *revisions):
    """Only the trusted checkout's fixed, bounded merge-preview operations."""
    widths = {'commit': 1, 'tree': 1, 'ancestor': 2, 'merge': 2, 'diff': 2, 'preview-commit': 3}
    if (operation not in widths or len(revisions) != widths[operation] or
            any(type(rev) is not str or not re.fullmatch(r'[0-9a-f]{40}', rev)
                for rev in revisions)):
        raise ValueError("unqualified merge-preview operation")
    if operation == 'commit':
        args = ['rev-parse', '--verify', revisions[0] + '^{commit}']
    elif operation == 'tree':
        args = ['rev-parse', '--verify', revisions[0] + '^{tree}']
    elif operation == 'ancestor':
        args = ['merge-base', '--is-ancestor', *revisions]
    elif operation == 'merge':
        args = ['merge-tree', '--write-tree', *revisions]
    elif operation == 'diff':
        args = ['diff', '--no-ext-diff', '--no-textconv', '--check', *revisions]
    else:
        tree, left, right = revisions
        args = ['commit-tree', tree, '-p', left, '-p', right, '-m', 'E6 preview only']
    command = ['/usr/bin/git', '-c', 'core.hooksPath=/dev/null',
               '-c', 'core.fsmonitor=false', '-c', 'commit.gpgSign=false',
               '-c', 'user.name=E6 merge preview', '-c', 'user.email=preview@example.invalid', *args]
    return _run(command, timeout=60, capture_output=True, check=operation != 'merge')



def _stage_donor(path, donor):
    # Open once, without following final symlinks or blocking on a FIFO.
    # Authenticate exactly the bytes that will be replayed, not a pathname.
    fd = os.open(donor, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, 'rb') as stream:
        info = os.fstat(stream.fileno())
        if not stat.S_ISREG(info.st_mode) or not DONOR_MINIMUM <= info.st_size < DONOR_LIMIT:
            raise ValueError("donor must be a regular file within replay bounds")
        payload = stream.read(DONOR_LIMIT)
    if len(payload) != info.st_size or hashlib.sha256(payload).hexdigest() not in DONOR_HASHES:
        raise ValueError("unqualified framebuffer donor")
    verified = path/'verified-donor'
    with verified.open('xb') as stream:
        stream.write(payload)
        os.fchmod(stream.fileno(), 0o400)
    return verified


def _build_and_run(kind, directory, donor=None):
    # Construct all compiler and execution arguments here. No generic argv
    # passthrough, even for the internal build helper.
    if kind not in PROBES | {'urb-gt1', 'urb-gt2', 'boot-depth'}:
        raise ValueError("unknown build operation")
    if donor is not None and kind != 'boot-depth':
        raise ValueError("unexpected replay donor")
    path = _private(directory)
    run_args = []
    capture_output = kind in PROBES
    if capture_output:
        output = path/kind
        command = ['/usr/bin/xcrun', 'swiftc', '-swift-version', '5',
                   str(ROOT/'tools'/(kind+'.swift')), '-o', str(output)]
        timeout = 90
    else:
        boot = kind == 'boot-depth'
        source = _regular(path/('fixture.cpp' if boot else 'test.cpp'))
        output = path/('fixture' if boot else 'test')
        if donor is not None:
            run_args.append(str(_stage_donor(path, donor)))
        includes = [ROOT/'WhateverXe'] + ([ROOT/'tests'] if kind != 'urb-gt1' else [])
        flags = [] if boot else ['-O1', '-fsanitize=address,undefined']
        command = [find_compiler(), *(['-arch', 'x86_64'] if sys.platform == 'darwin' else ['-m64']),
                   '-std=c++17', *flags, *[f'-I{item}' for item in includes],
                   str(source), '-o', str(output)]
        timeout = 120
    if output.exists() or output.is_symlink():
        raise ValueError("build output already exists")
    try:
        _run(command, check=True, timeout=120, capture_output=capture_output)
        _regular(output, executable=True)
    except BaseException:
        output.unlink(missing_ok=True)
        raise
    return _run([str(output), *run_args], check=not capture_output, timeout=timeout,
                capture_output=capture_output)


def urb_replay(directory, *, gt2=False):
    return _build_and_run('urb-gt2' if gt2 else 'urb-gt1', directory)


def boot_depth_replay(directory, donor=None):
    return _build_and_run('boot-depth', directory, donor)


def swift_probe(name, directory):
    if name not in PROBES:
        raise ValueError("unknown Swift probe")
    return _build_and_run(name, directory)
