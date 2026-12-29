"""Check transaction ABI evidence separately from the pinned runtime probes."""

import hashlib
import tempfile
import unittest
from pathlib import Path
from unittest import mock

if __package__:
    from . import check_rocksdb_api as api
else:
    import check_rocksdb_api as api


class TransactionLayout(unittest.TestCase):
    def check_source(self, declaration, *, with_entities=True, db_mode=''):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / 'src/rocksdb_transactions.xl'
            source.parent.mkdir()
            states = ('STARTED', 'AWAITING_PREPARE', 'PREPARED', 'AWAITING_COMMIT',
                      'COMMITTED', 'AWAITING_ROLLBACK', 'ROLLED_BACK', 'LOCKS_STOLEN')
            text = ''.join(f'export const int TXN_{name} = {i}\n' for i, name in enumerate(states))
            if db_mode:
                text += f'func _db{db_mode}Entity()\n'
            if with_entities:
                text += 'func _txnEntity()\n'
            source.write_text(text, encoding='utf-8')
            implementation = root / 'c.cc'
            implementation.write_text('struct rocksdb_transaction_t { Transaction* rep; };\n' + declaration,
                                      encoding='utf-8')
            pinned = hashlib.sha256(implementation.read_bytes()).hexdigest()
            with mock.patch.dict(api._IMPLEMENTATIONS, {'fixture': pinned}):
                return api.check_transaction_metrics(root, 'fixture', implementation)

    def test_read_options(self):
        fields = ('ReadOptions rep; // slice storage\n'
                  'Slice upper_bound; Slice lower_bound; Slice timestamp; Slice iter_start_ts;')
        declaration = 'struct rocksdb_readoptions_t { ' + fields + ' };'
        self.assertTrue(self.check_source(declaration)['checkedReadOptionsLayout'])
        for bad in ('', declaration * 2, declaration.replace('ReadOptions rep', 'ReadOptions *rep'),
                    declaration.replace('Slice timestamp;', ''), declaration.replace('upper_bound', 'lower_bound')):
            with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, 'read options layout'):
                self.check_source(bad)

    def test_database_entity_layouts(self):
        db = 'struct rocksdb_t { DB* rep; };\n'
        write = 'struct rocksdb_writeoptions_t { WriteOptions rep; };'
        read = self.check_source(db + 'struct rocksdb_readoptions_t { ReadOptions rep; Slice upper_bound; '
                                 'Slice lower_bound; Slice timestamp; Slice iter_start_ts; };',
                                 with_entities=False, db_mode='Get')
        self.assertTrue(read['checkedBaseDatabaseLayout'])
        self.assertNotIn('checkedWriteOptionsLayout', read)
        result = self.check_source(db + write, with_entities=False, db_mode='Put')
        self.assertTrue(result['checkedBaseDatabaseLayout'] and result['checkedWriteOptionsLayout'])
        for bad in ('', db * 2, db.replace('*', ''), db.replace('DB*', 'TransactionDB*')):
            with self.subTest(db=bad), self.assertRaisesRegex(ValueError, 'database handle layout'):
                self.check_source(bad + write, with_entities=False, db_mode='Put')
        for bad in ('', write * 2, write.replace(' rep', '* rep'), write.replace('rep;', 'rep; int extra;')):
            with self.subTest(options=bad), self.assertRaisesRegex(ValueError, 'write options layout'):
                self.check_source(db + bad, with_entities=False, db_mode='Put')

    def test_previous_transaction_packages(self):
        self.assertNotIn('checkedReadOptionsLayout', self.check_source('', with_entities=False))


if __name__ == '__main__':
    unittest.main()
