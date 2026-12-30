# Agents

The instructions of the agents that work on the project by themselves, as decisions [0015](../decisions/0015-roles-and-rhythm.md) (roles), [0016](../decisions/0016-a-lighter-rhythm.md) (rhythm) and [0017](../decisions/0017-who-merges-what.md) (builder paused) set out. Each runs as a Claude Code cloud scheduled task whose prompt only says to read its file here and follow it. A change to how an agent works is a pull request to its file, reviewed like code.

| Agent | File | Runs |
|---|---|---|
| Researcher | [researcher.md](researcher.md) | Only when a "Research request:" issue is open. While its Saturday schedule is on, a run without a request stops at once |
| Steward | [steward.md](steward.md) | Sundays, 07:00 Berlin time |
| Review responder | [review-responder.md](review-responder.md) | When a pull request review is submitted, and a daily sweep at 23:00 Berlin time. Both also cover pull requests merged in the last 7 days |
| Builder | [builder.md](builder.md) | **Paused** since 2026-12-30, to be looked at again at the end of January 2027. While its scheduled task is on, a run stops at once |

The orchestrator is the interactive session, and its rules are in "Roles and rhythm" in [AGENTS.md](../../AGENTS.md). The orchestrator marks an issue `ready` with the maintainer, using the `make-ready` skill, and works through the queue when the maintainer asks; the steward proposes candidates.

The scheduled tasks themselves live in the maintainer's Claude account, at claude.ai/code/routines, where each run and its result can be seen.
