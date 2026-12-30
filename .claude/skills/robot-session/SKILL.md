---
name: robot-session
description: Plan, run and record a session on the physical open-conqueror robot - the robot checks that draft pull requests wait for. Use when the maintainer has the robot at hand or asks to test on it.
---

The robot is physical. Follow the robot rules in `AGENTS.md`: don't flash it, and don't run its motors, without the maintainer's OK.

1. **Collect the work.** List the draft pull requests waiting for a robot check (`python scripts/dev.py status`), with the robot test each one names.
2. **Plan the order:**
   - group by setup: tracks lifted, table, floor, carpet; USB or the robot's Wi-Fi;
   - put tests where nothing moves first;
   - and say which firmware each needs. One flash for all of them is best, so build a branch that merges the drafts only if they don't conflict.
   - Estimate the time.
3. **Before each step,** tell the maintainer:
   - which part to touch, and where it is;
   - what will move, and for how long;
   - what to do, and when;
   - what to watch for.
4. **Run** with `conq test <name>`. If a test fails, stop and look at the log before trying again.
5. **Record the results:**
   - comment on each pull request and issue with the result and the log path. On the pull request, start with `Robot check, YYYY-MM-DD: passed` or `failed`, so `python scripts/dev.py flow` can count it;
   - tick the robot-check box when a check passes;
   - write the result under "Robot test" in the changelog entry of each unit the pull request changes (decision 0012);
   - mark the pull request ready for review only when every check passed.
   - Logs from `build/robot-tests/` must be kept, as `docs/test-reports/README.md` and #69 say.
   - An increment's last session gets a test report.
