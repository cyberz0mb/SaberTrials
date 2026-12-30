import hashlib
import json
from pathlib import Path
import runpy
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
install = runpy.run_path(str(TOOLS / 'Install-Handedness.py'))['install_transaction']
staff = runpy.run_path(str(TOOLS / 'Install-Staff.py'))['transaction']
rotate = runpy.run_path(str(TOOLS / 'rolling_backup.py'))['retain_latest']


class RollingBackupTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.base = self.root / 'dist/backups'
        self.base.mkdir(parents=True)
        self.target = self.root / 'client/app'
        self.target.parent.mkdir()
        self.target.write_bytes(b'original')
        self.source = self.root / 'next'

    def upgrade(self, version, **kwargs):
        self.source.write_bytes(version.encode())
        before = {'client/app': hashlib.sha256(self.target.read_bytes()).hexdigest()}
        after = {'client/app': hashlib.sha256(self.source.read_bytes()).hexdigest()}
        install(self.root, {'client/app': self.source}, before, after, {},
                self.base / version, self.root / 'dist' / (version+'.json'), {}, **kwargs)

    def test_two_updates_and_staff_installer_share_one_slot(self):
        self.upgrade('first')
        self.upgrade('second')
        self.assertEqual(list(self.base.iterdir()), [self.base/'second'])
        self.assertEqual((self.base/'second/client/app').read_bytes(), b'first')
        self.source.write_bytes(b'third')
        staff(self.root, {'client/app': self.source}, self.base/'third')
        self.assertEqual(list(self.base.iterdir()), [self.base/'third'])
        self.assertEqual((self.base/'third/client/app').read_bytes(), b'second')

    def test_receipt_failure_keeps_existing_rollback(self):
        self.upgrade('good')
        def fail_receipt(src, dst):
            if dst.suffix == '.json':
                raise PermissionError('locked receipt')
            src.replace(dst)
        with self.assertRaises(PermissionError):
            self.upgrade('failed', replace=fail_receipt)
        self.assertEqual(self.target.read_bytes(), b'good')
        self.assertEqual(list(self.base.iterdir()), [self.base/'good'])
        self.assertEqual((self.base/'good/client/app').read_bytes(), b'original')
        index = json.loads((self.root/'dist/current-rollback.json').read_text())
        self.assertEqual(index['folder'], 'good')

    def test_only_registered_files_can_be_removed(self):
        self.upgrade('good')
        self.upgrade('candidate', rotate=False)
        added = self.base/'good/notes'
        added.write_bytes(b'unexpected')
        with self.assertRaises(ValueError):
            rotate(self.root, self.base/'candidate')
        self.assertTrue(added.exists())
        self.assertTrue((self.base/'good/client/app').exists())

    def test_damaged_new_backup_does_not_displace_good_one(self):
        self.upgrade('good')
        self.upgrade('candidate', rotate=False)
        (self.base/'candidate/client/app').write_bytes(b'damaged')
        with self.assertRaises(ValueError):
            rotate(self.root, self.base/'candidate')
        self.assertEqual((self.base/'good/client/app').read_bytes(), b'original')


if __name__ == '__main__':
    unittest.main()
