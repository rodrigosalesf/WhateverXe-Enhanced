#!/usr/bin/env python3
"""Harden the pinned XeGfx stage-1 startup; host tests, not kernel execution."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys

PINS = {
    "xg_kern.c": "ce70e2a0b308b17abfc731608c25bd8edb2f542e",
    "xg_task.c": "dafd9da7d3c300ea8198c8f7d0acbe917be11059",
}


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError("source anchor drift: " + old[:100])
    return text.replace(old, new)


def blob(data):
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def function(text, signature, next_anchor):
    start = text.index(signature)
    end = text.index(next_anchor, start)
    return text[start:end].rstrip()


def compile_run(cc, work, name, source, expected=0):
    path = work / (name + ".c")
    exe = work / name
    path.write_text(source)
    subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(path), "-o", str(exe)], check=True)
    result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
    if result.returncode != expected:
        raise RuntimeError(f"{name}: expected {expected}, got {result.returncode}: {result.stderr}")
    print(name, "PASS", "expected exit", expected)


def main(root, work):
    work.mkdir(parents=True, exist_ok=True)
    cc = os.environ.get("CC", "clang")
    fbsd = root / "shim/src/fbsd"
    task = fbsd / "xg_task.c"
    kern = fbsd / "xg_kern.c"
    init = fbsd / "xg_init.c"
    for path in (task, kern):
        if blob(path.read_bytes()) != PINS[path.name]:
            raise ValueError("upstream drift: " + path.name)
    task_s, kern_s, init_s = (p.read_text() for p in (task, kern, init))
    old_task = function(task_s, "void\nxg_task_init(void)\n", "\n/* ---- callouts ---- */")
    fake_task = r"""
#include <errno.h>
#include <stddef.h>
struct taskqueue { int dummy; };
static struct taskqueue storage;
static struct taskqueue *taskqueue_thread;
static int fail_alloc, fail_start, launches, frees;
#define M_WAITOK 0
#define PWAIT 0
static struct taskqueue *xg_tq_create(const char *name, int flags) {
    (void)name; (void)flags; return fail_alloc ? NULL : &storage;
}
static int taskqueue_start_threads(struct taskqueue **p,int n,int pri,const char *name) {
    (void)n; (void)pri; (void)name; ++launches;
    return (!*p || fail_start) ? ENOMEM : 0;
}
void taskqueue_free(struct taskqueue *p) { if (p == &storage) ++frees; }
"""
    # Reproduce the real bug: a failed thread launch leaves a published queue.
    compile_run(cc, work, "task_red", fake_task + old_task + r"""
int main(void) {
    fail_start = 1; xg_task_init();
    return taskqueue_thread != NULL && launches == 1 && frees == 0 ? 42 : 1;
}
""", expected=42)
    new_task = r"""int
xg_task_init(void)
{
    int err;
    if (taskqueue_thread != NULL)
        return (EALREADY);
    taskqueue_thread = xg_tq_create("thread taskq", M_WAITOK);
    if (taskqueue_thread == NULL)
        return (ENOMEM);
    err = taskqueue_start_threads(&taskqueue_thread, 1, PWAIT, "thread taskq");
    if (err != 0) {
        /* One requested worker: on launch failure none can be alive. */
        taskqueue_free(taskqueue_thread);
        taskqueue_thread = NULL;
        return (err);
    }
    return (0);
}"""
    compile_run(cc, work, "task_green", fake_task + new_task + r"""
