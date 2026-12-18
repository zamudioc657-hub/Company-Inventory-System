"""Fictional databases and private temporary directories only."""
from contextlib import closing
from pathlib import Path
from argparse import Namespace
import secrets
import sqlite3
import tempfile
import unittest
from unittest.mock import patch

from cryptography.exceptions import InvalidTag
from tools import backup_job as job


class ScheduleTests(unittest.TestCase):
    @patch.object(job, "system_tool", return_value="schtasks.exe")
    @patch.object(job.subprocess, "run")
    def test_explicit_registration(self, run, tool):
        args = Namespace(key_file=Path("key"), destination=Path("sets"), mirror=None,
                         keep=7, driver="mysql", at="22:10", register=False)
        def simulate(command, **kwargs):
            if "/user" in command:
                return Namespace(stdout=b'"fiction","S-1-5-21-1234"')
            self.assertNotIn("/F", command)
            tree = job.ET.parse(command[command.index("/XML") + 1])
            self.assertEqual(tree.findtext(".//{*}LogonType"), "InteractiveToken")
            self.assertEqual(tree.findtext(".//{*}DaysInterval"), "1")
            self.assertTrue(tree.findtext(".//{*}StartBoundary").endswith("T22:10:00"))
            options = tree.findtext(".//{*}Arguments")
            self.assertIn("run --offline --driver mysql", options)
            self.assertIn("--keep 7", options)

        run.side_effect = simulate
        with patch("builtins.print"):
            job.schedule(args)
            run.assert_not_called()
            args.register = True
            job.schedule(args)
            args.at = "25:00"
            with self.assertRaises(job.db.RecoveryError):
                job.schedule(args)
            self.assertEqual(run.call_count, 2)

    @patch.object(job, "system_tool", return_value="tasklist.exe")
    @patch.object(job.subprocess, "run")
    def test_offline_guard(self, run, tool):
        for output in (b'', b'"EPFR_INVENTORY.EXE","123"'):
            run.return_value.stdout = output
            with self.assertRaises(job.db.RecoveryError):
                job.check_offline()
        run.return_value.stdout = b'"fictional.exe","123"'
        job.check_offline()


class BackupJobTests(unittest.TestCase):
    def setUp(self):
        base = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        self.root = base / "app"
        self.dest = base / "storage"
        self.mirror = base / "secondary"
        self.stage = base / "stage"
        self.key = secrets.token_bytes(32)
        self.data = self.root / "data"
        for path in (self.dest, self.mirror, self.root / "config", self.data):
            path.mkdir(parents=True)
        for folder in job.FOLDERS:
            (self.data / folder).mkdir()
            (self.data / folder / "fictional.png").write_bytes(b"sample-private-content")
        (self.root / "config/database.ini").write_text(
            "[database]\ndriver=sqlite\nsqlite_path=data/sample.db\n", encoding="ascii")
        schema = job.db.ROOT / "database"
        with closing(sqlite3.connect(self.data / "sample.db")) as db:
            db.executescript((schema / "sqlite/schema.sql").read_text(encoding="utf-8-sig"))
            db.execute("CREATE TABLE schema_migrations(version TEXT PRIMARY KEY)")
            for path in sorted((schema / "migrations/sqlite").glob("*.sql")):
                db.executescript(path.read_text(encoding="utf-8-sig"))
                db.execute("INSERT INTO schema_migrations VALUES (?)", (path.name[:3],))
            db.execute("INSERT INTO members(member_no, full_name, photo, created_at, updated_at) "
                       "VALUES ('TEST','Example','uploads/fictional.png',datetime('now'),datetime('now'))")
            db.commit()
        self.enterContext(patch.object(job.db, "ROOT", self.root))

    def backup(self, **kwargs):
        return job.run("sqlite", self.key, self.dest, **kwargs)

    def test_recover_secondary(self):
        archive = self.backup(mirror=self.mirror)
        self.assertNotIn(b"sample-private-content", archive.read_bytes())
        self.assertEqual(job.recover(self.mirror / archive.name, self.key, self.stage), 4)
        for folder in job.FOLDERS:
            self.assertEqual((self.stage / folder / "fictional.png").read_bytes(), b"sample-private-content")
        self.assertFalse((self.stage / "config").exists())
        with closing(sqlite3.connect(self.stage / "database/snapshot.sqlite")) as conn:
            self.assertEqual(conn.execute("SELECT full_name FROM members").fetchall(), [("Example",)])
        with self.assertRaises(job.db.RecoveryError):
            job.recover(archive, self.key, self.stage)

    def test_wrong_key_and_tampering(self):
        archive = self.backup()
        with self.assertRaises(InvalidTag):
            job.recover(archive, secrets.token_bytes(32), self.stage)
        content = bytearray(archive.read_bytes())
        content[40] ^= 1
        archive.write_bytes(content)
        with self.assertRaises(InvalidTag):
            job.recover(archive, self.key, self.stage)
        self.assertFalse(self.stage.exists())

    def test_missing_referenced_upload(self):
        (self.data / "uploads/fictional.png").unlink()
        with self.assertRaisesRegex(job.db.RecoveryError, "missing"):
            self.backup()
        self.assertFalse(list(self.dest.iterdir()))

    def test_overlapping_run(self):
        with job.exclusive(self.dest), self.assertRaises(FileExistsError):
            self.backup()

    def test_retention_only_managed_local_archives(self):
        other = self.dest / "manual.sql"
        other.write_text("preserve")
        for _ in range(3):
            self.backup(mirror=self.mirror, keep=2)
        self.assertEqual(len(list(self.dest.glob("*.epfr"))), 2)
        self.assertEqual(len(list(self.mirror.glob("*.epfr"))), 3)
        self.assertEqual(other.read_text(), "preserve")

    def test_copy_failure_skips_retention(self):
        previous = [self.backup(), self.backup()]
        with patch.object(job.shutil, "copyfile", side_effect=OSError), self.assertRaises(OSError):
            self.backup(mirror=self.mirror, keep=2)
        self.assertTrue(all(path.exists() for path in previous))
        self.assertFalse(list(self.mirror.iterdir()))

    def test_corrupt_history_stops_pruning(self):
        first = self.backup()
        self.backup()
        first.write_bytes(b"broken")
        with self.assertRaises(job.db.RecoveryError):
            self.backup(keep=2)
        self.assertEqual(len(list(self.dest.glob("*.epfr"))), 3)

    def test_reject_wrong_driver(self):
        with self.assertRaises((job.db.RecoveryError, KeyError)):
            job.run("mysql", self.key, self.dest)

    def test_no_nested_files(self):
        (self.data / "chat/unexpected").mkdir()
        with self.assertRaises(job.db.RecoveryError):
            self.backup()

