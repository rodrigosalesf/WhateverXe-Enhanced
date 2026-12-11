#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
# Compile unsigned x86_64 SDK artifacts. This never installs or activates a dext.
set -euo pipefail

configuration="${1:-Debug}"
case "$configuration" in Debug|Release) ;; *)
    echo "usage: build_darwin.sh <Debug|Release> [output-directory]" >&2; exit 2;;
esac
if [[ "$(uname -s)" != Darwin ]]; then
    echo "DriverKit compilation requires macOS with Xcode and the DriverKit SDK." >&2
    exit 2
fi
source_root="$(cd "$(dirname "$0")/.." && pwd)"
output_root="${2:-$source_root/build/darwin-$configuration}"
mkdir -p "$output_root"
output_root="$(cd "$output_root" && pwd)"
mkdir -p "$output_root/logs" "$output_root/sdk-only"

xcodebuild -version > "$output_root/logs/xcode-version.txt"
xcodebuild -showsdks > "$output_root/logs/sdks.txt"
xcrun --sdk driverkit --show-sdk-path > "$output_root/logs/driverkit-sdk-path.txt"
xcrun --sdk driverkit --show-sdk-version > "$output_root/logs/driverkit-sdk-version.txt"
xcrun --sdk macosx --show-sdk-version > "$output_root/logs/macos-sdk-version.txt"
python3 - "$output_root" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1])/'logs'
versions={name:(p/f'{name}-sdk-version.txt').read_text().strip() for name in ('driverkit','macos')}
if int(versions['driverkit'].split('.')[0]) < 25 or int(versions['macos'].split('.')[0]) < 26:
    raise SystemExit('This target requires DriverKit SDK >=25 and macOS SDK >=26; installed: '+str(versions))
PY

build_scheme() {
    local scheme="$1"
    local action="$2"
    # Keep one harmless setting for compatibility with macOS bash 3.2 and
    # nounset, which treats expansion of an empty array as an unset variable.
    local analyzer_options=('CLANG_ANALYZER_OUTPUT=plist')
    if [[ "$action" == analyze ]]; then
        # -Werror alone does not promote Clang Static Analyzer findings.
        # Xcode forwards CLANG_ANALYZER_OTHER_FLAGS to cc1 itself; do not
        # nest -Xanalyzer here. Ordinary compilation receives neither flag.
        analyzer_options=(
            'CLANG_ANALYZER_OUTPUT=plist'
            'CLANG_ANALYZER_OTHER_FLAGS=$(inherited) -analyzer-werror'
        )
    fi
    xcodebuild -project "$source_root/IntelMediaBridge.xcodeproj" \
        -scheme "$scheme" -configuration "$configuration" \
        -destination "generic/platform=macOS" \
        -derivedDataPath "$output_root/DerivedData" \
        ARCHS=x86_64 ONLY_ACTIVE_ARCH=NO \
        CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY= \
        "${analyzer_options[@]}" "$action" 2>&1 | tee "$output_root/logs/$scheme-$action.log"
    if [[ "$action" == analyze ]]; then
        # Require observed analyzer invocations with the findings gate; a build
        # which silently ignores an analyzer-specific setting must fail here.
        python3 - "$output_root/logs/$scheme-$action.log" <<'PY'
from pathlib import Path
import sys
lines=Path(sys.argv[1]).read_text().splitlines()
invocations=[line for line in lines if ' --analyze ' in line]
if not invocations or any('-analyzer-werror' not in line for line in invocations):
    raise SystemExit('Static analyzer invocations/findings gate not observed')
print('Observed gated analyzer invocations:',len(invocations))
PY
    fi
}

build_scheme IntelMediaBridgeHost build
build_scheme IntelMediaBridgeClient build
if [[ "$configuration" == Debug ]]; then
    build_scheme IntelMediaBridgeHost analyze
    build_scheme IntelMediaBridgeClient analyze
fi

products="$output_root/DerivedData/Build/Products/$configuration"
for application in IntelMediaBridgeHost.app IntelMediaBridgeClient.app; do
    test -d "$products/$application"
    ditto "$products/$application" "$output_root/sdk-only/$application"
done

python3 - "$source_root" "$output_root" "$configuration" <<'PY'
from pathlib import Path
import datetime,hashlib,json,plistlib,subprocess,sys
source,out,configuration=Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[3]
host=out/'sdk-only/IntelMediaBridgeHost.app'
driver=host/'Contents/Library/SystemExtensions/org.whateverxe.IntelMediaBridge.driver.dext'
client=out/'sdk-only/IntelMediaBridgeClient.app'
records=[]
for bundle,identifier in [(host,'org.whateverxe.IntelMediaBridge'),(driver,'org.whateverxe.IntelMediaBridge.driver'),(client,'org.whateverxe.IntelMediaBridge.client')]:
    info=bundle/'Contents/Info.plist'
    if info.is_file():
        executable_root=bundle/'Contents/MacOS'
    else:
        info=bundle/'Info.plist';executable_root=bundle
    with info.open('rb') as stream: data=plistlib.load(stream)
    if data['CFBundleIdentifier'] != identifier:
        raise SystemExit(f'Unexpected bundle identifier in {bundle}')
    executable=executable_root/data['CFBundleExecutable']
    architectures=subprocess.check_output(['lipo','-archs',str(executable)],text=True).strip().split()
    if architectures != ['x86_64']:
        raise SystemExit(f'Unexpected architecture in {executable}: {architectures}')
    records.append({'bundle':str(bundle.relative_to(out)), 'executable':str(executable.relative_to(out)),
                    'bundle_identifier':identifier,'architectures':architectures,
                    'sha256':hashlib.sha256(executable.read_bytes()).hexdigest()})
try:
    commit=subprocess.check_output(['git','-C',str(source),'rev-parse','HEAD'],text=True).strip()
    dirty=bool(subprocess.check_output(['git','-C',str(source),'status','--porcelain',
                                       '--untracked-files=normal','--','.'],text=True).strip())
except subprocess.CalledProcessError:
    commit=None
    dirty=None
manifest={'schema':1,'configuration':configuration,'source_commit':commit,'source_tree_dirty':dirty,
    'built_at_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
    'qualification':'sdk-only-not-installed-native-cooperative-path-unqualified',
    'ihd_submission_backend':'unavailable','native_backend':'NativeVideoToolbox-conditional-runtime-support',
    'code_signing':'disabled','physically_validated':False,'decoded_frames_observed':None,
    'macos_deployment_target':'26.0','driverkit_deployment_target':'25.0',
    'xcode':(out/'logs/xcode-version.txt').read_text().strip(),
    'driverkit_sdk':(out/'logs/driverkit-sdk-version.txt').read_text().strip(),
    'macos_sdk':(out/'logs/macos-sdk-version.txt').read_text().strip(),
    'static_analysis_executed':configuration=='Debug',
    'static_analysis_findings_gate':'clang-analyzer-werror' if configuration=='Debug' else None,
    'products':records}
(out/'sdk-only/build-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
files=sorted((out/'sdk-only').rglob('*'))
with (out/'SHA256SUMS.txt').open('w') as sums:
    for file in files:
        if file.is_file():
            sums.write(hashlib.sha256(file.read_bytes()).hexdigest()+'  '+str(file.relative_to(out))+'\n')
print(json.dumps({'configuration':configuration,'compiled_products':len(records),
    'qualification':manifest['qualification'],'physical_execution':False}))
PY
