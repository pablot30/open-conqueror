---
name: make-ready
description: Turn an open-conqueror issue into one a cloud builder can build alone, then label it ready, which starts a builder. Use when the maintainer wants an issue built, or to act on the steward's "proposed for ready" comments.
---

A builder starts cold and reads only the issue, the repo and `docs/agents/builder.md`. The issue must hold everything that isn't in the repo.

1. **Read** the issue, its comments (the steward's first), and the decisions, requirements and code it touches. Check that it still fits the current decisions; if it's done or stale, say so instead.
2. **Rewrite the body** in plain English:
   - **Why:** where the issue came from, and the requirement IDs.
   - **Today:** the state of the code it touches, with file paths.
   - **Design:** the choices already made, with the facts behind them. Mark which hardware facts were verified on the robot and which weren't.
   - **Out of scope.**
   - **Done when:** a checklist with tests and docs. Include the maintainer's robot check if behaviour changes; it's never the builder's box to tick.
3. **Ask the maintainer** about every choice the facts don't settle, before you label. Don't let a builder guess.
4. **Check capacity.** At most three builders run at once: count the `ready` issues with a `Builder:` comment and an open draft pull request. Also warn if another builder works on the same files.
5. **Label it.** With the maintainer's OK, add `ready`. That starts a builder through GitHub; if none has claimed it after a few minutes, check the run there. Tell the maintainer where to watch: claude.ai/code/routines.
