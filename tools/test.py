#!/usr/bin/env python3
"""Run CPU tests and enumerate optional binary replays without hiding omissions."""
import argparse
import concurrent.futures
from dataclasses import dataclass
import fnmatch
import json
import platform
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import time

import checked_exec

ROOT = Path(__file__).resolve().parents[1]
STAGE_TIMEOUT_SECONDS = 300
COMPILE_FLAGS = ('-std=c++17', '-O1', '-g')
SANITIZER_FLAGS = ('-fsanitize=address,undefined', '-fno-omit-frame-pointer')
REPLAY_FLAGS = frozenset(('--linux-tables', '--audit-copy', '--donor', '--kernel', '--hde-source', '--host'))
REPLAY_FILES = ('donor', 'accelerator', 'h264_va', 'ioaccel', 'hde_source', 'ccs_records',
                'outer_source', 'linux_tables', 'pcode_donor', 'wex_release')
PYTHON_TESTS = """
nga231_translator nga232_airp nga233_patchtokens nga233_guard nga234_state nga236_toolchain
nga24_render_objects nga24_tgl_slot_layout
kc_fileset
tgl_aux_observer tgl_heap_depth tgl_no_edp tgl_blit_copy tgl_push_wait tgl_vdenc tgl_aux_parent tgl_ccs
tgl_gt2_urb framebuffer_training_registration framebuffer_common display13_shared_registration
profile_admission firmware_readout display13_offline adlp_fb_candidate display13_tc_native
display13_ddc adlp_load_only small_gt_urb display_backend_dispatch tgl_agdc_port_status
display_contract_adapter tgl_agdc_aux_observer xe_data_access adls_aux_parent adls_lane_power
adls_clock_guard adls_clock_runtime adls_boot_runtime xelp_mmio_bar bigsur_pmap tahoe_iosurface
tahoe_pmap sequoia_pmap sonoma_iosurface sonoma_pmap ventura_pmap monterey_pmap xelp_forcewake_irq
boot_arguments tgl_display_observers tgl_stream_ack tgl_transmitter_observer tgl_transition_live
tgl_aux_live tgl_bootstrap_host tgl_clock_order provider_binding tgl_start_order tgl_hdmi_wiring
tgl_bootstrap_aux tgl_copy_routing tgl_training_leases tgl_wiring tgl_boot_readout tgl_pcode_gate
tgl_port_use tgl_tc_cold tgl_fia tgl_port_map tgl_dp_alt_fia tgl_dp_mode_replace
tgl_phy_clock_gating tgl_probe dvmt compat_exports compat_producer host_publication tgl_power_fuses host_console_framebuffer display13_boot_aux
display13_aux display13_sst display13_combo_clock adls_panel_pwm display13_panel_runtime display13_irq_rearm display13_shared_restore
tgl_panel_timing backlight_adapter tgl_panel_power tgl_edp_transcoder tgl_training_pattern
tgl_combo_pll_write tgl_sink_framing tgl_combo_aux_gate tgl_combo_signal_guard
tgl_combo_aux_lifetime tgl_iosurface_compression tgl_panel_depth_route tgl_retained_depth tgl_boot_depth display13_tiling
display13_cursor_resize dsi_presentation dsi_native_mode dsi_backing_adapter dsi_update_dispatch
dsi_path_disposal dsi_clock dsi_quiesce_adapter dsi_quiesce dsi_surface dsi_ggtt
dsi_lifecycle_dispatch dsi_boot_adoption dsi_native_cache dsi_boot_probe dsi_resources
dsi_boot_adapter dsi_port_adapter dsi_apple_adapter fatal_log_storage boot_stack_limits
xelp_combo_clock_guard display13_tc_preparation display13_alt_boot display13_tc_disconnect display13_dbuf_setup
display13_retirement display13_trial_retirement display13_port_wait display13_agdc
display13_boot_handoff display13_clock_runtime display13_training_frontend framebuffer_donor_runtime compat_bundle_version dsi_backlight_adapter
dsi_restart dsi_panel dsi_command_adapter dsi_irq_live dsi_surface_adapter dsi_aperture_adapter
display13_shutdown display13_wake_notifications display13_scanout_observer display13_patch_contract display13_wm_arm released_physical_admission released_topology
accelerator_resources display13_power_dispatch tgl_recovery test_runner_contract kext_build_symbols kext_package sleepable_delay
tgl_iosurface_install tgl_iosurface_abi_install adlp_video_route_install display13_power_release display13_surface_owner tgl_h264_pitch_install
hdmi_audio_probe hdmi_audio_abi hdmi_hotplug_replay gpu_telemetry_probe gpu_frequency_probe gpu_rc6_probe display_power_probe frame_pacing_probe gpu_memory_probe xelp_flight_recorder_mutants install_preflight tgl_csb_integration tgl_csb_guard_mutants tgl_rps_notify e51_qualification e6_display_probe e6_qualification e6_ui_probe e6_visual_model e6_color_pipeline e6_gamma_pipeline plist_safe checked_exec pvs_gate_test
""".split()
MACOS_HOST_TESTS = set('tgl_ccs bigsur_pmap monterey_pmap ventura_pmap sonoma_pmap sequoia_pmap tahoe_pmap sonoma_iosurface tahoe_iosurface tgl_boot_depth dsi_boot_adapter'.split())
FAMILIES = {'BigSur':'bigsur', 'Monterey':'monterey', 'Ventura':'ventura',
            'Sonoma':'sonoma', 'Sequoia':'sequoia', 'Tahoe':'tahoe'}
