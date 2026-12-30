---
name: docs-check
description: Run the open-conqueror docs check - drift between docs, code and CI on main. Use when asked to "run the docs check", after a big wave of merges, before an increment's test report or a release candidate. The steward runs it weekly.
---

Follow the "Docs check" section of `AGENTS.md` step by step. It is the single source, so Codex and the steward use the same steps.

Notes:
- Start with `python scripts/dev.py docs`, then read for what a script can't see.
- Quote both places, with file and line, for every contradiction you find.
- Current docs get fixed. Dated records only get flagged.
- Fold the fixes into the steward's weekly pull request if it's open.
