"""Summarize one manually collected no-submission E7.1 session; not attestation."""
import json
import re
import sys
from pathlib import Path

FEATURES = {'msl2-control': 'mac2', 'msl3': 'metal3',
            'render-msl2': 'mac2', 'render-msl3': 'metal3',
            'msl2-argument-encoder': None, 'msl3-direct-binding': 'argument_buffers_tier2',
            'matrix': None, 'threadgroup': None, 'simd': None, 'atomic': None,
            'archive': None, 'dynamic-library': 'dynamic_libraries', 'heap': None, 'icb': None}
PAYLOADS = {'metal', 'descriptor', 'impostor', 'igdmd', 'adapter', 'igc'}


def nullable_bool(row, key):
    value = row.get(key)
    if value is not None and type(value) is not bool:
        raise ValueError('invalid boolean: ' + key)
    return value


def matches(row, identity):
    if (not isinstance(row, dict) or type(row.get('schema')) is not int or row['schema'] != 1
            or any(row.get(k) != identity[k] for k in ('registry_id', 'os'))):
        raise ValueError('receipt identity mismatch')


def compare_control(control, modern):
    """Identify a differential public API observation, never a root cause."""
    if control['failure_stage'] is not None or control['pipeline'] is False:
        return 'control-not-passed'
    if control['pipeline'] is not True:
        return 'incomplete'
    failure = modern['failure_stage']
    if failure == 'library' and modern['compiled'] is False and modern['pipeline'] is None:
        return 'modern-library-rejected'
    if failure == 'function' and modern['compiled'] is True and modern['pipeline'] is None:
        return 'modern-function-rejected'
    if failure == 'pipeline' and modern['compiled'] is True and modern['pipeline'] is False:
        return 'modern-pipeline-rejected'
    if failure is None and modern['pipeline'] is True:
        return 'both-pipelines-created'
    return 'incomplete'


def summarize(data):
    if not isinstance(data, dict) or type(data.get('schema')) is not int or data['schema'] != 1:
        raise ValueError('invalid session schema')
    identity = data.get('identity')
    if not isinstance(identity, dict):
        raise ValueError('missing session identity')
    patterns = {'registry_id': r'[0-9]{1,20}', 'os': r'.{1,160}',
                'os_build': r'[0-9A-Za-z]{1,32}',
                'kext_uuid': r'[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}'}
    for key, pattern in patterns.items():
        value = identity.get(key)
        if not isinstance(value, str) or not re.fullmatch(pattern, value):
            raise ValueError('invalid identity: ' + key)
    hashes = identity.get('payload_sha256')
    if (not isinstance(hashes, dict) or set(hashes) != PAYLOADS or
            any(not isinstance(v, str) or not re.fullmatch(r'[0-9a-fA-F]{64}', v) for v in hashes.values())):
        raise ValueError('missing or invalid payload hashes')
    inventory = data.get('inventory')
    matches(inventory, identity)
    probes = data.get('probes')
    if not isinstance(probes, list) or len(probes) > len(FEATURES):
        raise ValueError('invalid probe list')
    features = {name: {'advertised': nullable_bool(inventory, key) if key else None,
                       'compiled': None, 'pipeline': None, 'execution': None,
                       'failure_stage': None, 'status': 'not-tested'} for name, key in FEATURES.items()}
    seen = set()
    for row in probes:
        matches(row, identity)
        name = row.get('probe', row.get('mode'))
        if not isinstance(name, str) or name not in features or name in seen:
            raise ValueError('unknown or duplicate probe')
        seen.add(name)
        if row.get('gpu_submission') is not False or row.get('workload_verified') is not None:
            raise ValueError('only no-submission receipts admitted')
        compiled = nullable_bool(row, 'library_compiled')
        pipeline = nullable_bool(row, 'pipeline_created')
        if pipeline is True and compiled is not True:
            raise ValueError('pipeline without compiled library')
        stage = row.get('stage')
        error = row.get('error')
        if stage is not None and (not isinstance(stage, str) or len(stage) > 100):
            raise ValueError('invalid stage')
        if error is not None and (not isinstance(error, str) or not error or not stage):
            raise ValueError('failure without stage')
        status = row.get('evidence', 'observed')
        if not isinstance(status, str) or len(status) > 160:
            raise ValueError('invalid evidence status')
        features[name].update(compiled=compiled, pipeline=pipeline,
                              failure_stage=stage if error else None, status=status)
    controls = {'compute': compare_control(features['msl2-control'], features['msl3']),
                'render': compare_control(features['render-msl2'], features['render-msl3'])}
    return {'schema': 1, 'identity': identity, 'identity_verified': False,
            'features': features, 'controls': controls,
            'metal3_qualified': False, 'gpu_submission': False}


def main():
    if len(sys.argv) != 2:
        raise SystemExit('usage: e7_stage_matrix.py SESSION.json')
    path = Path(sys.argv[1])
    with path.open('rb') as stream:
        raw = stream.read(262145)
    if len(raw) > 262144:
        raise ValueError('receipt exceeds size limit')
    print(json.dumps(summarize(json.loads(raw)), indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
