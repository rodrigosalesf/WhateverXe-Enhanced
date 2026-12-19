#!/usr/bin/env python3
"""Stage a Metal driver experiment for separate signing from the original Tahoe bundle."""

import argparse
import hashlib
import os
from pathlib import Path
import stat
import tempfile

DRIVER = "AppleIntelTGLGraphicsMTLDriver"
STOCK_SHA256 = "7ae02fe7b6df6e708db1d2670589a46ada45cac1b21c20d7750d9412d5c7a3c3"

# Graphics 0.4.6 Tahoe, Git blob 38d489bd. Instruction and dispatch-table
# changes described in WhateverXe #331. Each before window is unique in this
# exact binary. Compare every selected window before applying any replacement.
FIXES = {
    "prefetch": (
        (0x39040, "8664020000c1e80549bb1f00ffffffff00004921dbc1eb0501c381",
         "8664020000c1e80549bb0000ffffffff00004921dbc1eb0501c381"),
    ),
    "sba": (
        (0x37898, "114b6848894b78c783800000000213046948b800000561100198",
         "114b6848894b78c783800000001013046948b800000561100198"),
        (0x37952, "114f6848894f78c787800000000213046948b800000561100198",
         "114f6848894f78c787800000001013046948b800000561100198"),
        (0x38C83, "4180bc24ac000000000f8415020000418b861402000041898424",
         "4180bc24ac00000000660f1f440000418b861402000041898424"),
        (0x38E26, "7470498b8424c8000000488b48488b1566292500895108488b1554292500488911"
         "b90c00000048014848498b8424c8000000488b5048",
         "9090498b8424c8000000488b484848ba0402007aac1c100048891131d248895108"
         "48895110c7411802130469488340481ce93c000000"),
    ),
    "winograd-fp16": (
        (0x597F4, "99feffffd1feffff02ffffff33ffffff64ffffff92ffffffc0ffffff",
         "99feffffd1feffffcafeffffcafeffff64ffffff92ffffffc0ffffff"),
    ),
}


def patch(stock, features):
    if hashlib.sha256(stock).hexdigest() != STOCK_SHA256:
        raise ValueError("O binário não corresponde ao Graphics 0.4.6 original de Tahoe.")
    updates = []
    for feature in dict.fromkeys(features):
        for offset, original, replacement in FIXES[feature]:
            before = bytes.fromhex(original)
            after = bytes.fromhex(replacement)
            if len(before) != len(after) or stock[offset:offset + len(before)] != before or stock.count(before) != 1:
                raise ValueError(f"Janela de instruções incompatível em {offset:#x}.")
            updates.append((offset, after))
    candidate = bytearray(stock)
    for offset, after in updates:
        candidate[offset:offset + len(after)] = after
    return bytes(candidate)


def prepare(original, destination, features):
    if original.name != DRIVER or original.is_symlink() or not original.is_file():
        raise ValueError(f"Selecione o binário original {DRIVER}.")
    payload = patch(original.read_bytes(), features)
    # Publish a finished file atomically without replacing an existing output.
    with tempfile.NamedTemporaryFile(dir=destination.parent, prefix=".acer-metal-") as temporary:
        temporary.write(payload)
        temporary.flush()
        os.fchmod(temporary.fileno(), stat.S_IMODE(original.stat().st_mode) & 0o777)
        os.link(temporary.name, destination)
    return hashlib.sha256(payload).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("output", type=Path, help="novo arquivo para assinatura posterior")
    parser.add_argument("--fix", choices=FIXES, action="append", required=True)
    args = parser.parse_args()
    try:
        digest = prepare(args.original, args.output, args.fix)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Preparação interrompida: {error}\n")
    print(digest, args.output)


if __name__ == "__main__":
    main()
