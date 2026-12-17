# Saved reporting preference

Source: user-provided MEMORY.md and change-summary-after-every-prompt.md (December 3, 2026). This is a transfer of the reporting preference only, not Claude's internal session state.

After every approved administrative implementation task, report in simple Tagalog/Taglish, without a table:

## Ano ang bago
Use bold page names and short bullets explaining actual changes and where to find them.

## Mga patakarang sinusunod ng server
Explain relevant validation, permissions and other verified server behavior in bullets. Distinguish unverified behavior.

## Subukan mo nang ganito
Provide numbered manual verification steps using menu → tab → button paths where applicable. State actual test results, incomplete requirements, blockers, and any functionality that remains unverified.

## Refresh or rebuild required?
The original preference says web-only changes: Ctrl+F5; changes to src/, database/ or CMakeLists.txt: double-click build_and_run.bat. Verify the script exists and is appropriate before recommending it; do not run migrations or destructive operations automatically. Explain any additional restart or setup needed.
