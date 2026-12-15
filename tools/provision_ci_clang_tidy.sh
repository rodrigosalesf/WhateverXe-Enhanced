#!/bin/bash
# Install the official LLVM 18 Sonoma Intel bottle on an ephemeral Tahoe runner.
# Keep Apple's compiler/SDK and all analysis gates unchanged. Never build this
# analysis dependency from source or omit its runtime dependencies.
set -euo pipefail

test "$(uname -m)" = x86_64
[[ "$(sw_vers -productVersion)" == 26.* ]]
test "$(brew --prefix)" = /usr/local
test "$(brew --cellar)" = /usr/local/Cellar
xcrun --find clang
pkgutil --pkg-info com.apple.pkg.CLTools_Executables
export HOMEBREW_NO_AUTO_UPDATE=1
export HOMEBREW_NO_COLOR=1
phase3_report=build/tahoe-environment
mkdir -p "$phase3_report"
brew --version | tee "$phase3_report/homebrew-before.txt"
# The runner's Homebrew 6 lacks the immutable manifest DSL. Use a reviewed
# official release, checking its commit before loading any of its Ruby code.
# This changes only the package manager checkout on this ephemeral runner.
phase3_brew_repository="$(brew --repository)"
test "$phase3_brew_repository" = /usr/local/Homebrew
test -z "$(git -C "$phase3_brew_repository" status --porcelain --untracked-files=no)"
git -C "$phase3_brew_repository" rev-parse HEAD > "$phase3_report/homebrew-before-commit.txt"
git -C "$phase3_brew_repository" fetch --no-tags --depth=1 \
  https://github.com/Homebrew/brew refs/tags/7.0.20:refs/tags/7.0.20
test "$(git -C "$phase3_brew_repository" rev-parse 'refs/tags/7.0.20^{commit}')" = 80d61bb6f2b3fcd63005e14c4bd5752ca7a81cf1
git -C "$phase3_brew_repository" switch --detach 80d61bb6f2b3fcd63005e14c4bd5752ca7a81cf1
test "$(git -C "$phase3_brew_repository" rev-parse HEAD)" = 80d61bb6f2b3fcd63005e14c4bd5752ca7a81cf1
git -C "$phase3_brew_repository" rev-parse HEAD > "$phase3_report/homebrew-pinned-commit.txt"
brew --version | tee "$phase3_report/homebrew-version.txt"
brew config > "$phase3_report/homebrew-config.txt"

