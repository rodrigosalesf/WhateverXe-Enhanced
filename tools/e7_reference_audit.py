#!/usr/bin/env python3
"""Compare pinned donor binaries without loading them; output JSON, not binaries."""
import hashlib
import json
import re
import sys
from pathlib import Path
from e7_abi_audit import MAX_SIZE, inspect_macho, compare
from e7_macho_sections import section_fingerprints, compare_sections
from e7_adapter_inventory import inventory, compare_inventory

# All identities independently retrieved from the same upstream commit.
PIN = 'a558c561e06b2f78d675d16dd8f4303bf1c33fad'
BUNDLE = 'Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS'
FILES = {
    'sequoia-metal': (f'payloads/Sequoia/{BUNDLE}/AppleIntelTGLGraphicsMTLDriver', '28f3d63d72b61659b2ba9f836db7feac6f8aba2f'),
    'tahoe-metal': (f'payloads/Tahoe/{BUNDLE}/AppleIntelTGLGraphicsMTLDriver', '1e5fb3b8a38dd1c32ddc1a0e4b66abaa65ff60bb'),
    'sequoia-impostor': (f'payloads/Sequoia/{BUNDLE}/impostor.dylib', '262dcbd35367658291649749fb5db51d433e08b7'),
    'tahoe-impostor': (f'payloads/Tahoe/{BUNDLE}/impostor.dylib', '15bea1f88eaa2d7360b29918d37962c337d8da78'),
    'sequoia-descriptor': (f'payloads/Sequoia/{BUNDLE}/descriptor.dylib', '45bec47aba424711f8fd504a3785cae031f12c7a'),
    'tahoe-descriptor': (f'payloads/Tahoe/{BUNDLE}/descriptor.dylib', '84701ae21a5a713c5b43c35f49f02e706d811eed'),
    'compiler-adapter': ('payloads/Common/Library/GPUBundles/XeCompilerAdapter.bundle/Contents/MacOS/adapter.dylib', '265c577f3665871ae5c5793e865a5aa96561b9ef'),
    'sequoia-igdmd': (f'payloads/Sequoia/{BUNDLE}/libigdmd.dylib', '0e4a96ec094d4025880f1978b632d438f1c0cdc8'),
    'tahoe-igdmd': (f'payloads/Tahoe/{BUNDLE}/libigdmd.dylib', 'f85ec0aaf7776567f560bd138a23998d2e4d9bb3'),
    'sequoia-igc': ('payloads/Sequoia/Library/GPUBundles/XeCompilerAdapter.bundle/Contents/MacOS/libigc-tgl.dylib', '94e1807b05f592990f2ef93fa32f6d7c738ccbd8'),
    'tahoe-igc': ('payloads/Tahoe/Library/GPUBundles/XeCompilerAdapter.bundle/Contents/MacOS/libigc-tgl.dylib', '94e1807b05f592990f2ef93fa32f6d7c738ccbd8'),
}
TOKENS = (
    'newBinaryArchiveWithDescriptor:error:', 'supportsBinaryArchives',
    'newDynamicLibrary:error:', 'newDynamicLibraryWithURL:error:',
    'supportsDynamicLibraries', 'supportsRenderDynamicLibraries',
    'supportsCMPIndirectCommandBuffers', 'supportsMeshShaders',
    'MTLCompilerBuildRequestWithSerializedBitcode', 'MTLCompilerBuildRequestWithOptions',
    'MTLIGAccelDevice', 'MTLRenderPipelineDescriptorPrivate',
    'MTLComputePipelineDescriptorPrivate', 'descriptor.dylib', 'libigdmd.dylib',
    'libigc-tgl.dylib', 'WriteBitcodeToFile', 'parseIRFile',
    'LLVMContextCreate', 'LLVMParseBitcodeInContext2', 'LLVMWriteBitcodeToMemoryBuffer',
    'LLVMDisposeMemoryBuffer', 'LLVMGetBufferStart', 'LLVMGetBufferSize',
    'AIRCompiler', 'GPUCompiler', 'MTLCompilerBuildRequest',
)
PATTERN = re.compile(r'archive|dynamic.?librar|compilerbuildrequest|bitcode|llvm|descriptor|indirectcommand|meshshader', re.I)


