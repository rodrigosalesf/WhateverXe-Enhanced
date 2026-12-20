#!/bin/bash
set -euo pipefail

if [[ $# != 3 || ! $2 =~ ^0x[[:xdigit:]]+$ || -e $3 ]]; then
    echo "Usage: $0 build-dir 0x-metal-registry-id new-evidence-dir" >&2
    exit 2
fi

build="$(cd "$1" && pwd)"
umask 077
mkdir -- "$3"
evidence="$(cd "$3" && pwd)"
compare="$build/compiler/wex_recipe_compare"
render="$build/render/bin/wex_render_list"
archive="$build/wex_recipe_archive"
path="$evidence/recipes.wexcl"
"$compare" --host | tee "$evidence/compiler-host.txt"
"$compare" "$2" "$build/recipes" | tee "$evidence/compiler-physical.txt"
"$render" "$2" "$build/render/shaders/Ascension.metallib" | tee "$evidence/render-physical.txt"
"$archive" "$2" write "$path" | tee "$evidence/archive-write.txt"
shasum -a 256 "$path" > "$evidence/archive.sha256"
"$archive" "$2" read "$path" | tee "$evidence/archive-read.txt"
"$archive" "$2" miss "$path" | tee "$evidence/archive-miss.txt"
shasum -a 256 -c "$evidence/archive.sha256"
