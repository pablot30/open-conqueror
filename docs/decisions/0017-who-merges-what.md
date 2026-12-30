# 0017: Who merges what, and where work starts

**Date:** 2026-12-30. **Status:** accepted. Replaces the merge step of [0013](0013-review-by-the-other-vendor.md); its review by the other vendor stays. Also pauses the builders of [0015](0015-roles-and-rhythm.md) and [0016](0016-a-lighter-rhythm.md).

## Context

- Until now agents committed and pushed only when asked, and the maintainer merged every pull request except Dependabot's, usually without reading the diff ([0013](0013-review-by-the-other-vendor.md), [0015](0015-roles-and-rhythm.md)).
- The maintainer's attention is the scarcest resource ([0016](0016-a-lighter-rhythm.md)). Pull requests waited for a merge that added no check of its own, and the maintainer lost track of why they were open.
- Builders took `ready` issues by themselves because nothing moved when the maintainer wasn't in a session. The maintainer now works through a Claude project, which runs several pieces of work in the cloud at once and knows what was discussed and what else is running. A builder knows neither.
- With work in parallel, documents change at different speeds and can start to contradict each other. The weekly docs check was made for one change at a time.
- What the maintainer alone can add is a test on the real robot, and the project's direction.

## Decision

The maintainer agreed to all three parts on 2026-12-30.

### Who merges

- **Agents may open draft pull requests without asking.**
- **Changes to tools and documents are merged without the maintainer** once the checks and Codex's review pass.
- **Anything that changes what the robot does or touches safety** stays a draft until its robot test passes, and the maintainer merges it.
- **Decisions about direction** stay with the maintainer.

### Where work starts

- **Work starts in the maintainer's Claude project.**
- **The builder is paused, not deleted.** We look again at the end of January 2027 to see whether we missed it.
- **The `ready` label stays as the queue** of tasks the maintainer has agreed to. The label starts nothing by itself: the project works through the queue when the maintainer asks, for example overnight, and skips what clashes with other work.

### How the documents stay in step

- **The docs check also runs after a big wave of merges,** not only on Sundays. The maintainer's Claude project starts it.
- **The playbook and the journey log stay.** The steward keeps both up to date each week, from what actually happened.

## How we read the edge cases

These are the agents' reading of the merge rule, not the maintainer's words. The maintainer can change any of them.

- Code on the computer that makes the robot move, or that flashes it, counts as robot work.
- So does a pull request that mixes robot work with tools or documents.
- If Codex hasn't reviewed the pull request, or its findings are still open, it isn't ready to merge.
- A document that sets a requirement, a rule or a direction is merged only after the maintainer has made that decision.

## Consequences

- An agent's mistake in a tool or a document can reach `main` without the maintainer seeing it. That's accepted: a revert undoes it, and nothing on the robot changes.
- Dependabot's pull requests keep their own rule in `AGENTS.md`.
- The scheduled agents still don't merge. An interactive session merges their tool and document changes. The project's sessions count as interactive sessions.
- Agents can't switch off the builder's scheduled task, so the maintainer does. Until then, a builder that starts stops at once, because its instructions say so.
- If nobody asks for the queue, it waits.