DONOR_TESTS = """tgl_edp_training_rate dsi_aperture_adapter display13_boot_handoff tgl_aux_native tgl_boot_power tgl_disable_native display13_agdc display13_shutdown dsi_update_dispatch dsi_path_disposal
dsi_surface dsi_native_cache dsi_native_mode dsi_boot_probe dsi_port_adapter
dsi_apple_adapter dsi_apple_timing_native adls_ddi_power_native display13_tc_preparation display13_alt_boot
display13_retirement display13_port_wait framebuffer_training_registration
framebuffer_common tgl_hdmi_wiring framebuffer_donor_runtime display13_training_lease
display13_tc_native display13_ddc tgl_power_fuses display13_aux display13_sst
display13_combo_clock adls_panel_pwm display13_panel_runtime tgl_panel_timing
tgl_agdc_port_status tgl_tc_native tgl_tc_mode tgl_mode_native tgl_panel_depth_route tgl_retained_depth tgl_boot_depth
adls_donor adls_clock_native dp_training_interval tgl_display_retention""".split()
ACCELERATOR_TESTS = """xelp_video_irq adlp_video_route tgl_ccs tgl_completion_cache tgl_cps_color_pipe tgl_ff_dop
tgl_ff_mode tgl_object_preemption tgl_object_selector tgl_render_flush
dsi_backing_adapter dsi_backing_native tgl_rpcs_native small_gt_urb
tgl_tlb_preparser tgl_semaphore_tlb tgl_iosurface_compression tgl_gt2_urb tgl_heap_depth tgl_blit_copy tgl_push_wait tgl_vdenc""".split()

@dataclass
class Job:
    name: str
    kind: str
    steps: list
    requires: tuple = ()
    x86_replay_after_audit: bool = False


