#!/usr/bin/env python3
"""Run CPU tests and enumerate optional binary replays without hiding omissions."""
import argparse
import concurrent.futures
from dataclasses import dataclass
import fnmatch
import json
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
PYTHON_TESTS = """
tgl_aux_observer tgl_aux_parent tgl_ccs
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
tgl_phy_clock_gating tgl_probe dvmt compat_exports compat_producer host_publication tgl_power_fuses display13_boot_aux
display13_aux display13_sst display13_combo_clock adls_panel_pwm display13_panel_runtime display13_irq_rearm display13_shared_restore
tgl_panel_timing backlight_adapter tgl_panel_power tgl_edp_transcoder tgl_training_pattern
tgl_combo_pll_write tgl_sink_framing tgl_combo_aux_gate tgl_combo_signal_guard
tgl_combo_aux_lifetime tgl_iosurface_compression tgl_panel_depth_route tgl_retained_depth tgl_boot_depth display13_tiling
display13_cursor_resize dsi_presentation dsi_native_mode dsi_backing_adapter dsi_update_dispatch
dsi_path_disposal dsi_clock dsi_quiesce_adapter dsi_quiesce dsi_surface dsi_ggtt
dsi_lifecycle_dispatch dsi_boot_adoption dsi_native_cache dsi_boot_probe dsi_resources
dsi_boot_adapter dsi_port_adapter dsi_apple_adapter fatal_log_storage boot_stack_limits
xelp_combo_clock_guard display13_tc_preparation display13_tc_disconnect display13_dbuf_setup
display13_retirement display13_trial_retirement display13_port_wait display13_agdc
display13_boot_handoff display13_clock_runtime display13_training_frontend framebuffer_donor_runtime compat_bundle_version dsi_backlight_adapter
dsi_restart dsi_panel dsi_command_adapter dsi_irq_live dsi_surface_adapter dsi_aperture_adapter
display13_shutdown display13_wake_notifications released_physical_admission released_topology
accelerator_resources display13_power_dispatch tgl_recovery test_runner_contract sleepable_delay
hdmi_audio_probe hdmi_audio_abi hdmi_hotplug_replay gpu_telemetry_probe gpu_frequency_probe gpu_rc6_probe display_power_probe frame_pacing_probe gpu_memory_probe xelp_flight_recorder_mutants install_preflight tgl_csb_integration host_replay_coverage_test tgl_csb_guard_mutants e51_qualification e6_display_probe e6_qualification e6_ui_probe e6_visual_model plist_safe checked_exec pvs_gate_test
""".split()
MACOS_HOST_TESTS = set('tgl_ccs bigsur_pmap monterey_pmap ventura_pmap sonoma_pmap sequoia_pmap tahoe_pmap sonoma_iosurface tahoe_iosurface tgl_boot_depth dsi_boot_adapter'.split())
FAMILIES = {'BigSur':'bigsur', 'Monterey':'monterey', 'Ventura':'ventura',
            'Sonoma':'sonoma', 'Sequoia':'sequoia', 'Tahoe':'tahoe'}
DONOR_TESTS = """dsi_aperture_adapter display13_boot_handoff tgl_aux_native tgl_boot_power tgl_disable_native display13_agdc display13_shutdown dsi_update_dispatch dsi_path_disposal
dsi_surface dsi_native_cache dsi_native_mode dsi_boot_probe dsi_port_adapter
dsi_apple_adapter dsi_apple_timing_native adls_ddi_power_native display13_tc_preparation
display13_retirement display13_port_wait framebuffer_training_registration
framebuffer_common tgl_hdmi_wiring framebuffer_donor_runtime display13_training_lease
display13_tc_native display13_ddc tgl_power_fuses display13_aux display13_sst
display13_combo_clock adls_panel_pwm display13_panel_runtime tgl_panel_timing
tgl_agdc_port_status tgl_tc_native tgl_tc_mode tgl_mode_native tgl_panel_depth_route tgl_retained_depth tgl_boot_depth
adls_donor adls_clock_native dp_training_interval tgl_display_retention""".split()
ACCELERATOR_TESTS = """xelp_video_irq adlp_video_route tgl_ccs tgl_completion_cache tgl_cps_color_pipe tgl_ff_dop
tgl_ff_mode tgl_object_preemption tgl_object_selector tgl_render_flush
dsi_backing_adapter dsi_backing_native tgl_rpcs_native small_gt_urb
tgl_tlb_preparser tgl_semaphore_tlb tgl_iosurface_compression tgl_gt2_urb""".split()

@dataclass
class Job:
    name: str
    kind: str
    steps: list
    requires: tuple = ()