int main(void) {
    fail_alloc = 1;
    if (xg_task_init() != ENOMEM || taskqueue_thread || launches || frees) return 1;
    fail_alloc = 0; fail_start = 1;
    if (xg_task_init() != ENOMEM || taskqueue_thread || launches != 1 || frees != 1) return 2;
    fail_start = 0;
    if (xg_task_init() != 0 || !taskqueue_thread || launches != 2 || frees != 1) return 3;
    if (xg_task_init() != EALREADY || launches != 2) return 4;
    return 0;
}
""")
    task_s = replace_once(task_s, old_task, new_task)
    task_s = replace_once(task_s,
        '\t\ta->tq = tq;\n\t\ta->slot = tq->tq_nthreads++;',
        '\t\tif (a == NULL)\n\t\t\treturn (ENOMEM);\n\t\ta->tq = tq;\n\t\ta->slot = tq->tq_nthreads++;')
    # Check CPU bounds before mutating the shim's state instead of panicking.
    kern_s = replace_once(kern_s, "void\nxg_kern_init(void)", "int\nxg_kern_init(void)")
    kern_s = replace_once(kern_s,
        '\txg_boot_abs = 0;\n\tmp_ncpus = (int)real_ncpus;\n\tmp_maxid = mp_ncpus - 1;\n\tif (mp_ncpus > XG_MAXCPU)\n\t\tpanic("xegfx: %d CPUs, XG_MAXCPU is %d", mp_ncpus, XG_MAXCPU);',
        '\tif (real_ncpus <= 0 || real_ncpus > XG_MAXCPU)\n\t\treturn (EINVAL);\n\txg_boot_abs = 0;\n\tmp_ncpus = (int)real_ncpus;\n\tmp_maxid = mp_ncpus - 1;')
    kern_s = replace_once(kern_s,
        '\tstrlcpy(proc0.p_comm, "kernel", sizeof(proc0.p_comm));\n}',
        '\tstrlcpy(proc0.p_comm, "kernel", sizeof(proc0.p_comm));\n\treturn (0);\n}')
    # The prior qualification patch has already disabled legacy dispatch.
    init_s = replace_once(init_s, "void xg_kern_init(void);", "int xg_kern_init(void);")
    init_s = replace_once(init_s, "void xg_task_init(void);", "int xg_task_init(void);")
    old_dispatch = function(init_s, "void\nxg_start_stage(int stage)\n", "\n/* No legacy full startup")
    new_dispatch = r"""int
xg_start_stage(int stage)
{
    static int attempted;
    int err;
    if (stage != 1)
        return (EPERM);
    if (attempted)
        return (EALREADY);
    attempted = 1;
    xg_progress = 11;
    err = xg_kern_init();
    if (err != 0)
        return (err);
    xg_progress = 12;
    xg_sched_init();
    xg_progress = 13;
    xg_vm_init();
    xg_progress = 14;
    xg_misc_init();
    xg_progress = 15;
    err = xg_task_init();
    if (err != 0)
        return (err);
    xg_progress = 16;
    return (0);
}"""
    fake_dispatch = r"""
#include <errno.h>
static int xg_progress, cpu_error, task_error, calls;
static int xg_kern_init(void) { ++calls; return cpu_error; }
static void xg_sched_init(void) { ++calls; }
static void xg_vm_init(void) { ++calls; }
static void xg_misc_init(void) { ++calls; }
static int xg_task_init(void) { ++calls; return task_error; }
"""
    for name, main_body in {
        "dispatch_cpu_failure": "cpu_error=EINVAL; return !(xg_start_stage(1)==EINVAL && calls==1 && xg_progress==11 && xg_start_stage(1)==EALREADY && calls==1);",
        "dispatch_task_failure": "task_error=ENOMEM; return !(xg_start_stage(1)==ENOMEM && calls==5 && xg_progress==15 && xg_start_stage(1)==EALREADY && calls==5);",
        "dispatch_success": "for(int s=0;s<=7;++s) if(s!=1 && xg_start_stage(s)!=EPERM) return 1; return !(calls==0 && xg_start_stage(1)==0 && calls==5 && xg_progress==16 && xg_start_stage(1)==EALREADY && calls==5);",
    }.items():
        compile_run(cc, work, name, fake_dispatch + new_dispatch + "\nint main(void) {" + main_body + "}\n")
    init_s = replace_once(init_s, old_dispatch, new_dispatch)
    task.write_text(task_s)
    kern.write_text(kern_s)
    init.write_text(init_s)
    print("E7B_STAGE1_FAILURE_PROPAGATION_HOST_PASS; no kernel execution")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
