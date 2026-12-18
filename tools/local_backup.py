"""Verified offline logical backup and restore for the local EPFR MariaDB database."""
import argparse
import configparser
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BACKUPS = ROOT / "data" / "backups"
BIN = Path(os.environ.get("MARIADB_BIN", "C:/Program Files/MariaDB 13.0/bin"))
PORT = "3306"
TARGET = ["--host=127.0.0.1", f"--port={PORT}", "--protocol=tcp", "--skip-ssl"]
DB = "inventory_db"
TABLES = sorted("""
roles permissions role_permissions users categories suppliers products inventory_movements
sales sale_items receipts system_settings members subcategories staff_reports payments services
rental_assets member_equipment sale_lines rentals chat_messages chat_reads notifications
chat_prefs chat_group_removed recycle_bin chat_hidden chat_nicknames chat_images sign_in_log
chat_groups chat_group_members chat_pins admin_audit customer_type_log user_secrets schema_migrations
""".split())
VERSIONS = [f"{i:03}" for i in range(1, 37)]
LIST_INDEXES = {
    "idx_notifications_history": ("notifications", "user_id,id"),
    "idx_notifications_ref": ("notifications", "user_id,ref_key"),
    "idx_members_type_name": ("members", "customer_type,full_name,id"),
    "idx_suppliers_status_name": ("suppliers", "status,name,id"),
}


class RecoveryError(Exception):
    pass


def require(condition, message):
    if not condition:
        raise RecoveryError(message)


def check_versions(versions, indexes):
    # Accept intact pre-upgrade sets, never a partial index migration.
    require(versions in (VERSIONS, VERSIONS[:-1]), "Unexpected migration history.")
    require(indexes == (LIST_INDEXES if versions == VERSIONS else {}),
            "List indexes do not match migration history.")


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


class Client:
    def __init__(self, options, password=None):
        self.options = [*options, *TARGET, "--default-character-set=utf8mb4"]
        self.env = dict(os.environ)
        self.env.pop("MYSQL_PWD", None)
        if password is not None:
            self.env["MYSQL_PWD"] = password

    def run(self, program, args, **kwargs):
        # Do not print SQL, credentials or data from failed imports.
        result = subprocess.run([BIN / program, *self.options, *args], env=self.env,
                                stderr=subprocess.PIPE, **kwargs)
        if result.returncode:
            code = re.search(rb"ERROR (\d+)", result.stderr)
            detail = " (error " + code[1].decode() + ")" if code else ""
            raise RecoveryError(program + " failed" + detail)

    def sql(self, statement, database=None):
        args = ["--batch", "--skip-column-names", "--local-infile=0"]
        if database:
            args.append(database)
        with tempfile.TemporaryFile() as output:
            self.run("mariadb.exe", args, input=statement.encode(), stdout=output)
            output.seek(0)
            return output.read().decode().splitlines()

    def dump(self, database, path):
        with path.open("xb") as stream:
            self.run("mariadb-dump.exe", ["--single-transaction", "--skip-lock-tables",
                     "--skip-add-locks", "--skip-disable-keys", "--skip-comments",
                     "--order-by-primary", "--hex-blob", database], stdout=stream)


def app_client():
    config = configparser.ConfigParser(interpolation=None)
    config.read(ROOT / "config/database.ini", encoding="utf-8-sig")
    db = config["database"]
    require((db["driver"], db["name"], db["port"], db["host"]) == ("mysql", DB, PORT, "127.0.0.1"),
            "This tool is for local EPFR inventory_db on port 3306 only.")
    return Client(["--no-defaults", "--user=" + db["user"]], os.environ.get("EPFR_DB_PASSWORD", db["password"]))


def content_hash(client, database):
    # Independent of dump formatting. Hex fields cannot contain the separator
    # or the NULL marker. Sort hashes to include duplicates without relying on row order.
    columns = {name: [] for name in TABLES}
    metadata = client.sql("SELECT table_name,column_name FROM information_schema.columns "
                          "WHERE table_schema=DATABASE() ORDER BY table_name,ordinal_position", database)
    for line in metadata:
        table, field = line.split("\t")
        require(table in columns and re.fullmatch(r"\w+", field), "Unexpected column.")
        columns[table].append(f"IFNULL(HEX(CAST(`{field}` AS BINARY)),'-')")
    statements = ["SET time_zone='+00:00'"]
    for table, fields in columns.items():
        require(fields, "Missing column metadata.")
        expression = f"CONCAT_WS(':','{table}'," + ",".join(fields) + ")"
        statements.append(f"SELECT SHA2({expression},256) AS fingerprint FROM `{table}` ORDER BY fingerprint")
    with tempfile.TemporaryFile() as output:
        client.run("mariadb.exe", ["--batch", "--skip-column-names", "--local-infile=0", database],
                   input=";".join(statements).encode(), stdout=output)
        output.seek(0)
        result = hashlib.sha256()
        for line in output:
            require(re.fullmatch(rb"[a-f0-9]{64}", line.strip()), "Invalid row fingerprint.")
            result.update(line.strip())
        return result.hexdigest()


