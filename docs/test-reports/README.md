# Test reports

One report for each increment, written when its robot tests pass ([0007](../decisions/0007-testing-releases-and-traceability.md)). Each names the exact firmware commit, links the CI run that built it, maps every requirement to its result, and keeps the raw logs. `python scripts/dev.py trace --increment N` writes the requirements table from the tests and reports; check it against what the report says before pasting it in.

`conq test` writes each run to `build/robot-tests/<time>/` in the same layout as a report: `report.json`, with the logs in `logs/`. Its paths are relative to `report.json` and it writes no absolute paths, so a run can be copied in as it is. When a report gathers several runs, merge their `reports` lists into one `report.json`. Check the logs for personal data before committing them. To keep every run, not just the ones copied into a report, set an archive folder ([tools](../tools.md#keeping-every-test-run)).

A report's `report.json` is never changed after it's committed. If a result is judged again later, for example because a requirement changed, add an entry to `assessments.json` beside it: the requirement, the new status, the date, who decided and why. If a requirement has several entries, the one with the newest date wins, whatever their order in the file. The date must be `YYYY-MM-DD` and the status `passed`, `failed` or `incomplete`; `dev.py trace` ignores an entry that isn't, and says so. `dev.py trace` shows the new status, the date and the status that was recorded.

| Report | Firmware | Result |
|---|---|---|
| [Increment 1, the walking skeleton](2026-11-12-increment-1/README.md) | `0.1.0-dev`, `64e636d` | Passed |
| [Increment 2, sensors and status](2026-11-20-increment-2/README.md) | `0.1.0-dev`, `bf9a708` | Passed, T3 by judgement and reassessed on 2026-12-17 against the relaxed T3; F15 not covered |
