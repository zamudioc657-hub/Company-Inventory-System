"""Offline EPFR recovery sets. No command overwrites a running installation."""
import argparse
import configparser
import csv
from contextlib import closing, contextmanager
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import sqlite3
import stat
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

if __package__:
    from . import local_backup as db
else:
    import local_backup as db

require = db.require
FOLDERS = ("uploads", "reports", "chat")
MAGIC = b"EPFR1"
NAME = re.compile(r"epfr-(mysql|sqlite)-\d{8}T\d{12}Z-[a-f0-9]{12}\.epfr")
SQL = re.compile(r"epfr-\d{8}-\d{6}-\d{6}\.sql")
BLOCK = 1024 * 1024


def plain(path, directory=False):
    entry = path.lstat()
    require(not (getattr(entry, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)
            and (stat.S_ISDIR if directory else stat.S_ISREG)(entry.st_mode),
            "Unexpected link or file type.")


def inventory(root):
    files = {}
    for folder in FOLDERS:
        source = root / folder
        if not os.path.lexists(source):
            continue
        plain(source, True)
        for path in source.iterdir():
            plain(path)
            require(path.stat().st_nlink == 1, "Linked attachment.")
            files[f"{folder}/{path.name}"] = db.digest(path)
    return files


def check_sqlite(path):
    with closing(sqlite3.connect(path.as_uri() + "?mode=ro", uri=True)) as conn:
        require(conn.execute("PRAGMA integrity_check").fetchall() == [("ok",)]
                and conn.execute("PRAGMA foreign_key_check").fetchone() is None,
                "Invalid SQLite snapshot.")
        versions = [r[0] for r in conn.execute("SELECT version FROM schema_migrations ORDER BY version")]
        indexes = {}
        for name in db.LIST_INDEXES:
            row = conn.execute("SELECT tbl_name FROM sqlite_master WHERE type='index' AND name=?", (name,)).fetchone()
            if row:
                columns = conn.execute("SELECT name FROM pragma_index_info(?) ORDER BY seqno", (name,))
                indexes[name] = (row[0], ",".join(column[0] for column in columns))
        db.check_versions(versions, indexes)


def check_references(query, files):
    for table, field in (("users", "photo"), ("members", "photo"), ("suppliers", "photo"),
                         ("categories", "image"), ("products", "image"),
                         ("chat_groups", "photo"), ("system_settings", "setting_value")):
        for name in query(f"SELECT DISTINCT {field} FROM {table} WHERE {field} LIKE 'uploads/%'"):
            require(name in files, "Referenced upload missing.")
    for table, folder in (("staff_reports", "reports"), ("chat_images", "chat")):
        for name in query(f"SELECT DISTINCT file_name FROM {table} WHERE file_name <> ''"):
            require(f"{folder}/{name}" in files, "Referenced attachment missing.")


def snapshot(driver, dest, files):
    if driver == "mysql":
        client = db.app_client()
        check_references(lambda sql: client.sql(sql, db.DB), files)
        path, _ = db.backup(client, destination=dest)
        return path.name
    cfg = configparser.ConfigParser(interpolation=None)
    cfg.read(db.ROOT / "config/database.ini", encoding="utf-8-sig")
    section = cfg["database"]
    require(section["driver"] == "sqlite", "Wrong driver.")
    source = db.ROOT / section.get("sqlite_path", "data/epfr_demo.db")
    plain(source)
    require(source.resolve().parent == (db.ROOT / "data").resolve(), "Non-local SQLite file.")
    target = dest / "snapshot.sqlite"
    with closing(sqlite3.connect(source.resolve().as_uri() + "?mode=ro", uri=True)) as src, \
            closing(sqlite3.connect(target)) as dst:
        src.backup(dst)
        check_references(lambda sql: (row[0] for row in dst.execute(sql)), files)
    check_sqlite(target)
    return target.name


def package(driver, work):
    data = db.ROOT / "data"
    plain(data, True)
    files = inventory(data)
    folder = work / "database"
    folder.mkdir()
    primary = snapshot(driver, folder, files)
    files.update({"database/" + f.name: db.digest(f) for f in folder.iterdir()})
    archive = work / "backup.zip"
    with zipfile.ZipFile(archive, "x", compression=zipfile.ZIP_DEFLATED) as bundle:
        for name in files:
            base = work if name.startswith("database/") else data
            bundle.write(base / name, name)
        bundle.writestr("manifest.json", json.dumps({"driver": driver, "primary": primary, "files": files}))
    require(inventory(data) == {k: v for k, v in files.items() if not k.startswith("database/")},
            "Attachments changed during backup.")
    return archive


def encrypt(source, target, key):
    nonce = secrets.token_bytes(12)
    cipher = Cipher(algorithms.AES(key), modes.GCM(nonce)).encryptor()
    cipher.authenticate_additional_data(MAGIC + target.name.encode('ascii'))
    with source.open("rb") as src, target.open("xb") as dst:
        dst.write(MAGIC + nonce)
        while chunk := src.read(BLOCK):
            dst.write(cipher.update(chunk))
        dst.write(cipher.finalize())
        dst.write(cipher.tag)
        dst.flush()
        os.fsync(dst.fileno())


def decrypt(source, output, key):
    # Only parse the temporary ZIP after GCM authentication succeeds.
    with source.open("rb") as src:
        require(src.read(len(MAGIC)) == MAGIC, "Unknown backup format.")
        nonce = src.read(12)
        start = src.tell()
        remaining = src.seek(-16, os.SEEK_END) - start
        require(remaining > 0, "Truncated backup.")
        cipher = Cipher(algorithms.AES(key), modes.GCM(nonce, src.read(16))).decryptor()
        cipher.authenticate_additional_data(MAGIC + source.name.encode('ascii'))
        src.seek(start)
        while remaining:
            chunk = src.read(min(BLOCK, remaining))
            require(chunk, "Truncated backup.")
            output.write(cipher.update(chunk))
            remaining -= len(chunk)
        output.write(cipher.finalize())


def unpack(source, key, dest):
    plain(source)
    match = NAME.fullmatch(source.name)
    require(match, "Use the original archive filename.")
    with tempfile.TemporaryFile() as temp:
        decrypt(source, temp, key)
        with zipfile.ZipFile(temp) as bundle:
            manifest = json.loads(bundle.read("manifest.json"))
            driver, primary, files = manifest["driver"], manifest["primary"], manifest["files"]
            require(driver == match[1] and isinstance(files, dict), "Invalid manifest.")
            expected = {"database/snapshot.sqlite"}
            if driver == "mysql":
                require(SQL.fullmatch(primary), "Unexpected SQL filename.")
                expected = {"database/" + primary[:-4] + ext for ext in (".sql", ".sha256", ".json")}
            else:
                require(primary == "snapshot.sqlite", "Unexpected SQLite filename.")
            require(sorted(bundle.namelist()) == sorted([*files, "manifest.json"])
                    and expected <= files.keys(), "Incomplete archive.")
            for folder in (*FOLDERS, "database"):
                (dest / folder).mkdir()
            for name, checksum in files.items():
                require(name in expected or re.fullmatch(
                    r"(uploads|reports|chat)/[a-zA-Z0-9_-]+\.[a-zA-Z0-9]+", name),
                    "Unexpected archive entry.")
                path = dest / name
                require(not path.is_reserved(), "Reserved filename.")
                with bundle.open(name) as src, path.open("xb") as dst:
                    shutil.copyfileobj(src, dst)
                require(db.digest(path) == checksum, "Content mismatch.")
            database = dest / "database" / primary
            if driver == "sqlite":
                check_sqlite(database)
            else:
                info = json.loads(database.with_suffix(".json").read_text(encoding="ascii"))
                require(db.digest(database) == info["sha256"] ==
                        database.with_suffix(".sha256").read_text(encoding="ascii").strip(),
                        "SQL checksum mismatch.")
            return len(files)


def recover(source, key, destination=None):
    # Verification and recovery both exercise the full extraction path.
    if destination is not None:
        require(not os.path.lexists(destination), "Staging directory already exists.")
    with tempfile.TemporaryDirectory(dir=destination.parent if destination else None) as tmp:
        staged = Path(tmp) / "recovered"
        staged.mkdir()
        count = unpack(source, key, staged)
        if destination is not None:
            staged.rename(destination)
        return count


@contextmanager
def exclusive(folder):
    lock = folder / ".running"
    lock.mkdir()
    try:
        yield
    finally:
        lock.rmdir()


def publish(source, folder, name, key, *, copy=False):
    final = folder / name
    require(not os.path.lexists(final), "Archive already exists.")
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        candidate = Path(tmp) / name
        if copy:
            shutil.copyfile(source, candidate)
            require(db.digest(candidate) == db.digest(source), "Secondary copy mismatch.")
        else:
            encrypt(source, candidate, key)
        recover(candidate, key)
        candidate.rename(final)
    return final


def run(driver, key, folder, mirror=None, keep=None):
    require(driver in ("mysql", "sqlite") and (keep is None or keep >= 2), "Invalid backup options.")
    plain(folder, True)
    if mirror:
        plain(mirror, True)
        require(not folder.samefile(mirror), "Choose a separate secondary destination.")
    with exclusive(folder):
        stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
        name = f"epfr-{driver}-{stamp}-{secrets.token_hex(6)}.epfr"
        with tempfile.TemporaryDirectory() as tmp:
            source = package(driver, Path(tmp))
            result = publish(source, folder, name, key)
        if mirror:
            publish(result, mirror, name, key, copy=True)
        # No pruning on backup/copy failure. Never prune the secondary copy.
        if keep:
            history = sorted((p for p in folder.glob(f"epfr-{driver}-*.epfr")
                              if NAME.fullmatch(p.name) and p.name < name), reverse=True)
            if len(history) >= keep:
                for path in history:
                    recover(path, key)
                for path in history[keep-1:]:
                    path.unlink()
        return result


def system_tool(name):
    return Path(os.environ["SystemRoot"]) / "System32" / name


def check_offline():
    result = subprocess.run([system_tool("tasklist.exe"), "/FO", "CSV", "/NH"],
                            capture_output=True, check=True, timeout=30)
    require(result.stdout.strip() and b'"epfr_inventory.exe"' not in result.stdout.lower(),
            "Cannot confirm EPFR is stopped.")


def task_xml(command, at, sid):
    task = ET.Element("Task", version="1.2", xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task")
    trigger = ET.SubElement(ET.SubElement(task, "Triggers"), "CalendarTrigger")
    ET.SubElement(trigger, "StartBoundary").text = datetime.now().strftime("%Y-%m-%dT") + at + ":00"
    ET.SubElement(ET.SubElement(trigger, "ScheduleByDay"), "DaysInterval").text = "1"
    principal = ET.SubElement(ET.SubElement(task, "Principals"), "Principal", id="Operator")
    ET.SubElement(principal, "UserId").text = sid
    ET.SubElement(principal, "LogonType").text = "InteractiveToken"
    ET.SubElement(principal, "RunLevel").text = "LeastPrivilege"
    settings = ET.SubElement(task, "Settings")
    ET.SubElement(settings, "MultipleInstancesPolicy").text = "IgnoreNew"
    ET.SubElement(settings, "StartWhenAvailable").text = "false"
    action = ET.SubElement(ET.SubElement(task, "Actions", Context="Operator"), "Exec")
    ET.SubElement(action, "Command").text = command[0]
    ET.SubElement(action, "Arguments").text = subprocess.list2cmdline(command[1:])
    return ET.tostring(task, encoding="utf-16", xml_declaration=True)


def schedule(args):
    require(re.fullmatch(r"(?:[01]\d|2[0-3]):[0-5]\d", args.at), "Use local time HH:MM.")
    command = [sys.executable, "-B", str(Path(__file__).resolve()), "--key-file",
               str(args.key_file.resolve()), "run", "--offline", "--driver", args.driver,
               "--destination", str(args.destination.resolve())]
    if args.mirror:
        command.extend(["--mirror", str(args.mirror.resolve())])
    if args.keep is not None:
        command.extend(["--keep", str(args.keep)])
    name = "EPFR offline backup " + args.driver
    if not args.register:
        print("Preview only:", name, "daily at", args.at, "local time while signed in.")
        return
    # No password, elevation, forced replacement, or catch-up outside the window.
    identity = subprocess.run([system_tool("whoami.exe"), "/user", "/fo", "csv", "/nh"],
                              capture_output=True, check=True, timeout=30)
    sid = next(csv.reader(identity.stdout.decode("ascii", errors="replace").splitlines()))[-1]
    require(re.fullmatch(r"S-1-[0-9-]+", sid), "Cannot determine task identity.")
    with tempfile.TemporaryDirectory() as tmp:
        definition = Path(tmp) / "task.xml"
        definition.write_bytes(task_xml(command, args.at, sid))
        subprocess.run([system_tool("schtasks.exe"), "/Create", "/TN", name, "/XML", definition],
                       stdin=subprocess.DEVNULL, capture_output=True, check=True, timeout=30)
    print("Registered:", name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--key-file", required=True, type=Path)
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("keygen")
    for action in ("run", "schedule"):
        create = commands.add_parser(action)
        create.add_argument("--driver", choices=("mysql", "sqlite"), required=True)
        create.add_argument("--destination", required=True, type=Path)
        create.add_argument("--mirror", type=Path)
        create.add_argument("--keep", type=int, help="Optional local retention, minimum 2")
        create.add_argument("--offline", required=True, action="store_true",
                            help="Confirm all writers are stopped for this maintenance window")
        if action == "schedule":
            create.add_argument("--at", required=True)
            create.add_argument("--register", action="store_true")
    for action in ("verify", "stage"):
        sub = commands.add_parser(action)
        sub.add_argument("archive", type=Path)
        if action == "stage":
            sub.add_argument("output", type=Path)
    args = parser.parse_args()
    keyfile = args.key_file
    for path in (keyfile, getattr(args, "destination", None), getattr(args, "mirror", None),
                 getattr(args, "output", None)):
        if path:
            require(not path.resolve().is_relative_to(db.ROOT.resolve()), "Choose a location outside EPFR.")
    if args.action == "keygen":
        with keyfile.open("xb") as f:
            f.write(secrets.token_bytes(32))
        print("Key created. Store a protected recovery copy separately.")
        return
    plain(keyfile)
    require(keyfile.stat().st_size == 32, "Invalid key file.")
    key = keyfile.read_bytes()
    if args.action in ("run", "schedule"):
        require(args.keep is None or args.keep >= 2, "Keep at least two local archives.")
        for location in (args.destination, args.mirror):
            if location:
                plain(location, True)
                require(not keyfile.resolve().is_relative_to(location.resolve()), "Store key separately.")
        if args.mirror:
            require(not args.mirror.samefile(args.destination), "Choose separate destinations.")
        if args.action == "schedule":
            schedule(args)
            return
        if os.name == "nt":
            check_offline()
        print("Verified backup:", run(args.driver, key, args.destination, args.mirror, args.keep).name)
    else:
        count = recover(args.archive, key, getattr(args, "output", None))
        print("Verified files:", count)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        # Keep filenames, credentials, database contents and subprocess output out of job logs.
        sys.exit("Backup operation failed: " + (str(exc) if isinstance(exc, db.RecoveryError)
                                               else type(exc).__name__))

