#!/usr/bin/env python3
"""Prepare one checksum-reviewed Git blob; never update a branch or build a kext."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import urllib.request

BASE = "0e35ed854a57e173204e995f833fe431d2d6e978"
OLD_SHA256 = "23317e74fe2c27a3734fbd0d165ac5181dce817f006e74775a8199f02ef7669f"
NEW_SHA256 = "10e569cb224286b93b953a435248a43c95d797bb6f71111e3e31429a144cb2fd"
NEW_BLOB = "0615022a783323e9153164b969ebacca2deae7d9"
source = Path("WhateverXe/kern_xe.cpp").read_bytes()
if hashlib.sha256(source).hexdigest() != OLD_SHA256:
    raise SystemExit("Source does not match the reviewed candidate")
text = source.decode("utf-8")
start = text.index("static Display13FBMemory::Readout display13FBInspectMemory(")
end = text.index("\n}\n}", start) + 2
old = text[start:end]
if old.count("return finish(r);") != 7:
    raise SystemExit("Unexpected early exits")
new = old.replace(
    "const auto finish=[&](Display13FBMemory::Readout result) {",
    "// Finalize in place: do not copy Readout through another return-by-value\n"
    "\t// boundary on every early exit of the DEBUG kernel build.\n"
    "\tconst auto finish=[&]() {",
)
new = new.replace("if(result.status!=Display13FBMemory::Status::Complete)",
                  "if(r.status!=Display13FBMemory::Status::Complete)")
new = new.replace("Display13FBScanoutProof::Publish,&result);",
                  "Display13FBScanoutProof::Publish,&r);")
new = new.replace("\n\t\treturn result;", "")
new = new.replace("return finish(r);", "{finish();return r;}")
new = new.replace("return finish(Display13FBMemory::inspect(",
                  "r=Display13FBMemory::inspect(")
new = new.replace("dsiLogicalSurface(fb)));",
                  "dsiLogicalSurface(fb));\n\tfinish();return r;")
new = new.replace("\n\t\t{finish();return r;}\n", "\n\t\tfinish();return r;\n")
if new.count("finish();") != 8 or new.count("return r;") != 8:
    raise SystemExit("Unexpected finalization or return count")
result = (text[:start] + new + text[end:]).encode("utf-8")
if hashlib.sha256(result).hexdigest() != NEW_SHA256:
    raise SystemExit("Result does not match the independently reviewed source")
blob = hashlib.sha1(b"blob " + str(len(result)).encode("ascii") + b"\0" + result).hexdigest()
if blob != NEW_BLOB:
    raise SystemExit("Unexpected Git object identity")
request = urllib.request.Request(
    "https://api.github.com/repos/rodrigosalesf/WhateverXe-Enhanced/git/blobs",
    data=json.dumps({"encoding": "utf-8", "content": result.decode("utf-8")}).encode("utf-8"),
    headers={
        "Authorization": "Bearer " + os.environ["GH_TOKEN"],
        "Accept": "application/vnd.github+json",
        "Content-Type": "application/json",
        "X-GitHub-Api-Version": "2022-11-28",
    },
    method="POST",
)
with urllib.request.urlopen(request, timeout=45) as response:
    created = json.load(response)
if created.get("sha") != NEW_BLOB:
    raise SystemExit("GitHub returned a different blob identity")
receipt = {
    "schema_version": 1,
    "purpose": "Reviewed scanout epilogue blob; no candidate qualification",
    "repository": "rodrigosalesf/WhateverXe-Enhanced",
    "base_candidate": BASE,
    "worker_commit": subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
    "worker_ref": os.environ["GITHUB_REF"],
    "worker_run_id": os.environ["GITHUB_RUN_ID"],
    "worker_run_attempt": os.environ["GITHUB_RUN_ATTEMPT"],
    "patch_identity": "scanout-readout-in-place-epilogue",
    "path": "WhateverXe/kern_xe.cpp",
    "source_sha256": OLD_SHA256,
    "result_sha256": NEW_SHA256,
    "git_blob_sha": NEW_BLOB,
    "result_bytes": len(result),
    "exits_preserved": 8,
    "branches_updated": False,
    "tests_executed": False,
    "kernel_stack_limit_changed": False,
}
Path("patch-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
print(json.dumps(receipt, indent=2))
