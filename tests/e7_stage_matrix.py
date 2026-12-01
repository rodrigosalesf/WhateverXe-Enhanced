"""Host-only tests for independent stage receipts."""
import copy
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from e7_stage_matrix import summarize


def fixture():
    identity = {'registry_id': '42', 'os': 'Version 26.7.3', 'os_build': '25G342',
                'kext_uuid': '12345678-1234-1234-1234-123456789abc',
                'payload_sha256': {key: 'a' * 64 for key in
                                   ('metal', 'descriptor', 'impostor', 'igdmd', 'adapter', 'igc')}}
    inventory = {'schema': 1, 'registry_id': '42', 'os': identity['os'], 'metal3': False,
                 'mac2': True, 'argument_buffers_tier2': True, 'dynamic_libraries': False}
    row = {'schema': 1, 'registry_id': '42', 'os': identity['os'], 'probe': 'msl3',
           'gpu_submission': False, 'library_compiled': True, 'pipeline_created': False,
           'stage': 'pipeline', 'error': 'test rejection'}
    return {'schema': 1, 'identity': identity, 'inventory': inventory, 'probes': [row]}


class MatrixTests(unittest.TestCase):
    def test_independent_advertisement_and_pipeline_failure(self):
        result = summarize(fixture())
        row = result['features']['msl3']
        self.assertFalse(row['advertised'])
        self.assertTrue(row['compiled'])
        self.assertFalse(row['pipeline'])
        self.assertEqual(row['failure_stage'], 'pipeline')
        self.assertIsNone(row['execution'])
        self.assertFalse(result['metal3_qualified'])

    def test_missing_and_policy_are_not_failed(self):
        result = summarize(fixture())['features']
        self.assertIsNone(result['dynamic-library']['compiled'])
        self.assertFalse(result['dynamic-library']['advertised'])
        self.assertIsNone(result['dynamic-library']['failure_stage'])
        self.assertIsNone(result['archive']['advertised'])

    def test_success_is_not_execution(self):
        data = fixture()
        data['probes'][0].update(pipeline_created=True, stage='pipeline', error=None)
        result = summarize(data)['features']['msl3']
        self.assertTrue(result['pipeline'])
        self.assertIsNone(result['execution'])
        self.assertIsNone(result['failure_stage'])

    def test_reject_mixed_or_duplicate_receipts(self):
        for update in ({'os': 'other'}, {'registry_id': '43'}, {'probe': 'unknown'},
                       {'gpu_submission': True}, {'gpu_submission': None}, {'workload_verified': True},
                       {'library_compiled': 1}, {'library_compiled': False, 'pipeline_created': True}):
            data = fixture()
            data['probes'][0].update(update)
            with self.assertRaises(ValueError):
                summarize(data)
        data = fixture()
        data['probes'].append(copy.deepcopy(data['probes'][0]))
        with self.assertRaises(ValueError):
            summarize(data)

    def test_identity_is_required(self):
        data = fixture()
        del data['identity']['payload_sha256']['igc']
        with self.assertRaises(ValueError):
            summarize(data)

    def test_error_after_pipeline_keeps_stage(self):
        data = fixture()
        data['probes'][0].update(probe='archive', pipeline_created=True, stage='archive-required-hit')
        row = summarize(data)['features']['archive']
        self.assertTrue(row['pipeline'])
        self.assertEqual(row['failure_stage'], 'archive-required-hit')

    def pair(self, control='render-msl2', modern='render-msl3'):
        data = fixture()
        data['probes'][0].update(probe=modern)
        row = copy.deepcopy(data['probes'][0])
        row.update(probe=control, pipeline_created=True, error=None)
        data['probes'].append(row)
        return data

    def test_render_pipeline_rejection(self):
        result = summarize(self.pair())
        self.assertEqual(result['controls']['render'], 'modern-pipeline-rejected')
        self.assertIsNone(result['features']['render-msl3']['execution'])

    def test_render_library_rejection(self):
        data = self.pair()
        data['probes'][0].update(library_compiled=False, pipeline_created=None, stage='library')
        self.assertEqual(summarize(data)['controls']['render'], 'modern-library-rejected')

    def test_render_function_rejection(self):
        data = self.pair()
        data['probes'][0].update(pipeline_created=None, stage='function')
        self.assertEqual(summarize(data)['controls']['render'], 'modern-function-rejected')

    def test_control_failure_is_not_modern_specific(self):
        data = self.pair()
        data['probes'][1].update(pipeline_created=False, error='control rejected')
        self.assertEqual(summarize(data)['controls']['render'], 'control-not-passed')

    def test_missing_control_and_both_pass(self):
        data = self.pair()
        data['probes'][0].update(pipeline_created=True, error=None)
        self.assertEqual(summarize(data)['controls']['render'], 'both-pipelines-created')
        data['probes'].pop()
        self.assertEqual(summarize(data)['controls']['render'], 'incomplete')

    def test_compute_control_uses_same_rules(self):
        data = self.pair('msl2-control', 'msl3')
        self.assertEqual(summarize(data)['controls']['compute'], 'modern-pipeline-rejected')

    def test_unlocalized_failure_not_classified(self):
        data = self.pair()
        data['probes'][0].update(error=None)
        self.assertEqual(summarize(data)['controls']['render'], 'incomplete')


if __name__ == '__main__':
    unittest.main()