def host_jobs(root, output):
    jobs = []
    for source in sorted((root/'tests').glob('*.cpp')):
        if source.stem.endswith('_fixture'):
            continue
        # Core C++ and adapter Python tests can share a stem. They are
        # different jobs: never overwrite either result or their logs.
        name = source.stem+'_cpp' if source.stem in PYTHON_TESTS else source.stem
        exe = output/name/'test'
        jobs.append(Job(name, 'cpu', [
            ('compile', ['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined',
                         '-fno-omit-frame-pointer','-I'+str(root/'WhateverXe'),str(source),'-o',str(exe)]),
            ('execute', [str(exe)])]))
        if source.stem in {"tgl_csb", "tgl_host_map_overlap", "xelp_queue_memory", "xelp_queue_trace", "xelp_video_irq_host", "e6_display_quality", "xelp_flight_recorder", "display13_fb_surface", "display13_power_efficiency", "display13_dbuf_efficiency", "display13_panel_paths", "display13_panel_transaction"}:
            release_exe = output/(name+"_ndebug")/"test"
            jobs.append(Job(name+"_ndebug", 'cpu', [
                ('compile', ['clang++','-std=c++17','-O1','-g','-DNDEBUG',
                             '-fsanitize=address,undefined','-fno-omit-frame-pointer',
                             '-I'+str(root/'WhateverXe'),str(source),'-o',str(release_exe)]),
                ('execute', [str(release_exe)])]))
    for name in PYTHON_TESTS:
        kind = 'source-lint' if name == 'xelp_forcewake_irq' else 'cpu'
        requirements = ('macos',) if name in MACOS_HOST_TESTS else ()
        if name == 'tgl_vdenc':
            requirements = ('macos', 'x86_64_process')
        jobs.append(Job(name, kind, [('script', [sys.executable,str(root/'tests'/(name+'.py'))])],
                        requirements))
    jobs.append(Job('display13_surface_owner_tsan', 'cpu', [
        ('script', [sys.executable,str(root/'tests/display13_surface_owner.py'),
                    '--compiler','g++','--sanitizer','thread'])], ('linux','thread_sanitizer')))
    return jobs


def driver_jobs(args, root):
    jobs = []
    for name in DONOR_TESTS:
        command = [sys.executable,str(root/'tests'/(name+'.py'))]
        if args.donor:
            command.append(str(args.donor))
        label = name if name in {'dsi_apple_timing_native','adls_ddi_power_native'} else name+'_native'
        requirements = ('donor',)
        if name in {'tgl_edp_training_rate', 'display13_tc_preparation'}:
            requirements += ('macos', 'x86_64_process')
        jobs.append(Job(label, 'binary-check', [('script', command)], requirements))
    for name in ACCELERATOR_TESTS:
        command = [sys.executable,str(root/'tests'/(name+'.py'))]
        if args.accelerator:
            command.append(str(args.accelerator))
        label = name if name in {'dsi_backing_native','tgl_rpcs_native'} else name+'_native'
        requirements = ('accelerator','macos') if name in {'tgl_heap_depth','tgl_blit_copy','tgl_push_wait','tgl_vdenc'} else ('accelerator',)
        if name in {'tgl_heap_depth', 'tgl_vdenc'}:
            requirements += ('x86_64_process',)
        jobs.append(Job(label, 'binary-check', [('script', command)], requirements,
                        x86_replay_after_audit=name in {'tgl_blit_copy', 'tgl_push_wait'}))
    return jobs


