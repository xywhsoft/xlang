"""Guard benchmark results against wrong edits and mixed first/repeat samples."""
from copy import deepcopy
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from benchmark_lsp_rename import fixture, summarize, verify_edit


class RenameBenchmarkTests(unittest.TestCase):
    def test_first_and_repeat_are_distinct(self):
        rows = [dict(label='baseline', ms=[200, 100, 50]), dict(label='candidate', ms=[210, 90, 30]),
                dict(label='candidate', ms=[210, 90, 30]), dict(label='baseline', ms=[200, 100, 50])]
        stats = summarize(rows)
        self.assertEqual(stats['first']['reductionPercent'], -5)
        self.assertEqual(stats['repeat']['reductionPercent'], 20)
        self.assertEqual(stats['all']['reductionPercent'], 10)
        self.assertEqual(stats['all']['candidate'], dict(samples=6, p50=90, p95=210))

    def test_edits_identify_the_exact_source_and_declaration(self):
        with TemporaryDirectory() as tmp:
            for style in ('module', 'explicit'):
                paths, _, _ = fixture(Path(tmp).resolve()/style, 3, style == 'explicit')
                edits = []
                for i, version, line, col in [(0, 7, 3, 15), (1, None, 0, 12)]:
                    target = paths[i].read_text(encoding='utf-8').splitlines()[line]
                    self.assertEqual(target[col:col+7], 'compute')
                    span = dict(start=dict(line=line, character=col), end=dict(line=line, character=col+7))
                    edits.append(dict(textDocument=dict(uri=paths[i].as_uri(), version=version),
                                      edits=[dict(newText='新值😀', range=span)]))
                verify_edit(dict(documentChanges=edits), paths)
                bad_version, bad_range = deepcopy(edits), deepcopy(edits)
                bad_version[0]['textDocument']['version'] = 6
                bad_range[1]['edits'][0]['range']['end']['character'] += 1
                for wrong in (edits[:1], [edits[0]]*2, bad_version, bad_range):
                    with self.assertRaises(ValueError):
                        verify_edit(dict(documentChanges=wrong), paths)


if __name__ == '__main__':
    unittest.main()
