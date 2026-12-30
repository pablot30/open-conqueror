---
name: make-ready
description: Turn an open-conqueror issue into one a session can build alone, then label it ready, which puts it in the queue of agreed tasks. Use when the maintainer agrees to an issue for later, or to act on the steward's "proposed for ready" comments.
---

The session that builds it may start cold, with only the issue and the repo. The issue must hold everything that isn't in the repo.

1. **Read** the issue, its comments (the steward's first), and the decisions, requirements and code it touches. Check that it still fits the current decisions; if it's done or stale, say so instead.
2. **Rewrite the body** in plain English:
   - **Why:** where the issue came from, and the requirement IDs.
   - **Today:** the state of the code it touches, with file paths.
   - **Design:** the choices already made, with the facts behind them. Mark which hardware facts were verified on the robot and which weren't.
   - **Out of scope.**
   - **Done when:** a checklist with tests and docs. Include the maintainer's robot check if behaviour changes; it's never the building session's box to tick.
3. **Ask the maintainer** about every choice the facts don't settle, before you label. Don't let the building session guess.
4. **Check for clashes.** Say on the issue if an open pull request or another `ready` issue works on the same files.
5. **Label it.** With the maintainer's OK, add `ready`. The label starts nothing: the issue waits until the maintainer asks for the queue to be worked through (decision 0017).