def replay_jobs(args, root, output):
    jobs = []
    # Replays with additional evidence or a distinct original input. Their
    # dependencies are visible even when these modes cannot be selected yet.
    for name, requirements, values in [
        ('tgl_combo_aux_firmware',('donor','wex_release','macos','x86_64_process'),[args.donor,'--product',args.wex_release]),
        ('dp_channel_equalization',('donor','wex_release','macos','x86_64_process'),[args.donor,'--product',args.wex_release]),
        ('tgl_ccs_alignment',('accelerator','ccs_records'),[args.accelerator,args.ccs_records]),
        ('tgl_outer_flush',('accelerator',),[args.accelerator,args.outer_source or root/'WhateverXe/kern_xe.cpp']),
        ('tgl_dkl_signal',('donor','linux_tables'),[args.donor,'--linux-tables',args.linux_tables]),
        ('display13_scanout',('donor','accelerator','wex_release','macos','x86_64_process'),[args.donor,args.accelerator,'--product',args.wex_release]),
        ('display13_boot_resource',('donor','accelerator'),[args.donor,args.accelerator]),
        ('tgl_pcode_edram',('pcode_donor',),[args.pcode_donor,'--audit-copy',output/'tgl_pcode_edram_native/audit-copy'])]:
        command = [sys.executable,str(root/'tests'/(('display13_boot_handoff' if name=='display13_boot_resource' else name)+'.py'))]+[str(v) for v in values if v is not None]
        jobs.append(Job(name+'_native','binary-check',[('script',command)],requirements))
    command = [sys.executable,str(root/'tests/xelp_forcewake_irq.py')]
    if args.accelerator:
        command += ['--donor',str(args.accelerator)]
    jobs.append(Job('xelp_forcewake_irq_native','binary-check',[('script',command)],('accelerator',)))
    for name,requirements,values in [
        ('tgl_reset_poll_native',('accelerator',),[args.accelerator]),
        ('tgl_ccs0_forcewake_native',('accelerator','x86_64_process'),[args.accelerator]),
        ('tgl_h264_surface_pitch',('accelerator','h264_va','x86_64_process'),[args.accelerator,args.h264_va]),
        ('tgl_priority_binding_native',('accelerator','ioaccel','x86_64_process'),[args.accelerator,args.ioaccel]),
        ('tgl_recovery_native',('accelerator','ioaccel'),[args.accelerator,args.ioaccel])]:
        command=[sys.executable,str(root/'tests'/(name+'.py'))]+[str(v) for v in values if v is not None]
        jobs.append(Job(name,'binary-check',[('script',command)],requirements))
    return jobs


def kernel_jobs(args, root):
    jobs = []
    for family, prefix in FAMILIES.items():
        command = [sys.executable,str(root/'tests'/(prefix+'_pmap.py'))]
        if family in args.kernels:
            command += ['--kernel',str(args.kernels[family])]
        if args.hde_source:
            command += ['--hde-source',str(args.hde_source)]
        jobs.append(Job(prefix+'_pmap_native','binary-check',[('script',command)],(family,'hde_source')))
    command = [sys.executable,str(root/'tests/host_power_contract.py')]
    if args.hde_source:
        command += ['--hde-source',str(args.hde_source)]
    for host in args.host:
        command += ['--host',str(host)]
    jobs.append(Job('host_power_native','binary-check',[('script',command)],('host','hde_source')))
    return jobs


def make_jobs(args, root, output):
    jobs = host_jobs(root, output) + driver_jobs(args, root) + replay_jobs(args, root, output) + kernel_jobs(args, root)
    names = [job.name for job in jobs]
    if len(set(names)) != len(names):
        raise ValueError('duplicate test job names')
    return jobs


def missing_inputs(job, args):
    return [key for key in job.requires if not (sys.platform == 'darwin' if key == 'macos' else
            sys.platform == 'linux' if key == 'linux' else
            platform.machine() == 'x86_64' if key == 'x86_64_process' else
            args.kernels.get(key) if key in FAMILIES else getattr(args,key))]


def missing_replay_inputs(job):
    if job.x86_replay_after_audit and platform.machine() != 'x86_64':
        return ['x86_64_process']
    return []


def _compile_stage_argv(command, target):
    source = Path(command[-3]) if len(command) >= 4 else Path()
    prefix = ['clang++', *COMPILE_FLAGS]
    suffix = [*SANITIZER_FLAGS, '-I'+str(ROOT/'WhateverXe'), str(source), '-o', str(target)]
    if (command not in (prefix+suffix, prefix+['-DNDEBUG']+suffix) or
            source.parent != ROOT/'tests' or source.suffix != '.cpp' or
            source.is_symlink() or not source.is_file() or target.exists() or target.is_symlink()):
        raise ValueError("unqualified test compilation")
    return [checked_exec.find_compiler(), *command[1:]]


