#!/usr/bin/env python3
"""Prepare a local copy of the pinned Tahoe VA driver with XeVP9."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

PACKAGE = Path(__file__).resolve().parent
BUNDLE = "AppleIntelTGLGraphicsVADriver.bundle"
VA = "AppleIntelTGLGraphicsVADriver"
MACHOS = Path("Contents/MacOS")
STOCK = {
    VA: "3eb19591d8b00c84771f3055f33c4765c33916bf56ea203283de9e6fe2a1cffd",
    "P": "afcad7178464791ef1d0049fcad46a8dc8b0c6af7176c9c70c0524a380879e4a",
    "TGLVA": "390991b3a0467c0f98992b90e2ec64b0218b551d3348fc54cc03df15aaf46500",
}


def run(*args):
    return subprocess.check_output([str(arg) for arg in args], text=True)


def check_original(bundle):
    if bundle.name != BUNDLE:
        raise ValueError(f"Selecione o bundle {BUNDLE}.")
    for name, expected in STOCK.items():
        path = bundle / MACHOS / name
        if not path.is_file() or path.is_symlink():
            raise ValueError(f"Arquivo original ausente ou inesperado: {name}.")
        if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f"SHA-256 inesperado para {name}. Use o Graphics 0.4.6 de Tahoe original.")
    run("/usr/bin/codesign", "--verify", "--strict", bundle)


def prepare(original, directory, identity):
    bundle = directory / BUNDLE
    bundle.mkdir()
    for source in sorted(original.rglob("*")):
        target = bundle / source.relative_to(original)
        if source.is_symlink():
            raise ValueError(f"Link simbólico inesperado: {source.name}.")
        if source.is_dir():
            target.mkdir()
        elif source.is_file():
            shutil.copyfile(source, target)
            target.chmod(source.stat().st_mode & 0o777)
        else:
            raise ValueError(f"Tipo de arquivo inesperado: {source.name}.")
    binaries = bundle / MACHOS
    patchers = PACKAGE / "XeVP9" / "tools"
    for name, script in ((VA, "desvio.py"), ("P", "tglva_dep.py")):
        staging = directory / name
        print(run(sys.executable, "-I", patchers / script, binaries / name, staging).strip())
        staging.chmod((binaries / name).stat().st_mode & 0o777)
        staging.replace(binaries / name)
    shutil.copy2(PACKAGE / "V9", binaries / "V9")
    for name in ("V9", "P"):
        run("/usr/bin/codesign", "--force", "--sign", identity, binaries / name)
        run("/usr/bin/codesign", "--verify", "--strict", binaries / name)
    run("/usr/bin/codesign", "--force", "--sign", identity, bundle)
    run("/usr/bin/codesign", "--verify", "--strict", bundle)
    commands = run("/usr/bin/otool", "-l", binaries / "P")
    if not any("LC_LOAD_WEAK_DYLIB" in part and "@loader_path/V9" in part
               for part in commands.split("Load command ")):
        raise ValueError("A dependência de V9 não foi encontrada em P.")
    if hashlib.sha256((binaries / "TGLVA").read_bytes()).hexdigest() != STOCK["TGLVA"]:
        raise ValueError("TGLVA mudou durante a preparação.")
    (directory / "G15VP9.conf").write_text("on\n")
    (directory / "G15VP9.modo").write_text("envio\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    destination = parser.add_mutually_exclusive_group(required=True)
    destination.add_argument("--check", action="store_true", help="valida em cópia temporária")
    destination.add_argument("--output", type=Path, help="diretório novo para o bundle assinado")
    parser.add_argument("--identity", help="identidade de assinatura já confiável no macOS alvo")
    parser.add_argument("--original", type=Path, default=Path("/Library/GPUBundles") / BUNDLE)
    args = parser.parse_args()
    if args.output and (not args.identity or args.identity == "-"):
        parser.error("--output exige uma identidade de assinatura explícita. Use --check para validar.")
    if args.output and (args.output.exists() or args.output.is_symlink()):
        parser.error("--output deve ser um caminho que ainda não existe.")
    try:
        check_original(args.original)
        with tempfile.TemporaryDirectory(prefix=".vp9-", dir=args.output.parent if args.output else None) as scratch:
            candidate = Path(scratch) / "Preparado"
            candidate.mkdir()
            prepare(args.original, candidate, args.identity or "-")
            if args.output:
                candidate.rename(args.output)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Preparação interrompida: {error}\n")
    if args.output:
        print("Bundle preparado em", args.output)
    else:
        print("Validação offline concluída.")


if __name__ == "__main__":
    main()