# Freeze the real core dependency graph as well as LLVM's formula. Mutable core
# metadata can retain a transitive build-only CMake dependency after dropping an
# Intel bottle: Homebrew then regards the runner's CMake 4.4.3 as outdated and
# compiles 4.5.1 from source. This official snapshot keeps the complete dependency
# declarations and has native Intel bottles for the runner's installed versions.
phase3_core_repository="$phase3_brew_repository/Library/Taps/homebrew/homebrew-core"
phase3_core_commit=57c97573ab315ee1d8eea646f47e3258d06d613c
if [[ -e "$phase3_core_repository" ]]; then
  test -d "$phase3_core_repository/.git"
  test -z "$(git -C "$phase3_core_repository" status --porcelain)"
  phase3_core_origin="$(git -C "$phase3_core_repository" remote get-url origin)"
  [[ "$phase3_core_origin" == https://github.com/Homebrew/homebrew-core ||
     "$phase3_core_origin" == https://github.com/Homebrew/homebrew-core.git ]]
  git -C "$phase3_core_repository" rev-parse HEAD > "$phase3_report/homebrew-core-before-commit.txt"
else
  mkdir -p "$phase3_core_repository"
  git -C "$phase3_core_repository" init --quiet
  git -C "$phase3_core_repository" remote add origin https://github.com/Homebrew/homebrew-core.git
fi
git -C "$phase3_core_repository" fetch --no-tags --depth=1 \
  https://github.com/Homebrew/homebrew-core.git "$phase3_core_commit"
test "$(git -C "$phase3_core_repository" rev-parse FETCH_HEAD)" = "$phase3_core_commit"
git -C "$phase3_core_repository" switch --detach "$phase3_core_commit"
test "$(git -C "$phase3_core_repository" rev-parse HEAD)" = "$phase3_core_commit"
test "$(git -C "$phase3_core_repository" rev-parse 'HEAD^{tree}')" = 8d70a26749b338d4ff48a9c102bc3f3da240b444
test -z "$(git -C "$phase3_core_repository" status --porcelain)"
export HOMEBREW_NO_INSTALL_FROM_API=1

# Select the verified checkout rather than mutable API formulae. Pin only the
# CMake bottle index; the source and every dependency declaration stay intact.
python3 - "$phase3_core_repository" "$phase3_report" <<'PY'
from pathlib import Path
import hashlib
import json
import sys

root = Path(sys.argv[1])
expected = {
    "Formula/c/cmake.rb": "55fab0cd335d245c13704744585837a4e593aad16335097fc554df712e2dba1b",
    "Formula/l/lz4.rb": "befc4a1ead0d44e71245e1e90efcf232ff53a144016daa7ae3af316fffd604c6",
    "Formula/x/xz.rb": "4695e50a53c739d3dc09d219d290cf19dbd04f15a14d38410f49564996feab26",
    "Formula/z/zstd.rb": "93047c68a5e0f08235821b5a0276b72ea8f25509dcc804b3d59f18a4f2c08298",
}
for name, checksum in expected.items():
    if hashlib.sha256((root / name).read_bytes()).hexdigest() != checksum:
        raise SystemExit(f"Unexpected core formula: {name}")
path = root / "Formula/c/cmake.rb"
original = path.read_bytes()
needle = b"  bottle do\n"
if original.count(needle) != 1:
    raise SystemExit("Unexpected CMake bottle block")
updated = original.replace(needle, needle + (
    b'    manifest_sha256 "4a38bd590160b46b6ddacff9724a7f43bd75445a9c29888c0e190dbca7ee90a3"\n'
))
derived = hashlib.sha256(updated).hexdigest()
if derived != "83113be54a98249462268b5df1c8700999f9504905348832650cac3fbcd86504":
    raise SystemExit("Unexpected derived CMake formula")
path.write_bytes(updated)
receipt = {
    "core_commit": "57c97573ab315ee1d8eea646f47e3258d06d613c",
    "core_tree": "8d70a26749b338d4ff48a9c102bc3f3da240b444",
    "formula_source": "verified_git_checkout",
    "upstream_sha256": expected,
    "cmake_derived_sha256": derived,
    "cmake_change": "immutable_bottle_manifest_only",
    "cmake_manifest_sha256": "4a38bd590160b46b6ddacff9724a7f43bd75445a9c29888c0e190dbca7ee90a3",
}
(Path(sys.argv[2]) / "homebrew-core-snapshot.json").write_text(
    json.dumps(receipt, indent=2) + "\n",
)
PY

# A conflicting/partial installation needs inspection, not an implicit migration.
test ! -e /usr/local/Cellar/llvm@18
brew tap-new --no-git phase3/llvm18-ci
phase3_tap_dir="$(brew --repository phase3/llvm18-ci)"
phase3_formula="$phase3_tap_dir/Formula/llvm@18.rb"
mkdir -p "$phase3_tap_dir/Formula"
curl --fail --location --proto '=https' --proto-redir '=https' --tlsv1.2 \
  --retry 2 --connect-timeout 15 --max-time 120 \
  'https://raw.githubusercontent.com/Homebrew/homebrew-core/39e6f3e2d16ab4947c2ff6018576d342e078dc1d/Formula/l/llvm@18.rb' \
  --output "$phase3_formula"

# Preserve the complete upstream formula and its dependency declarations. Add
# only the official registry and immutable OCI index that carries its bottle tab.
python3 - "$phase3_formula" <<'PY'
from pathlib import Path
import hashlib
import sys

path = Path(sys.argv[1])
original = path.read_bytes()
if hashlib.sha256(original).hexdigest() != "6bc9b53f3d10235fc6ef8fa4a5a341321f432c86f030fb9ea2be85c7db10f592":
    raise SystemExit("Unexpected historical formula")
needle = b"  bottle do\n"
if original.count(needle) != 1:
    raise SystemExit("Unexpected bottle block")
updated = original.replace(needle, needle + (
    b'    root_url "https://ghcr.io/v2/homebrew/core"\n'
    b'    manifest_sha256 "3897d136a4d5465a5dad2f39cc7fc4f5151955e5b6acfd2999887c713d7acd7c"\n'
))
if hashlib.sha256(updated).hexdigest() != "6c714f96deca2c63341fcfab77d8d7000d4563f340f91d1a8a76f64f57e93ce6":
    raise SystemExit("Unexpected derived formula")
path.write_bytes(updated)
PY

# Homebrew grants trust to a formula name, not its content hash. Authorize only
# this reviewed formula; the separate pinned SHA256 checks establish integrity.
phase3_formula_ref=phase3/llvm18-ci/llvm@18
brew trust --formula "$phase3_formula_ref"
python3 - "$phase3_formula_ref" "$phase3_report" <<'PY'
from pathlib import Path
import json
import subprocess
import sys

formula = sys.argv[1]
trusted = json.loads(subprocess.check_output(
    ["brew", "trust", "--formula", "--json=v1"], text=True,
))
if not isinstance(trusted, list) or not all(isinstance(name, str) for name in trusted):
    raise SystemExit("Unexpected Homebrew formula-trust JSON schema")
if formula not in trusted:
    raise SystemExit("Reviewed formula trust was not registered")
receipt = {
    "formula": formula,
    "trusted": True,
    "trust_scope": "formula_name",
    "trust_binds_content_hash": False,
}
(Path(sys.argv[2]) / "llvm18-formula-trust.json").write_text(
    json.dumps(receipt, indent=2) + "\n",
)
PY

# Use Homebrew's native OS/architecture selection and manifest verification.
# The three real runtime dependencies must already satisfy the bottle minima;
# an unexpected graph or unsupported Homebrew API is an explicit failure.
brew ruby -e '
require "formula"
require "formulary"
f = Formulary.factory("phase3/llvm18-ci/llvm@18")
native = Utils::Bottles.tag
b = f.bottle_for_tag(native)
abort "Expected native Tahoe Intel" unless native.system == :tahoe && native.standardized_arch == :x86_64
abort "Expected Sonoma Intel bottle" unless b && b.tag.to_sym == :sonoma
abort "Unexpected bottle rebuild" unless f.bottle_specification.rebuild == 2
abort "Unexpected bottle checksum" unless b.resource.checksum.hexdigest == "56bb12c01aa3f619f88d4f06220fa2ddd6e7d4dcc87860e3f3087ec211e1bf41"
abort "Unpinned manifest" unless f.bottle_specification.manifest_sha256 == "3897d136a4d5465a5dad2f39cc7fc4f5151955e5b6acfd2999887c713d7acd7c"
b.fetch_tab
runtime = b.tab_attributes.fetch("runtime_dependencies").to_h { |d| [d.fetch("full_name"), [d.fetch("version"), d.fetch("revision")]] }
abort "Unexpected runtime metadata" unless runtime == {"lz4" => ["1.10.0", 0], "xz" => ["5.8.2", 0], "zstd" => ["1.5.7", 1]}
{"lz4" => [1, 10, 0, 0], "xz" => [5, 8, 2, 0], "zstd" => [1, 5, 7, 1]}.each do |name, minimum|
  installed = Formulary.factory(name).opt_prefix.realpath.basename.to_s
  m = /\A(\d+)\.(\d+)\.(\d+)(?:_(\d+))?\z/.match(installed)
  abort "Unrecognized active version for #{name}" unless m
  version = [m[1].to_i, m[2].to_i, m[3].to_i, m[4].to_i]
  abort "Missing minimum runtime version for #{name}" unless (version <=> minimum) >= 0
  puts "runtime #{name}=#{installed} satisfies bottle minimum"
end
puts "native=#{native} selected=#{b.tag} rebuild=2 manifest=verified"
' | tee "$phase3_report/llvm18-preflight.txt"

brew fetch --bottle-tag=sonoma "$phase3_formula_ref"
phase3_bottle="$(brew --cache --bottle-tag=sonoma "$phase3_formula_ref")"
test -f "$phase3_bottle"
printf '%s  %s\n' \
  56bb12c01aa3f619f88d4f06220fa2ddd6e7d4dcc87860e3f3087ec211e1bf41 \
  "$phase3_bottle" | shasum -a 256 --check
test "$(stat -f %z "$phase3_bottle")" = 435105971
# Homebrew 7.0.20 dry-run/ask computes dependencies before initializing bottle
# minima. Resolve the read-only plan in the installer's real metadata order;
# never omit dependencies or accept an empty/unverified manifest as a plan.
phase3_check_llvm_plan() {
  brew ruby -e '
require "formula"
require "formulary"
require "formula_installer"
require "json"
f = Formulary.factory("phase3/llvm18-ci/llvm@18")
abort "Unexpected formula/version" unless f.full_name == "phase3/llvm18-ci/llvm@18" && f.pkg_version.to_s == "18.1.8"
abort "Unexpected existing LLVM keg" if f.any_installed_keg
i = FormulaInstaller.new(f, force_bottle: true)
abort "Installer cannot pour the pinned bottle" unless i.pour_bottle?
b = i.selected_bottle
abort "Unexpected installer bottle" unless b && b.tag.to_sym == :sonoma && f.bottle_specification.rebuild == 2
abort "Unexpected installer checksum" unless b.resource.checksum.hexdigest == "56bb12c01aa3f619f88d4f06220fa2ddd6e7d4dcc87860e3f3087ec211e1bf41"
abort "Unexpected installer manifest" unless f.bottle_specification.manifest_sha256 == "3897d136a4d5465a5dad2f39cc7fc4f5151955e5b6acfd2999887c713d7acd7c"
i.fetch_bottle_tab
i.determine_bottle_tab_attributes
runtime = i.bottle_tab_runtime_dependencies.transform_values { |d| [d.fetch("version"), d.fetch("revision")] }
abort "Installer did not load the pinned runtime minima" unless runtime == {"lz4" => ["1.10.0", 0], "xz" => ["5.8.2", 0], "zstd" => ["1.5.7", 1]}
dependencies = i.compute_dependencies
dependents = f.runtime_installed_formula_dependents
receipt = {formula: f.full_name, version: f.pkg_version.to_s, bottle_tag: b.tag.to_s,
  metadata_order: "fetch_bottle_tab,determine_bottle_tab_attributes,compute_dependencies",
  runtime_minima: runtime, additional_dependency_actions: dependencies.map(&:name),
  installed_dependents: dependents.map(&:full_name), force_bottle: i.force_bottle?}
File.write("build/tahoe-environment/llvm18-install-plan.json", JSON.pretty_generate(receipt) + "\n")
abort "Unexpected installed LLVM dependents" unless dependents.empty?
if !dependencies.empty?
  warn "Additional dependency actions: #{dependencies.map(&:name).join(", ")}"
  # New core metadata dropped Intel bottles for preinstalled dependencies.
  # Homebrew can request their transitive build-only CMake even for this pour.
  exit 42 if dependencies.map(&:name) == ["cmake"]
  abort "Unexpected additional dependency actions"
end
puts "Verified native installer plan: only llvm@18 18.1.8; zero dependency/dependent actions"
' | tee "$phase3_report/llvm18-install-plan.txt"
}

phase3_status=0
phase3_check_llvm_plan || phase3_status=$?
if [[ "$phase3_status" -eq 42 ]]; then
  cp "$phase3_report/llvm18-install-plan.json" "$phase3_report/llvm18-install-plan-initial.json"
  # Provision the one confirmed build tool only from its official native bottle.
  # Reject source builds or additional dependency actions before changing it.
  brew ruby -e '
require "formula"
require "formulary"
require "formula_installer"
require "json"
f = Formulary.factory("cmake")
abort "Unexpected CMake formula/version" unless f.full_name == "cmake" && f.pkg_version.to_s == "4.4.3"
i = FormulaInstaller.new(f, force_bottle: true)
abort "Installer cannot pour pinned CMake" unless i.pour_bottle?
b = i.selected_bottle
abort "Unexpected CMake bottle" unless b && b.tag.to_sym == :tahoe && f.bottle_specification.rebuild == 0
abort "Unexpected CMake checksum" unless b.resource.checksum.hexdigest == "9e321dc7e2f284ece5f048949ad98caeabc9c5fd853c90a1d2c930a33e0bf44e"
abort "Unpinned CMake manifest" unless f.bottle_specification.manifest_sha256 == "4a38bd590160b46b6ddacff9724a7f43bd75445a9c29888c0e190dbca7ee90a3"
i.fetch_bottle_tab
i.determine_bottle_tab_attributes
abort "Unexpected CMake runtime dependencies" unless i.bottle_tab_runtime_dependencies.empty?
abort "Unexpected CMake dependency actions" unless i.compute_dependencies.empty?
abort "Unexpected CMake dependents" unless f.runtime_installed_formula_dependents.empty?
receipt = {formula: f.full_name, version: f.pkg_version.to_s, bottle_tag: b.tag.to_s,
  manifest_sha256: f.bottle_specification.manifest_sha256,
  additional_dependency_actions: [], installed_dependents: [], force_bottle: i.force_bottle?}
File.write("build/tahoe-environment/cmake-install-plan.json", JSON.pretty_generate(receipt) + "\n")
puts "Verified native installer plan: only cmake 4.4.3; zero dependency/dependent actions"
' | tee "$phase3_report/cmake-install-plan.txt"
  brew fetch --bottle-tag=tahoe cmake
  phase3_cmake_bottle="$(brew --cache --bottle-tag=tahoe cmake)"
  test -f "$phase3_cmake_bottle"
  printf '%s  %s\n' \
    9e321dc7e2f284ece5f048949ad98caeabc9c5fd853c90a1d2c930a33e0bf44e \
    "$phase3_cmake_bottle" | shasum -a 256 --check
  test "$(stat -f %z "$phase3_cmake_bottle")" = 21022442
  brew install --no-ask --force-bottle cmake 2>&1 | tee "$phase3_report/cmake-install.txt"
  brew linkage --test cmake
  phase3_cmake_prefix="$(brew --prefix cmake)"
  "$phase3_cmake_prefix/bin/cmake" --version | tee "$phase3_report/cmake-version.txt"
  python3 - "$phase3_cmake_prefix" "$phase3_report" <<'PY'
from pathlib import Path
import json
import re
import sys

prefix = Path(sys.argv[1]).resolve(strict=True)
report = Path(sys.argv[2])
receipt = json.loads((prefix / "INSTALL_RECEIPT.json").read_text())
if prefix != Path("/usr/local/Cellar/cmake/4.4.3") or not receipt.get("poured_from_bottle"):
    raise SystemExit("Unexpected installed CMake keg/provenance")
if not re.search(r"\bcmake version 4\.4\.3\b", (report / "cmake-version.txt").read_text()):
    raise SystemExit("Unexpected CMake version")
(report / "cmake-install-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
PY
  phase3_check_llvm_plan
elif [[ "$phase3_status" -ne 0 ]]; then
  exit "$phase3_status"
fi

# Avoid the pre-prelude prompt path caching a graph without bottle minima.
# The normal installer still performs its complete dependency and sanity checks.
brew install --no-ask --force-bottle "$phase3_formula_ref" 2>&1 | tee "$phase3_report/llvm18-install.txt"
brew linkage --test "$phase3_formula_ref"
phase3_prefix="$(brew --prefix "$phase3_formula_ref")"
test "$phase3_prefix" = "$(brew --prefix llvm@18)"
test -x "$phase3_prefix/bin/clang-tidy"
"$phase3_prefix/bin/clang-tidy" --version | tee "$phase3_report/clang-tidy-version.txt"
python3 - "$phase3_prefix" "$phase3_report" <<'PY'
from pathlib import Path
import json
import re
import sys

prefix = Path(sys.argv[1]).resolve(strict=True)
report = Path(sys.argv[2])
receipt = json.loads((prefix / "INSTALL_RECEIPT.json").read_text())
if prefix != Path("/usr/local/Cellar/llvm@18/18.1.8") or not receipt.get("poured_from_bottle"):
    raise SystemExit("Unexpected installed keg/provenance")
if not re.search(r"\bLLVM version 18\.1\.8\b", (report / "clang-tidy-version.txt").read_text()):
    raise SystemExit("Unexpected clang-tidy version")
(report / "llvm18-install-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
PY