def _script_stage_allowed(command, directory, allowed_inputs):
    if len(command) < 2 or command[0] != sys.executable:
        return False
    script = Path(command[1])
    return (script.parent == ROOT/'tests' and script.suffix == '.py' and
            not script.is_symlink() and script.is_file() and
            _replay_arguments_allowed(script, command[2:], directory, allowed_inputs))


def _stage_argv(stage, command, directory, compiled, allowed_inputs):
    """Admit only checkout fixtures, the qualified compiler, and this job's build."""
    if (type(command) is not list or not command or
            any(type(arg) is not str or '\x00' in arg for arg in command)):
        raise ValueError("invalid test argument vector")
    target = directory/'test'
    if stage == 'compile':
        return _compile_stage_argv(command, target)
    if stage == 'execute':
        if not compiled or command != [str(target)]:
            raise ValueError("execution requires this job's successful compilation")
        checked_exec.validate_test_executable(directory)
        return command
    if stage == 'script' and _script_stage_allowed(command, directory, allowed_inputs):
        return command
    raise ValueError("unqualified test stage")


def _replay_arguments_allowed(script, arguments, directory, allowed_inputs):
    # One registered Linux mode, not a general compiler/sanitizer flag allowance.
    if directory.name == 'display13_surface_owner_tsan' or (script.name == 'display13_surface_owner.py' and arguments):
        return (directory.name == 'display13_surface_owner_tsan' and
                script.name == 'display13_surface_owner.py' and
                arguments == ['--compiler','g++','--sanitizer','thread'])
    # Explicitly supplied, validated input paths only. Two fixed replay paths
    # are generated by make_jobs rather than supplied by the caller.
    permitted = set(allowed_inputs)
    if script.name == 'tgl_outer_flush.py':
        permitted.add(str(ROOT/'WhateverXe/kern_xe.cpp'))
    if script.name == 'tgl_pcode_edram.py' and directory.name == 'tgl_pcode_edram_native':
        permitted.add(str(directory/'audit-copy'))
    flags = REPLAY_FLAGS
    if script.name in {'tgl_combo_aux_firmware.py', 'dp_channel_equalization.py', 'display13_scanout.py'}:
        flags = flags | {'--product'}
    return all(arg in flags or arg in permitted for arg in arguments)


def _production_stage_argv(stage, command, directory, production):
    """Observe an already admitted stage without expanding fixture admission."""
    unit, source, functions = production
    helper = ROOT/'tools/production_selection.py'
    if (stage not in {'compile', 'script'} or not helper.is_file() or helper.is_symlink()
            or not unit.is_relative_to(ROOT) or not unit.is_file() or unit.is_symlink()
            or not source.is_file() or not functions
            or any(type(function) is not str or not function or '\x00' in function
                   for function in functions)):
        raise ValueError('unqualified production comparison')
    options = ['--function='+function for function in functions]
    return [sys.executable, str(helper), *options, str(directory), str(unit), str(source),
            stage, '--', *command]


