# EPFR backup and recovery

Use `tools/backup_job.py` on the Windows host during an **offline maintenance
window**. It never stops the application, restores over a live directory or
registers a job on its own. The existing MariaDB restore is a separate,
interactive administrator operation.

## Prepare once

1. Use a maintained Windows Python 3.11+ environment with `cryptography`
   installed. The tests used Python 3.12 and cryptography 51.0.1. Use the same
   interpreter for setup and scheduling. From the project root, check
   `python -B tools/backup_job.py --help`. If needed, install the dependency
   in that environment with `python -m pip install cryptography`.
2. Choose the configured driver. `mysql` requires the local MariaDB 13.0
   database, matching clients and read access described in the
   [database procedure](README.md#verified-database-recovery). `sqlite`
   reads the configured database directly under `data`. Both expect migrations
   001 through 036. Intact 035 databases without the new indexes remain
   supported. A partial 036 migration fails validation. Recover a 035 SQL
   set on a matching 035 schema first, then upgrade separately after
   verification. Revisit these checks after a schema change.
3. Prepare separate, access-restricted directories outside the repository for
   the key, local sets and secondary copies. The example paths below are
   placeholders. Use dedicated folders for each installation and key. Choose
   an independent storage device or protected offsite location reachable by
   the scheduled account. Keep an offline or immutable copy as well.
4. Protect the host, staging area and temporary volume. Temporary SQL, database
   snapshots and ZIPs are **plaintext** during creation and verification.
   Allow room for multiple copies. Restrict the Windows account and directory
   permissions before creating the key. Keep configuration, credentials,
   custom assets, application version and custom database objects separately
   in approved storage. The job excludes those files.
5. Generate the 32-byte key once and escrow a recovery copy separately.
   Key generation refuses to replace an existing file. A lost key makes the
   encrypted archives unrecoverable. Do not commit keys or archives.

```powershell
python -B tools/backup_job.py --key-file C:\Private\epfr.key keygen
```

## Create and verify a set

Stop EPFR and every other writer for the entire operation. The Windows
process check rejects a running epfr_inventory.exe or a failed process
query. It cannot detect every external writer or prevent an application
restart. Only use `--offline` when the window is controlled.

```powershell
python -B tools/backup_job.py --key-file C:\Private\epfr.key run --driver mysql --offline --destination D:\EPFR-sets --mirror E:\EPFR-copy
python -B tools/backup_job.py --key-file C:\Private\epfr.key verify E:\EPFR-copy\ARCHIVE.epfr
```

Replace ARCHIVE.epfr with the exact generated filename. The name is
authenticated along with the encrypted contents. The job packages the SQL
triplet or SQLite snapshot and files from `data/uploads`, `data/reports`
and `data/chat`. It checks known attachment references, detects changed file
contents, rejects linked or nested attachments and checks each file hash
after AES-256-GCM authentication. Missing directories with no references
are treated as empty. A mirror is optional and is verified independently.
Verification tests archive integrity. A database restore drill is still needed.

By default nothing expires. To enable local retention add, for example,
`--keep 14` to retain the newest 14 successful local sets for that driver.
Minimum 2. This deletes older matching sets after verifying the new set,
requested copy and previous local sets. A failed mirror may leave a verified
primary set. No automatic pruning applies to mirrors or manual SQL backups.
Full verification of prior sets needs time and scratch space. Monitor both
volumes and test the maintenance window before enabling retention.

## Daily Windows task

First run a manual backup and a recovery drill. Preview the daily task with
the same paths and choose a guaranteed offline local time.

```powershell
python -B tools/backup_job.py --key-file C:\Private\epfr.key schedule --driver mysql --offline --destination D:\EPFR-sets --mirror E:\EPFR-copy --at 02:00
```

Append `--register` only to install the displayed schedule. Optional retention
must be explicitly included in that command. The task uses the current
signed-in Windows account without elevated rights or a saved password.
It uses the current interpreter and script paths. Reconfigure if either moves.
It does not force replacement of an existing task. In Task Scheduler look for
`EPFR offline backup mysql` or `EPFR offline backup sqlite`. Disable the task
before recovery or schedule changes.

Check Last Run Time, Last Run Result (0 means success) and both archive
timestamps after each window. A signed-out account, sleeping PC, unavailable
storage, blocked process query or active application can leave a gap. No
catch-up is scheduled. Investigate and rerun in a controlled offline window.
After interruption, confirm no job is running before inspecting temporary
files or clearing the empty `.running` lock directory in the destination.
Never discard the last verified recovery set.

## Recovery drill or incident

1. Keep writers and scheduled backups stopped. Preserve the current database,
   attachments and configuration together before any replacement. Work on an
   isolated host first. Verify the chosen copy and stage it into a **new**
   directory under a protected existing parent.

   ```powershell
   python -B tools/backup_job.py --key-file C:\Private\epfr.key stage E:\EPFR-copy\ARCHIVE.epfr D:\Recovery\Trial01
   ```

2. For MariaDB, place the matching staged `database` SQL, JSON and SHA-256
   files together in the isolated installation's `data/backups` without
   overwriting files. Follow [verified database recovery](README.md#verified-database-recovery)
   against a matching schema. Keep EPFR stopped after SQL verification until
   the associated files are restored. For SQLite, configure an isolated copy
   to use the staged `database/snapshot.sqlite` in a new data directory.
   Never mix old SQLite journal, WAL or SHM files with a restored database.
3. Restore the same set's `uploads`, `reports` and `chat` directories under
   the isolated application's `data` directory. Restore the protected
   configuration separately, checking it points only to the intended target.
   Verify login, permissions, customer counts, audit history and representative
   file downloads. Record the archive, elapsed time and result without secrets.
4. Have the administrator approve any production replacement. Keep the
   previous database and files together for rollback. If any verification
   fails, leave writers offline and preserve both sets for investigation.
   Securely retire staged plaintext after acceptance under local policy.

Run fictional offline tests with
`python -B -m unittest discover -s tests -p "test_*backup*.py"`.
