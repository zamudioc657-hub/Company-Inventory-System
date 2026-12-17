# EPFR — Codex handover

Source: supplied epfr-inventory.zip, inspected December 14, 2026. This is a documentation and archive inventory review, not a full source audit or runtime certification. Original archive unchanged.

## Architecture
C++17/CMake layered application; controllers, services, repositories, database abstraction, HTTP and configuration layers. Plain HTML/CSS/JavaScript ES modules. Archive contains 354 files (408 entries including directories), including 59 C++ source and 47 header files under src. Existing Windows build artifacts are not proof of a current successful build. Configuration selects SQLite and enables demo seeding. MySQL/MariaDB is the planned engine; HeidiSQL is a management client. Both migration directories contain versions 001–029. Do not run destructive baseline SQL against existing records.

## Documentation and status
Read CLAUDE.md, PROJECT_ROADMAP.md and PROJECT_PROGRESS.md locally. The progress header is dated Dec 2 but the update log extends to Dec 11; the early status summary and README are stale in places. The checklist marks Levels 1, 3, 4, 5, 6, 7.2 and 7.3 complete. 2.1, 2.2, 2.4 remain open; 2.3 is partial. 7.1 and 7.4 are unchecked despite later dashboard and UI updates. Later entries extend through 7.10. Level 8 is unchecked. Level 9 completion is not established by the checklist. Last log reports 730 passing checks and scratch-copy browser verification; not independently rerun. MySQL migrations and several dark-mode, permission and browser paths remain unverified.

## Immediate scope
GitHub/Codespaces integration is deferred by user instruction. Do not implement deployment or database migration now. Prioritize a read-only review of general administrative UI, account/profile display, supplier profiles, chat, notifications, role permissions, and document formatting. Record actual evidence and discrepancies before changing code. Treat regulated-equipment and related transaction workflows as outside this handover's implementation scope; refer those to authorized compliance personnel.

## Safety and privacy
Do not expose credentials, private customer data, local database contents or session tokens. Do not copy demo credentials into documentation. Preserve records; no destructive operations. Use isolated fictional test data. No claim of production readiness.

## Session continuity
This archive contains no JSONL Claude session transcripts. The handover is a reconstruction from project documentation, not a copy of Claude's internal memory. Keep a concise progress log after each approved administrative task. Do not assume a checked box proves runtime correctness.

## Recovered reporting preference
The separately supplied Claude memory files contain a reporting-format preference, now summarized in PROJECT_MEMORY.md. They do not contain the full project history. Separately supplied JSONL session archives are not imported into this package.