def run_job(job, output, allowed_inputs=(), *, cancel=None, production=None):
    if not re.fullmatch(r'[A-Za-z0-9_-]+', job.name):
        raise ValueError("invalid test job name")
    directory = output.resolve()/job.name
    directory.mkdir(mode=0o700)
    compiled = False
    result = {'kind':job.kind,'requires':list(job.requires),'status':'passed','stages':[]}
    start = time.monotonic()
    with (directory/'test.log').open('w') as log:
        for stage, command in job.steps:
            log.write('STAGE '+stage+'\n');log.flush()
            verify = production and stage in {'compile', 'script'}
            try:
                argv = _stage_argv(stage, command, directory, compiled, allowed_inputs)
                if verify:
                    argv = _production_stage_argv(stage, argv, directory, production)
                rc = checked_exec.run_test_stage(argv, timeout=STAGE_TIMEOUT_SECONDS,
                                                 log=log, cancel=cancel,
                                                 script=(stage == 'script' or bool(verify)))
                if stage == 'compile':
                    compiled = rc == 0
            except checked_exec.Cancelled as error:
                log.write(str(error)+'\n')
                if error.__cause__ is not None:
                    log.write(f"cleanup not verified: {error.__cause__}\n")
                rc = 128 + error.signum
            except subprocess.TimeoutExpired as error:
                log.write(f"stage timed out after {STAGE_TIMEOUT_SECONDS} seconds\n")
                if error.__cause__ is not None:
                    log.write(f"cleanup not verified: {error.__cause__}\n")
                rc = 124
            except (ValueError, RuntimeError, checked_exec.OutputLimitError) as error:
                log.write(str(error)+'\n');rc = 125
            except OSError as error:
                log.write(str(error)+'\n');rc = 127
            if verify:
                report = directory/'production-selection.json'
                try:
                    evidence = json.loads(report.read_text())
                    if not isinstance(evidence, dict):
                        raise ValueError('invalid compiler comparison report')
                    result['production_selection'] = evidence
                    if evidence.get('status') != 'matched':
                        rc = rc or 1
                except (OSError, ValueError) as error:
                    result['production_selection'] = {'status':'insufficient','detail':str(error)}
                    rc = rc or 1
            result['stages'].append({'stage':stage,'returncode':rc})
            if rc:
                result.update(status='failed',failed_stage=stage)
                break
    result['seconds'] = round(time.monotonic()-start,3)
    if result['status'] == 'passed' and (missing := missing_replay_inputs(job)):
        result.update(status='skipped', missing=missing)
    return job.name, result


def test_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--donor',type=Path)
    parser.add_argument('--accelerator',type=Path)
    parser.add_argument('--h264-va',type=Path,help='exact Tahoe VA driver for SurfacePitch replay')
    parser.add_argument('--ioaccel',type=Path,help='exact native IOAcceleratorFamily2 for recovery callback replay')
    parser.add_argument('--kernel',action='append',default=[],metavar='FAMILY=PATH')
    parser.add_argument('--host',action='append',type=Path,default=[])
    parser.add_argument('--hde-source',type=Path)
    for option in ['ccs-records','outer-source','linux-tables','pcode-donor','wex-release']:
        parser.add_argument('--'+option,type=Path)
    parser.add_argument('--thread-sanitizer',action='store_true',help='opt in to the registered Linux GCC ThreadSanitizer mode')
    parser.add_argument('--list',action='store_true',help='list every job and missing input, without running')
    parser.add_argument('--only',action='append',default=[],metavar='GLOB',help='select jobs; repeatable')
    parser.add_argument('--require',action='append',default=[],metavar='GLOB',help='also select these jobs and fail if inputs are absent')
    parser.add_argument('--verify-production',type=Path,metavar='TU',help='compare the selected tests with the RELEASE compile of this repository-relative translation unit')
    parser.add_argument('--production-function',action='append',default=[],metavar='FUNCTION',help='fully qualified function to compare; repeatable')
    parser.add_argument('--production-source',type=Path,metavar='PATH',help='alternate translation unit file observed in the test and supplied to both compilers')
    parser.add_argument('--output',type=Path,help='new output directory; existing directories are never reused')
    parser.add_argument('--jobs',type=int,default=4)
    return parser