def _add_cpp_jobs(jobs, root, output):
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
        if source.stem in {"tgl_csb", "tgl_host_map_overlap", "xelp_queue_memory", "xelp_queue_trace", "xelp_video_irq_host", "e6_display_quality", "xelp_flight_recorder"}:
            release_exe = output/(name+"_ndebug")/"test"
            jobs.append(Job(name+"_ndebug", 'cpu', [
                ('compile', ['clang++','-std=c++17','-O1','-g','-DNDEBUG',
                             '-fsanitize=address,undefined','-fno-omit-frame-pointer',
                             '-I'+str(root/'WhateverXe'),str(source),'-o',str(release_exe)]),
                ('execute', [str(release_exe)])]))


def _add_python_jobs(jobs, root):
    for name in PYTHON_TESTS:
        kind = 'source-lint' if name == 'xelp_forcewake_irq' else 'cpu'
        jobs.append(Job(name, kind, [('script', [sys.executable,str(root/'tests'/(name+'.py'))])],
                        ('macos',) if name in MACOS_HOST_TESTS else ()))


def _add_native_jobs(jobs, args, root, names, requirement, native_names):
    for name in names:
        command = [sys.executable,str(root/'tests'/(name+'.py'))]
        if getattr(args, requirement):
            command.append(str(getattr(args, requirement)))
        label = name if name in native_names else name+'_native'
        jobs.append(Job(label, 'binary-check', [('script', command)], (requirement,)))


def _replay_command(root, name, values):
    script = 'display13_boot_handoff' if name == 'display13_boot_resource' else name
    return [sys.executable,str(root/'tests'/(script+'.py'))]+[str(v) for v in values if v is not None]


def _add_special_replays(jobs, args, root, output):
    # Replays with additional evidence or a distinct original input. Their
    # dependencies are visible even when these modes cannot be selected yet.
    for name, requirements, values in [
        ('tgl_ccs_alignment',('accelerator','ccs_records'),[args.accelerator,args.ccs_records]),
        ('tgl_outer_flush',('accelerator',),[args.accelerator,args.outer_source or root/'WhateverXe/kern_xe.cpp']),
        ('tgl_dkl_signal',('donor','linux_tables'),[args.donor,'--linux-tables',args.linux_tables]),
        ('display13_boot_resource',('donor','accelerator'),[args.donor,args.accelerator]),
        ('tgl_pcode_edram',('pcode_donor',),[args.pcode_donor,'--audit-copy',output/'tgl_pcode_edram_native/audit-copy'])]:
        command = _replay_command(root, name, values)
        jobs.append(Job(name+'_native','binary-check',[('script',command)],requirements))
    command = [sys.executable,str(root/'tests/xelp_forcewake_irq.py')]
    if args.accelerator:
        command += ['--donor',str(args.accelerator)]
    jobs.append(Job('xelp_forcewake_irq_native','binary-check',[('script',command)],('accelerator',)))
    for name,requirements,values in [
        ('tgl_reset_poll_native',('accelerator',),[args.accelerator]),
        ('tgl_recovery_native',('accelerator','ioaccel'),[args.accelerator,args.ioaccel])]:
        command=[sys.executable,str(root/'tests'/(name+'.py'))]+[str(v) for v in values if v is not None]
        jobs.append(Job(name,'binary-check',[('script',command)],requirements))


def _add_kernel_replays(jobs, args, root):
    for family, prefix in FAMILIES.items():
        command = [sys.executable,str(root/'tests'/(prefix+'_pmap.py'))]
        if family in args.kernels:
            command += ['--kernel',str(args.kernels[family])]
        if args.hde_source:
            command += ['--hde-source',str(args.hde_source)]
        jobs.append(Job(prefix+'_pmap_native','binary-check',[('script',command)],(family,'hde_source')))


def _add_host_power_replay(jobs, args, root):
    command = [sys.executable,str(root/'tests/host_power_contract.py')]
    if args.hde_source:
        command += ['--hde-source',str(args.hde_source)]
    for host in args.host:
        command += ['--host',str(host)]
    jobs.append(Job('host_power_native','binary-check',[('script',command)],('host','hde_source')))


def make_jobs(args, root, output):
    jobs = []
    _add_cpp_jobs(jobs, root, output)
    _add_python_jobs(jobs, root)
    _add_native_jobs(jobs, args, root, DONOR_TESTS, 'donor',
                     {'dsi_apple_timing_native','adls_ddi_power_native'})
    _add_native_jobs(jobs, args, root, ACCELERATOR_TESTS, 'accelerator',
                     {'dsi_backing_native','tgl_rpcs_native'})
    _add_special_replays(jobs, args, root, output)
    _add_kernel_replays(jobs, args, root)
    _add_host_power_replay(jobs, args, root)
    names = [job.name for job in jobs]
    if len(set(names)) != len(names):
        raise ValueError('duplicate test job names')
    return jobs