def inspect(client, database):
    def query(sql):
        return client.sql(sql, database)

    tables = query("SELECT table_name,engine FROM information_schema.tables "
                   "WHERE table_schema=DATABASE() ORDER BY table_name")
    require(sorted(tables) == sorted(t + "\tInnoDB" for t in TABLES),
            "Expected exactly 38 EPFR InnoDB tables including admin_audit.")
    versions = query("SELECT version FROM schema_migrations ORDER BY version")
    indexes = {}
    for row in query("SELECT index_name,table_name,GROUP_CONCAT(column_name ORDER BY seq_in_index) "
                     "FROM information_schema.statistics WHERE table_schema=DATABASE() "
                     "GROUP BY index_name,table_name"):
        name, table, columns = row.split("\t")
        if name in LIST_INDEXES:
            indexes[name] = (table, columns)
    check_versions(versions, indexes)
    require(not query("SHOW TRIGGERS"), "Custom triggers require separate recovery.")
    keys = query("SELECT table_name,column_name,referenced_table_name,referenced_column_name "
                 "FROM information_schema.key_column_usage WHERE table_schema=DATABASE() "
                 "AND referenced_table_name IS NOT NULL ORDER BY table_name,column_name")
    require(len(keys) == 49, "Unexpected foreign key inventory.")
    require(not query("SELECT 1 FROM information_schema.key_column_usage WHERE referenced_table_name IS NOT NULL "
                      "AND (table_schema=DATABASE()) <> (referenced_table_schema=DATABASE()) LIMIT 1"),
            "Cross-database references require separate recovery.")
    checks = []
    for key in keys:
        table, column, parent, pk = key.split("\t")
        require(table in TABLES and parent in TABLES and re.fullmatch(r"\w+", column)
                and re.fullmatch(r"\w+", pk), "Unexpected foreign key.")
        checks.append(f"SELECT 1 FROM `{table}` c LEFT JOIN `{parent}` p ON c.`{column}`=p.`{pk}` "
                      f"WHERE c.`{column}` IS NOT NULL AND p.`{pk}` IS NULL")
    require(not query(" UNION ALL ".join(checks) + " LIMIT 1"), "Orphaned foreign key detected.")
    counts = query(" UNION ALL ".join(f"SELECT COUNT(*) FROM `{t}`" for t in TABLES))
    ddl = query(";".join(f"SHOW CREATE TABLE `{t}`" for t in TABLES))
    schema = re.sub(r" AUTO_INCREMENT=\d+", "", "\n".join(ddl))
    return {"rows": dict(zip(TABLES, map(int, counts), strict=True)),
            "content": content_hash(client, database),
            "schema": hashlib.sha256(schema.encode()).hexdigest(), "versions": versions}


def backup(client, *, destination=None):
    folder = BACKUPS if destination is None else destination
    folder.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    path = folder / f"epfr-{stamp}.sql"
    info = inspect(client, DB)
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        temp = Path(tmp) / path.name
        client.dump(DB, temp)
        with temp.open("rb") as stream:
            tables = [m[1].decode() for line in stream if (m := re.match(rb"CREATE TABLE `(\w+)`", line))]
        require(sorted(tables) == TABLES and inspect(client, DB) == info, "Incomplete dump or database changed.")
        info["sha256"] = digest(temp)
        temp.with_suffix(".json").write_text(json.dumps(info, sort_keys=True), encoding="ascii")
        temp.with_suffix(".sha256").write_text(info["sha256"], encoding="ascii")
        for ext in (".json", ".sha256", ".sql"):
            temp.with_suffix(ext).rename(path.with_suffix(ext))
    if destination is None:
        print("Backup saved", path, flush=True)
    return path, info


def verify(client, database, expected, work):
    actual = inspect(client, database)
    actual["sha256"] = expected["sha256"]
    require(actual["rows"] == expected.get("rows"), "Backup row counts differ.")
    require(actual["content"] == expected.get("content"), "Source row fingerprints differ.")
    require(actual == expected, "Schema or manifest mismatch.")
    result = work / (database + ".check")
    try:
        client.dump(database, result)
        require(digest(result) == expected["sha256"], "Re-exported SQL differs from backup.")
    finally:
        result.unlink(missing_ok=True)