def resolve_test_inputs(parser, args):
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    production = None
    if args.verify_production:
        unit = args.verify_production
        if not args.only or not args.production_function:
            parser.error('--verify-production requires --only and at least one --production-function')
        if unit.is_absolute() or '..' in unit.parts or not (ROOT/unit).is_file():
            parser.error('--verify-production requires a repository-relative translation unit')
        source = args.production_source or ROOT/unit
        if not source.is_file():
            parser.error('--production-source requires a file')
        production = (ROOT/unit, source.resolve(), list(dict.fromkeys(args.production_function)))
    elif args.production_function or args.production_source:
        parser.error('--production-function and --production-source require --verify-production')
    args.kernels = {}
    for value in args.kernel:
        family, separator, path = value.partition('=')
        if not separator or family not in FAMILIES or family in args.kernels or not Path(path).is_file():
            parser.error('expected unique supported FAMILY=existing-kernel path')
        args.kernels[family] = Path(path).resolve()
    for key in REPLAY_FILES:
        value = getattr(args,key)
        if value:
            if not value.is_file():parser.error('--'+key.replace('_','-')+' requires a file')
            setattr(args,key,value.resolve())
    for host in args.host:
        if not host.is_dir():parser.error('--host requires a directory')
    args.host = [host.resolve() for host in args.host]
    args.production = production


def test_output(path):
    if path:
        output = path.resolve()
        output.mkdir(parents=True, exist_ok=False)
        return output
    parent = ROOT/'build/tests'
    parent.mkdir(parents=True, exist_ok=True)
    return Path(tempfile.mkdtemp(prefix='run-', dir=parent))


def run_selected_jobs(args, output, selected):
    results = {}
    runnable = []
    for job in make_jobs(args,ROOT,output):
        if not selected(job):
            results[job.name] = {'kind':job.kind,'status':'not_selected'}
        elif missing := missing_inputs(job,args):
            results[job.name] = {'kind':job.kind,'status':'skipped','missing':missing}
        else:
            runnable.append(job)
    inputs = [getattr(args, key) for key in REPLAY_FILES]
    allowed_inputs = frozenset(str(path) for path in
                               [*inputs, *args.kernels.values(), *args.host] if path is not None)
    with checked_exec.cancellation_scope() as cancelled:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results.update(pool.map(lambda job:run_job(job,output,allowed_inputs,
                cancel=cancelled,production=args.production),runnable))
        interruption = cancelled()
    return results, interruption


def write_test_summary(output, results, required_names):
    failed = [name for name,result in results.items() if result['status']=='failed']
    skipped = {name:result['missing'] for name,result in results.items() if result['status']=='skipped'}
    required_skips = [name for name in required_names if name in skipped]
    summary = {'passed':sum(r['status']=='passed' for r in results.values()),'failed':failed,
               'skipped':skipped,'required_skips':required_skips,
               'fully_executed':not skipped and not any(r['status']=='not_selected' for r in results.values()),
               'not_selected':sum(r['status']=='not_selected' for r in results.values())}
    report = {'schema':2,'summary':summary,'jobs':dict(sorted(results.items()))}
    (output/'results.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(dict(summary,output=str(output)),indent=2))
    return int(bool(failed or required_skips))


def main(argv=None):
    parser = test_parser()
    args = parser.parse_args(argv)
    resolve_test_inputs(parser, args)
    planned = make_jobs(args, ROOT, Path('<output>'))
    for pattern in args.only+args.require:
        if not any(fnmatch.fnmatchcase(job.name, pattern) for job in planned):
            parser.error('no test job matches '+pattern)
    def required(job):return any(fnmatch.fnmatchcase(job.name,p) for p in args.require)
    def selected(job):return not args.only or required(job) or any(fnmatch.fnmatchcase(job.name,p) for p in args.only)
    if args.list:
        print(json.dumps({'jobs':[{'name':j.name,'kind':j.kind,'requires':list(j.requires),
              'missing':missing_inputs(j,args),'replay_missing':missing_replay_inputs(j),
              'selected':selected(j),'required':required(j)} for j in planned]},indent=2))
        return 0
    output = test_output(args.output)
    results, interruption = run_selected_jobs(args, output, selected)
    status = write_test_summary(output, results, [job.name for job in planned if required(job)])
    return 128 + interruption if interruption else status


if __name__ == '__main__':
    sys.exit(main())
