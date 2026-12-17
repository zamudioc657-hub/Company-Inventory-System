"""Local EPFR logical backup and offline restore. Run from the project folder."""
import argparse
import configparser
import hashlib
import os
from pathlib import Path
import subprocess
import datetime

ROOT = Path(__file__).resolve().parents[1]
BACKUPS = ROOT / "data" / "backups"
BIN = Path(os.environ.get("MARIADB_BIN", "C:/Program Files/MariaDB 13.0/bin"))
TARGET = ["--host=127.0.0.1", "--port=3306", "--protocol=tcp", "--skip-ssl"]
DB = "inventory_db"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def backup():
    config = configparser.ConfigParser(interpolation=None)
    config.read(ROOT / "config/database.ini", encoding="utf-8-sig")
    db = config["database"]
    if (db["driver"], db["name"], db["port"], db["host"]) != ("mysql", DB, "3306", "127.0.0.1"):
        raise SystemExit("This tool is for local EPFR inventory_db on port 3306 only.")
    env = dict(os.environ, MYSQL_PWD=os.environ.get("EPFR_DB_PASSWORD", db["password"]))
    BACKUPS.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    path = BACKUPS / f"epfr-{stamp}.sql"
    cmd = [BIN / "mariadb-dump.exe", "--no-defaults", *TARGET, "--user=" + db["user"],
           "--single-transaction", "--skip-lock-tables", "--hex-blob", "--default-character-set=utf8mb4", DB]
    temp = path.with_suffix(".partial")
    with temp.open("xb") as stream:
        subprocess.run(cmd, env=env, stdout=stream, check=True)
    with temp.open("rb") as stream:
        if not any(line.startswith(b"CREATE TABLE `admin_audit`") for line in stream):
            raise SystemExit("Backup did not contain the EPFR audit schema.")
    temp.rename(path)
    path.with_suffix(".sha256").write_text(digest(path), encoding="ascii")
    print("Backup saved", path)
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--restore", help="Trusted EPFR backup filename in data/backups")
    parser.add_argument("--admin-file", type=Path, help="Private MariaDB [client] file")
    args = parser.parse_args()
    if not args.restore:
        backup()
        return
    path = (BACKUPS / args.restore).resolve()
    if (path.parent != BACKUPS.resolve() or not path.match("epfr-*.sql") or
            not args.admin_file or not args.admin_file.is_file()):
        parser.error("Select a local EPFR backup and an administrator client file.")
    if digest(path) != path.with_suffix(".sha256").read_text(encoding="ascii").strip():
        raise SystemExit("Checksum mismatch. Restore cancelled.")
    if input("Close EPFR first. Type inventory_db to replace its tables: ") != DB:
        raise SystemExit("Cancelled.")
    backup()
    cmd = [BIN / "mariadb.exe", "--defaults-file=" + str(args.admin_file.resolve()),
           *TARGET, "--binary-mode", "--local-infile=0", DB]
    with path.open("rb") as stream:
        subprocess.run(cmd, stdin=stream, check=True)
    print("Restore completed. Restart EPFR.")


if __name__ == "__main__":
    main()
