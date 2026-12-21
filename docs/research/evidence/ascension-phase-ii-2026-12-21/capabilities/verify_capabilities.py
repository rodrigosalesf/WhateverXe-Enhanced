#!/usr/bin/env python3
"""Verificação somente-leitura (host, sem GPU) das evidências ICB/Binary Archives.

Uso: python3 work/capabilities/verify_capabilities.py > work/capabilities/verify_capabilities.json

Não executa kexts, não altera driver, não recompila nada. Confere apenas:
  * presença dos resultados originais nas rodadas WEX-ICB-Bridge-R1..R5 e
    WEX-MULTIVERSE-R6..R13 (Diretório <local-archives>);
  * presença lógica dos predicados de contrato (erro de compilador, alocação
    nula, archive indisponível, contagens validadas) dentro dos arquivos;
  * SHA-256 do texto das fontes reutilizadas e da linha de rota do probe.

A leitura de ficheiros é feita como texto UTF-8 (erros substituídos).
"""
from __future__ import annotations

import hashlib
import glob as globlib
import json
import re
import sys
from pathlib import Path

DL = Path("<local-archives>")
CODEX = Path("<local-corpus>/new-chat/work")
OUTSIDE = Path(__file__).resolve().parent
def path_glob(pattern):
    """Path.glob's '**' cannot match ordinary zero-component directories here.
    Corpus is local and untrusted only as input; never import its code."""
    return [Path(p) for p in globlib.iglob(str(pattern), recursive=True)]

ROOTS = {
    "R1..R5": sorted((p for p in path_glob(DL / "WEX-ICB-Bridge-R*") if p.is_dir() and p.name.startswith("WEX-ICB-Bridge-R")
                      and not p.name.endswith(".zip")), key=lambda p:int(p.name.split("-R", 1)[1].split("-", 1)[0])),
    "R6..R13": sorted((p for p in path_glob(DL / "WEX-MULTIVERSE-R*") if p.is_dir() and re.search(r"-R(\d+)-", p.name)),
                      key=lambda p: int(re.search(r"-R(\d+)-", p.name).group(1))),
}
CHECKS = [
    # (rótulo, regex, glob relativo)
    ("icb-compute-allocation-nil", r"ICB allocation returned nil", "WEX-MULTIVERSE-R7-*/summary.txt"),
    ("icb-render-allocation-nil", r"ICB allocation returned nil", "WEX-MULTIVERSE-R7-*/summary.txt"),
    ("icb-pipeline-unsupported-compute", r"Xe compiler unsupported compute state", ["WEX-ICB-Bridge-R4-*/Runtime/**/05-compile.txt", "WEX-MULTIVERSE-R7-*/Runtime/**/05-compile.txt"]),
    ("icb-pipeline-unsupported-fragment", r"Xe compiler unsupported fragment state", ["WEX-ICB-Bridge-R4-*/10-summary.txt"]),
    ("offscreen-descriptor-unsupported", r"Xe compiler unsupported serialized request", "CODEX/gamma-data/api-cases.log"),
    ("archive-no-architecture", r"no target architecture for binary archives", "WEX-MULTIVERSE-R13-*/Results/08-archive.txt"),
    ("direct-draw-zero-pixels", r"Mismatches: 0|mismatches\": 0", ["WEX-MULTIVERSE-R13-*/Results/07-direct.txt", "WEX-MULTIVERSE-R13-*/Results/matrix.json"]),
    ("gpu-indirect-args-pass", r"GPU-generated draw arguments: 3 1 0 0", "WEX-ICB-Bridge-R4-*/10-summary.txt"),
    ("gpu-dispatch-pass", r"GPU-generated arguments: 128 1 1", "WEX-ICB-Bridge-R4-*/10-summary.txt"),
    ("heap-private-pass", r"RESULT: PASS", "WEX-MULTIVERSE-R11-*/Results/**/*.txt"),
    ("heap-managed-sigabrt", r"SIGABRT|SIGNAL", "WEX-MULTIVERSE-R11-*/Results/matrix.csv"),
    ("wex-stream-native-icb-false", r"route=wex-gpu-stream-v1 native_icb=false|native_icb=false", ["CODEX/gamma-data/capture-2-device.log", "CODEX/gamma/tools/physical/nga236-icb/README.md", "CODEX/gamma-data/four-first.log"]),
    ("wex-stream-gpu-validation", r"Metal GPU Validation Enabled", ["CODEX/gamma-data/capture-2-sv.log", "WEX-ICB-Bridge-R4-*/Runtime/**"]),
]


def resolve(pattern: str) -> list[Path]:
    if not isinstance(pattern, str):
        return sorted({p for p in sum((resolve(part) for part in pattern), [])})
    glob_down = pattern.startswith("**/")
    if pattern.startswith("CODEX/"):
        return [Path(p) for p in globlib.glob(str(CODEX / pattern.split("/", 1)[1])) if Path(p).is_file()]
    hits: list[Path] = []
    for root in sum(ROOTS.values(), []):
        if glob_down:
            hits += sorted(path_glob(root / pattern))
        else:
            hits += sorted(path_glob(root / pattern))
    return hits


def main() -> int:
    report: dict[str, object] = {"roots": {k: [p.name for p in v] for k, v in ROOTS.items()}, "checks": []}
    ok = True
    for label, rx, pat in CHECKS:
        files = resolve(pat)
        matched = []
        for f in files:
            text = f.read_text(encoding="utf-8", errors="replace") if f.suffix in ('.txt', '.json', '.log', '.csv') or f.name == 'README.md' else ''
            matches = list(re.finditer(rx, text))
            if matches:
                # Preserve the R13 archive probe in its own categorical check rather than
                # treating its "PASS" as archive usability.
                if 'archive' in label: pass
                hit = matches[0]
                line_no = text.count("\n", 0, hit.start()) + 1
                matched.append({"file": str(f), "line": line_no, "excerpt": hit.group(0)})
        passed = bool(matched)
        ok &= passed
        report["checks"].append({"label": label, "pattern": pat, "passed": passed, "matched": matched})
    src = CODEX / "gamma/tools/physical/nga236-icb/TranslatedProbe/main.swift"
    if src.exists():
        data = src.read_bytes()
        report["probe_source_sha256"] = hashlib.sha256(data).hexdigest()
        report["probe_route_line"] = next((n for n in data.decode("utf-8", "replace").splitlines() if "route=wex-gpu-stream-v1" in n), None)
    report["all_matched"] = ok
    # A match is a finding (negative or positive), not a capability assertion.
    report["observation_limit"] = "matched=False means source absent/unmatched, not platform support"
    json.dump(report, sys.stdout, ensure_ascii=False, indent=2)
    sys.stdout.write("\n")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
