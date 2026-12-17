# Agents

The instructions of the agents that work on the project by themselves, as [decision 0015](../decisions/0015-roles-and-rhythm.md) sets out. Each runs as a Claude Code cloud scheduled task whose prompt only says to read its file here and follow it. A change to how an agent works is a pull request to its file, reviewed like code.

| Agent | File | Runs |
|---|---|---|
| Researcher | [researcher.md](researcher.md) | Saturdays, 22:00 Berlin time |
| Steward | [steward.md](steward.md) | Sundays, 07:00 Berlin time |
| Review responder | [review-responder.md](review-responder.md) | When a pull request review is submitted, and a daily sweep at 23:00 Berlin time |
| Builder | [builder.md](builder.md) | Started for one `ready` issue at a time |

The orchestrator is the interactive session, and its rules are in "Roles and rhythm" in [AGENTS.md](../../AGENTS.md). Builders take `ready` issues and follow `AGENTS.md`; they have no file of their own yet.

The scheduled tasks themselves live in the maintainer's Claude account, at claude.ai/code/routines, where each run and its result can be seen.
