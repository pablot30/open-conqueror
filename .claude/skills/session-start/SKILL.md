---
name: session-start
description: Brief the maintainer at the start of a work session on open-conqueror. Use at the first message of a session, or when the maintainer asks where things stand ("en qué vamos", "status").
---

The SessionStart hook has already put `python scripts/dev.py status` in your context. Run it again if it's missing or old.

1. **Look at what changed since the last session:**
   - pull requests merged, and agent runs (comments on #106 while it's open, and `Builder:` comments);
   - the steward's newest "Week" tab in the status doc (https://claude.ai/artifact/E9ZhHmofn3eX9ioJcswSUb);
   - research reports in `docs/research/weekly/`.
2. **Check what needs the maintainer:**
   - open `decision` issues;
   - pull requests ready to merge after a clean review;
   - draft pull requests waiting for a robot check;
   - Dependabot pull requests, which follow `AGENTS.md`.
3. **Brief the maintainer** in their language, in under 20 lines:
   - what happened;
   - what waits for them, most important first;
   - a proposed plan for this session: decisions, merges, a robot session if drafts are waiting, and which issues to make ready.

Facts only, with links to the issues and pull requests. Mark what you couldn't check.