def swap(admin, source, destination):
    # One multi-table rename. Never import dump statements into the active database.
    moves = [f"{DB}.`{t}` TO {destination}.`{t}`" for t in TABLES]
    moves += [f"{source}.`{t}` TO {DB}.`{t}`" for t in TABLES]
    admin.sql("SET SESSION lock_wait_timeout=15; RENAME TABLE " + ", ".join(moves))


def stage_import(admin, stage, dump):
    # No admin credentials or grants on inventory_db are given to the import client.
    password = secrets.token_hex(24)
    account = f"'{stage}'@'localhost'"
    admin.sql(f"CREATE USER {account} IDENTIFIED BY '{password}'")
    try:
        admin.sql(f"GRANT SELECT, INSERT, CREATE, DROP, ALTER, INDEX, REFERENCES ON {stage}.* TO {account}")
        loader = Client(["--no-defaults", "--user=" + stage], password)
        with dump.open("rb") as stream:
            loader.run("mariadb.exe", ["--binary-mode", "--local-infile=0", stage],
                       stdin=stream, stdout=subprocess.DEVNULL)
    finally:
        admin.sql(f"DROP USER {account}")


def restore(path, admin, app):
    with tempfile.TemporaryDirectory(dir=BACKUPS) as tmp:
        work = Path(tmp)
        # Pin the bytes checked here for the entire restore.
        dump = work / "input.sql"
        shutil.copyfile(path, dump)
        info = json.loads(path.with_suffix(".json").read_text(encoding="ascii"))
        require(isinstance(info, dict) and digest(dump) == info.get("sha256") ==
                path.with_suffix(".sha256").read_text(encoding="ascii").strip(), "Checksum mismatch.")
        if input("Stop EPFR and all writers. Type inventory_db to replace its tables: ") != DB:
            raise RecoveryError("Cancelled.")
        version = admin.sql("SELECT VERSION()")[0]
        require(version.startswith("13.0.") and "MariaDB" in version, "Restore requires the tested MariaDB 13.0 series.")
        current = inspect(admin, DB)
        require(current["schema"] == info.get("schema"), "Target schema mismatch.")
        stage = "epfrstage" + secrets.token_hex(8)
        old = "epfrold" + secrets.token_hex(8)
        cleanup = []
        try:
            admin.sql(f"CREATE DATABASE {stage} CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci")
            cleanup.append(stage)
            stage_import(admin, stage, dump)
            verify(admin, stage, info, work)
            print("Staging verified.", flush=True)
            _, safety = backup(app)
            require(safety["schema"] == info["schema"], "Target schema changed during staging.")
            verify(admin, DB, safety, work)
            admin.sql(f"CREATE DATABASE {old} CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci")
            cleanup.append(old)
            # Never drop either schema on uncertain cutover or rollback status.
            cleanup.clear()
            print("Recovery schemas:", old, stage, flush=True)
            swap(admin, stage, old)
            try:
                verify(admin, DB, info, work)
            except Exception:
                print("Verification failed. Returning original tables.", file=sys.stderr)
                swap(admin, old, stage)
                verify(admin, DB, safety, work)
                cleanup.extend([stage, old])
                raise RecoveryError("Original database restored and verified.")
            cleanup.extend([stage, old])
        finally:
            for name in cleanup:
                admin.sql(f"DROP DATABASE {name}")
    print("Restore completed and verified. Restart EPFR.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--restore", help="Trusted EPFR backup filename in data/backups")
    parser.add_argument("--admin-file", type=Path, help="Private MariaDB [client] file")
    args = parser.parse_args()
    app = app_client()
    if not args.restore:
        backup(app)
        return
    path = (BACKUPS / args.restore).resolve()
    if (path.parent != BACKUPS.resolve() or not path.match("epfr-*.sql") or
            not args.admin_file or not args.admin_file.is_file()):
        parser.error("Select a local EPFR backup and an administrator client file.")
    restore(path, Client(["--defaults-file=" + str(args.admin_file.resolve())]), app)


if __name__ == "__main__":
    try:
        main()
    except (RecoveryError, OSError, ValueError, KeyError, configparser.Error, EOFError) as exc:
        sys.exit(f"Operation stopped: {exc if isinstance(exc, RecoveryError) else type(exc).__name__}. "
                 "Keep writers stopped until the database is verified.")