def missing_inputs(job, args):
    return [key for key in job.requires if not (sys.platform == 'darwin' if key == 'macos' else
            args.kernels.get(key) if key in FAMILIES else getattr(args,key))]


def _compile_stage_argv(command, directory, executable):
    source = Path(command[-3]) if len(command) >= 4 else Path()
    prefix = ['clang++', *COMPILE_FLAGS]
    suffix = [*SANITIZER_FLAGS, '-I'+str(ROOT/'WhateverXe'), str(source), '-o', executable]
    if (command not in (prefix+suffix, prefix+['-DNDEBUG']+suffix) or
            source.parent != ROOT/'tests' or source.suffix != '.cpp' or
            source.is_symlink() or not source.is_file() or
            (directory/'test').exists() or (directory/'test').is_symlink()):
        raise ValueError("unqualified test compilation")
    return [checked_exec.find_compiler(), *command[1:]]


def _execute_stage_argv(command, directory, compiled, executable):
    if not compiled or command != [executable]:
        raise ValueError("execution requires this job's successful compilation")
    checked_exec.validate_executable(directory/'test')
    return command


def _validate_stage_command(command):
    if (type(command) is not list or not command or
            any(type(arg) is not str or '\x00' in arg for arg in command)):
        raise ValueError("invalid test argument vector")


def _stage_argv(stage, command, directory, compiled, allowed_inputs):
    """Admit only checkout fixtures, the qualified compiler, and this job's build."""
    _validate_stage_command(command)
    executable = str(directory/'test')
    if stage == 'compile':
        return _compile_stage_argv(command, directory, executable)
    if stage == 'execute':
        return _execute_stage_argv(command, directory, compiled, executable)
    if stage == 'script':
        return _script_stage_argv(command, directory, allowed_inputs)
    raise ValueError("unqualified test stage")


def _script_stage_argv(command, directory, allowed_inputs):
    if len(command) >= 2 and command[0] == sys.executable:
        script = Path(command[1])
        if (script.parent == ROOT/'tests' and script.suffix == '.py' and
                not script.is_symlink() and script.is_file() and
                _replay_arguments_allowed(script, command[2:], directory, allowed_inputs)):
            return command
    raise ValueError("unqualified test stage")


def _replay_arguments_allowed(script, arguments, directory, allowed_inputs):
    # Explicitly supplied, validated input paths only. Two fixed replay paths
    # are generated by make_jobs rather than supplied by the caller.
    permitted = set(allowed_inputs)
    if script.name == 'tgl_outer_flush.py':
        permitted.add(str(ROOT/'WhateverXe/kern_xe.cpp'))
    if script.name == 'tgl_pcode_edram.py' and directory.name == 'tgl_pcode_edram_native':
        permitted.add(str(directory/'audit-copy'))
    return all(arg in REPLAY_FLAGS or arg in permitted for arg in arguments)


def run_job(job, output, allowed_inputs=(), *, cancel=None):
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
            try:
                argv = _stage_argv(stage, command, directory, compiled, allowed_inputs)
                rc = checked_exec.run_qualified_test_stage(
                    argv, stage=stage, timeout=STAGE_TIMEOUT_SECONDS, log=log,
                    cancel=cancel).returncode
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
            result['stages'].append({'stage':stage,'returncode':rc})
            if rc:
                result.update(status='failed',failed_stage=stage)
                break
    result['seconds'] = round(time.monotonic()-start,3)
    return job.name, result


def _argument_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--donor',type=Path)
    parser.add_argument('--accelerator',type=Path)
    parser.add_argument('--ioaccel',type=Path,help='exact native IOAcceleratorFamily2 for recovery callback replay')
    parser.add_argument('--kernel',action='append',default=[],metavar='FAMILY=PATH')
    parser.add_argument('--host',action='append',type=Path,default=[])
    parser.add_argument('--hde-source',type=Path)
    for option in ['ccs-records','outer-source','linux-tables','pcode-donor']:
        parser.add_argument('--'+option,type=Path)
    parser.add_argument('--list',action='store_true',help='list every job and missing input, without running')
    parser.add_argument('--only',action='append',default=[],metavar='GLOB',help='select jobs; repeatable')
    parser.add_argument('--require',action='append',default=[],metavar='GLOB',help='also select these jobs and fail if inputs are absent')
    parser.add_argument('--output',type=Path,help='new output directory; existing directories are never reused')
    parser.add_argument('--jobs',type=int,default=4)
    return parser