def git_blob(data):
    header = f'blob {len(data)}\0'.encode('ascii')
    return hashlib.sha1(header + data, usedforsecurity=False).hexdigest()


def receipt(data, expected):
    if len(data) > MAX_SIZE or git_blob(data) != expected:
        raise ValueError('pinned binary mismatch or oversized input')
    result = inspect_macho(data)
    result['section_fingerprints'] = section_fingerprints(data)
    # Literal observations, not an assertion that a selector is implemented.
    result['literal_tokens_present'] = [token for token in TOKENS if token.encode() + b'\0' in data]
    result['targeted_external_defined'] = [s for s in result['external_defined'] if PATTERN.search(s)]
    result['targeted_external_undefined'] = [s for s in result['external_undefined'] if PATTERN.search(s)]
    result['git_blob'] = expected
    return result


def bounded_read(path):
    if not path.is_file():
        raise ValueError('expected regular binary file')
    with path.open('rb') as handle:
        data = handle.read(MAX_SIZE + 1)
    if len(data) > MAX_SIZE:
        raise ValueError('oversized binary')
    return data


def summarize(result):
    compact = {k: v for k, v in result.items() if k not in ('external_defined', 'external_undefined')}
    # Keep the complete evidence in JSON; bound the console for the large IGC library.
    for key in ('targeted_external_defined', 'targeted_external_undefined'):
        compact[key + '_count'] = len(compact[key])
        compact[key] = compact[key][:32]
    return compact


def main():
    if len(sys.argv) != 3:
        raise SystemExit('usage: e7_reference_audit.py INPUT_DIRECTORY OUTPUT_JSON')
    root = Path(sys.argv[1])
    output = Path(sys.argv[2])
    images = {}
    for name, (path, expected) in FILES.items():
        data = bounded_read(root / name)
        images[name] = receipt(data, expected)
        images[name]['upstream_path'] = path
        if name in ('sequoia-impostor', 'tahoe-impostor', 'compiler-adapter'):
            images[name]['adapter_literals'] = inventory(data)
    comparisons = {}
    for kind in ('metal', 'impostor', 'descriptor', 'igdmd', 'igc'):
        comparisons[kind] = compare(images['sequoia-'+kind], images['tahoe-'+kind])
        comparisons[kind]['section_bytes_equal'] = compare_sections(
            images['sequoia-'+kind]['section_fingerprints'], images['tahoe-'+kind]['section_fingerprints'])
    comparisons['impostor']['adapter_literal_differences'] = compare_inventory(
        images['sequoia-impostor']['adapter_literals'], images['tahoe-impostor']['adapter_literals'])
    report = {'schema': 1, 'upstream_commit': PIN, 'images': images,
              'comparisons': comparisons, 'runtime_executed': False,
              'supported_intel_reference_verified': False,
              'metal3_qualified': False,
              'limits': 'Literal tokens and symbol observations are not implemented methods, ABI compatibility or GPU execution.'}
    output.write_text(json.dumps(report, indent=2, sort_keys=True)+'\n', encoding='utf-8')
    # Preserve full symbol lists only in report, keep logs focused on relevant evidence.
    print(json.dumps({**{k:v for k,v in report.items() if k not in ('images','comparisons')},
                      'images': {k:summarize(v) for k,v in images.items()},
                      'section_comparisons': {k:v['section_bytes_equal'] for k,v in comparisons.items()},
                      'whole_file_equal': {k:v['same_sha256'] for k,v in comparisons.items()},
                      'impostor_literal_differences': comparisons['impostor']['adapter_literal_differences']}, indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
