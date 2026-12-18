"""Offline recovery control-flow tests. No server, credentials or external processes."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

from tools import local_backup as recovery


class MigrationTests(unittest.TestCase):
    def test_complete_index_migration_or_legacy(self):
        recovery.check_versions(recovery.VERSIONS, recovery.LIST_INDEXES)
        recovery.check_versions(recovery.VERSIONS[:-1], {})
        for versions, indexes in [(recovery.VERSIONS, {}), (recovery.VERSIONS[:-1], recovery.LIST_INDEXES),
                                  (recovery.VERSIONS[1:], recovery.LIST_INDEXES)]:
            with self.assertRaises(recovery.RecoveryError):
                recovery.check_versions(versions, indexes)


class RestoreTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.path = root / "epfr-test.sql"
        self.path.write_bytes(b"fictional")
        checksum = recovery.digest(self.path)
        self.info = {"sha256": checksum, "schema": "fixture"}
        self.path.with_suffix(".json").write_text(json.dumps(self.info))
        self.path.with_suffix(".sha256").write_text(checksum)
        self.admin = Mock()
        self.admin.sql.return_value = ["13.0.2-MariaDB"]
        self.enterContext(patch.object(recovery, "BACKUPS", root))
        self.enterContext(patch("builtins.input", return_value=recovery.DB))
        self.enterContext(patch.object(recovery, "inspect", return_value={"schema": "fixture"}))
        self.load = self.enterContext(patch.object(recovery, "stage_import"))
        self.verify = self.enterContext(patch.object(recovery, "verify"))
        self.backup = self.enterContext(patch.object(recovery, "backup", return_value=(None, self.info)))
        self.swap = self.enterContext(patch.object(recovery, "swap"))

    def restore(self):
        recovery.restore(self.path, self.admin, Mock())

    def test_missing_manifest(self):
        self.path.with_suffix(".json").unlink()
        with self.assertRaises(FileNotFoundError):
            self.restore()
        self.admin.sql.assert_not_called()

    def test_corruption(self):
        self.path.write_bytes(b"partial")
        with self.assertRaisesRegex(recovery.RecoveryError, "Checksum"):
            self.restore()
        self.admin.sql.assert_not_called()

    def test_staging_failure(self):
        self.verify.side_effect = recovery.RecoveryError("incomplete")
        with self.assertRaisesRegex(recovery.RecoveryError, "incomplete"):
            self.restore()
        self.backup.assert_not_called()
        self.swap.assert_not_called()

    def test_safety_backup_failure(self):
        self.backup.side_effect = recovery.RecoveryError("disk full")
        with self.assertRaisesRegex(recovery.RecoveryError, "disk full"):
            self.restore()
        self.swap.assert_not_called()

    def test_post_switch_failure(self):
        self.verify.side_effect = [None, None, recovery.RecoveryError("mismatch"), None]
        with self.assertRaisesRegex(recovery.RecoveryError, "Original database restored"):
            self.restore()
        forward, reverse = self.swap.call_args_list
        self.assertEqual(forward.args[1:], reverse.args[1:][::-1])
        self.assertEqual(self.verify.call_count, 4)

    def test_uncertain_rollback_keeps_both_schemas(self):
        self.verify.side_effect = [None, None, recovery.RecoveryError("mismatch")]
        self.swap.side_effect = [None, recovery.RecoveryError("lost connection")]
        with self.assertRaisesRegex(recovery.RecoveryError, "lost connection"):
            self.restore()
        for call in self.admin.sql.call_args_list:
            self.assertFalse(call.args[0].startswith("DROP DATABASE"))

class IntegrityTests(unittest.TestCase):
    def test_same_count_content_change(self):
        info = {"rows": {"members": 1}, "content": "before", "sha256": "file"}
        actual = {"rows": {"members": 1}, "content": "after"}
        with patch.object(recovery, "inspect", return_value=actual):
            with self.assertRaisesRegex(recovery.RecoveryError, "fingerprints"):
                recovery.verify(Mock(), recovery.DB, info, None)

    def test_reexport_mismatch(self):
        info = {"rows": {"members": 1}, "content": "same", "sha256": "file"}
        client = Mock()
        client.dump.side_effect = lambda db, path: path.write_bytes(b"incomplete")
        with tempfile.TemporaryDirectory() as tmp, patch.object(recovery, "inspect", return_value=info.copy()):
            with self.assertRaisesRegex(recovery.RecoveryError, "Re-exported"):
                recovery.verify(client, recovery.DB, info, Path(tmp))
            self.assertEqual(list(Path(tmp).iterdir()), [])
