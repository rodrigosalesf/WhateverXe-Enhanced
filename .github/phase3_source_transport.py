#!/usr/bin/env python3
"""Prepare exact reviewed Git blobs; never update repository refs."""
import base64
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import urllib.error
import urllib.request

REPO = "rodrigosalesf/WhateverXe-Enhanced"
BASE = "f4a06e4088c32d4dfc267cc2a5c6b37ad6fe5da9"
EXPECTED_TREE = "37075397ad36099693589bb6a54de5c64858b969"
TOKEN = os.environ.pop("GH_TOKEN", "")
ROOT = Path(sys.argv[1]).resolve()
OUT = Path(sys.argv[2]).resolve()
PLAN = json.loads(Path(__file__).with_name("phase3_source_transport.json").read_text())


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def git(*args, data=None):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], input=data).decode().strip()


def blob(data):
    return hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def publish(data):
    payload = json.dumps({"content": base64.b64encode(data).decode(), "encoding": "base64"}).encode()
    request = urllib.request.Request("https://api.github.com/repos/" + REPO + "/git/blobs",
        data=payload, method="POST", headers={"Authorization": "Bearer " + TOKEN,
        "Accept": "application/vnd.github+json", "Content-Type": "application/json",
        "X-GitHub-Api-Version": "2022-11-28", "User-Agent": "WhateverXe-reviewed-source-transport"})
    try:
        with urllib.request.build_opener(NoRedirect).open(request, timeout=45) as response:
            require(response.status == 201, "Blob status mismatch")
            result = json.load(response)
    except urllib.error.HTTPError as error:
        raise RuntimeError("Blob creation HTTP " + str(error.code)) from None
    except (urllib.error.URLError, TimeoutError, OSError):
        raise RuntimeError("Blob creation transport failure") from None
    require(result["sha"] == blob(data), "Published blob identity mismatch")
    return result["sha"]


require(TOKEN and PLAN["base"] == BASE and PLAN["tree"] == EXPECTED_TREE, "Invalid transport configuration")
require(git("rev-parse", "HEAD") == BASE and not git("status", "--porcelain"), "Source is not clean exact baseline")
paths = [item["path"] for item in PLAN["files"]]
allowed = {"WhateverXe/kern_xe.cpp", "WhateverXe/kern_dsi_adapter_lifecycle.inc",
    "tests/display13_surface_owner.py", "tests/display13_surface_owner_fixture.cpp",
    "tests/display13_retirement.py", "tests/display13_retirement_fixture.cpp",
    "tools/test.py", "tests/test_runner_contract.py", "tests/README.md",
    ".github/workflows/engineering-quality.yml"}
require(len(paths) == len(set(paths)) and set(paths) == allowed, "Unexpected file set")
for item in PLAN["files"]:
    path = ROOT / item["path"]
    require(not path.is_symlink() and blob(path.read_bytes()) == item["before_blob"], "Baseline file mismatch")
patch = PLAN["patch"].encode()
require(hashlib.sha256(patch).hexdigest() == PLAN["patch_sha256"], "Patch integrity mismatch")
git("apply", "--check", "-", data=patch)
git("apply", "-", data=patch)
require(set(git("diff", "--name-only").splitlines()) == allowed, "Patch changed an unexpected path")
git("diff", "--check")
for item in PLAN["files"]:
    raw = (ROOT / item["path"]).read_bytes()
    require(blob(raw) == item["after_blob"] and hashlib.sha256(raw).hexdigest() == item["sha256"], "Reviewed content mismatch")
git("add", "--", *paths)
require(git("write-tree") == EXPECTED_TREE, "Reviewed tree mismatch")
for item in PLAN["files"]:
    item["published_blob"] = publish((ROOT / item["path"]).read_bytes())
receipt = {"base": BASE, "tree": EXPECTED_TREE, "files": PLAN["files"],
    "worker": os.environ.get("GITHUB_SHA"), "run": os.environ.get("GITHUB_RUN_ID"),
    "candidate_ref_updated": False, "tests_executed_by_transport": False,
    "status": "exact_reviewed_blobs_prepared"}
OUT.mkdir(exist_ok=False)
(OUT / "source-transport-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
print("SOURCE_TRANSPORT_RECEIPT=" + json.dumps(receipt, sort_keys=True))