def _resolve_inputs(args, parser):
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    args.kernels = {}
    for value in args.kernel:
        family, separator, path = value.partition('=')
        if not separator or family not in FAMILIES or family in args.kernels or not Path(path).is_file():
            parser.error('expected unique supported FAMILY=existing-kernel path')
        args.kernels[family] = Path(path).resolve()
    for key in ['donor','accelerator','ioaccel','hde_source','ccs_records','outer_source','linux_tables','pcode_donor']:
        value = getattr(args,key)
        if value:
            if not value.is_file():parser.error('--'+key.replace('_','-')+' requires a file')
            setattr(args,key,value.resolve())
    for host in args.host:
        if not host.is_dir():parser.error('--host requires a directory')
    args.host = [host.resolve() for host in args.host]


def _matches_patterns(job, patterns):
    return any(fnmatch.fnmatchcase(job.name, pattern) for pattern in patterns)


def _required(job, args):
    return _matches_patterns(job, args.require)


def _selected(job, args):
    return not args.only or _required(job, args) or _matches_patterns(job, args.only)


def _validate_patterns(planned, args, parser):
    for pattern in args.only + args.require:
        if not any(fnmatch.fnmatchcase(job.name, pattern) for job in planned):
            parser.error('no test job matches '+pattern)


def _print_plan(planned, args):
    print(json.dumps({'jobs': [{'name': j.name, 'kind': j.kind, 'requires': list(j.requires),
          'missing': missing_inputs(j, args), 'selected': _selected(j, args),
          'required': _required(j, args)} for j in planned]}, indent=2))


def _create_output(args):
    if args.output:
        output = args.output.resolve();output.mkdir(parents=True,exist_ok=False)
    else:
        parent = ROOT/'build/tests';parent.mkdir(parents=True,exist_ok=True)
        output = Path(tempfile.mkdtemp(prefix='run-',dir=parent))
    return output


def _partition_jobs(args, output):
    results = {}
    runnable = []
    required_skips = []
    for job in make_jobs(args,ROOT,output):
        if not _selected(job, args):
            results[job.name] = {'kind':job.kind,'status':'not_selected'}
        elif missing := missing_inputs(job,args):
            results[job.name] = {'kind':job.kind,'status':'skipped','missing':missing}
            if _required(job, args):required_skips.append(job.name)
        else:
            runnable.append(job)
    return results, runnable, required_skips


def _allowed_inputs(args):
    inputs = [getattr(args, key) for key in
              ('donor','accelerator','ioaccel','hde_source','ccs_records',
               'outer_source','linux_tables','pcode_donor')]
    return frozenset(str(path) for path in
                               [*inputs, *args.kernels.values(), *args.host] if path is not None)


def _execute_jobs(args, output, results, runnable):
    allowed_inputs = _allowed_inputs(args)
    with checked_exec.cancellation_scope() as cancelled:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results.update(pool.map(lambda job:run_job(job,output,allowed_inputs,cancel=cancelled),runnable))
        interruption = cancelled()
    return interruption


def _summarize_results(results, required_skips):
    failed = [name for name,result in results.items() if result['status']=='failed']
    skipped = {name:result['missing'] for name,result in results.items() if result['status']=='skipped'}
    return {'passed':sum(r['status']=='passed' for r in results.values()),'failed':failed,
               'skipped':skipped,'required_skips':required_skips,
               'fully_executed':not skipped and not any(r['status']=='not_selected' for r in results.values()),
               'not_selected':sum(r['status']=='not_selected' for r in results.values())}


def main(argv=None):
    parser = _argument_parser()
    args = parser.parse_args(argv)
    _resolve_inputs(args, parser)
    planned = make_jobs(args, ROOT, Path('<output>'))
    _validate_patterns(planned, args, parser)
    if args.list:
        _print_plan(planned, args)
        return 0
    output = _create_output(args)
    results, runnable, required_skips = _partition_jobs(args, output)
    interruption = _execute_jobs(args, output, results, runnable)
    summary = _summarize_results(results, required_skips)
    report = {'schema': 2, 'summary': summary, 'jobs': dict(sorted(results.items()))}
    (output/'results.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(dict(summary, output=str(output)), indent=2))
    return 128 + interruption if interruption else int(bool(summary['failed'] or required_skips))


if __name__ == '__main__':
    sys.exit(main())
