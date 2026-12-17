# 0015: Roles and a weekly rhythm for working with AI agents

**Date:** 2026-12-17. **Status:** accepted. Adds to [0012](0012-versions-and-a-stable-main.md) and [0013](0013-review-by-the-other-vendor.md).

## Context

The maintainer and Claude reviewed how the project runs on 2026-12-17, after a month with no work on `main`. The processes protect each change, but nothing watches the project as a whole:

- No one checks regularly whether the work still serves the [vision](../vision.md), which decisions deserve a second look, or what new tools and methods could help. The weekly docs check compares texts only, and it stopped running in December.
- Work stops when the maintainer is away. One interactive session plans, builds, tests and documents, and its context fills up.
- The maintainer merges every pull request but can't read every diff. Codex's reviews happen, but their results aren't visible.
- A feature split into layers to stay under 400 lines put robot behaviour on its way to `main` before its robot check ([#97](https://github.com/pablot30/open-conqueror/pull/97)).

The project is also how the maintainer learns to work professionally with AI, so the way of working is part of what it builds. The plan in use has cloud scheduled tasks: one built [#63](https://github.com/pablot30/open-conqueror/issues/63) in November, and the docs check ran three times.

## Decision

### Five roles

| Role | Who | Does | When |
|---|---|---|---|
| **Maintainer** | The person | Sets the direction, makes the hard trade-offs, runs the robot tests | When they work on the project |
| **Orchestrator** | The interactive Claude session | Opens each session with a status brief, plans, hands out work, prepares robot test sessions | Each session |
| **Steward** | A cloud scheduled task | Checks the project against its vision and rules, measures how the work flows, runs the docs check, updates the status, opens issues | Sundays, 07:00 Berlin time |
| **Researcher** | A cloud scheduled task | Searches papers, community posts, similar projects and new tools, and reports what could change the project | Saturdays, 22:00 Berlin time |
| **Builders** | Cloud sessions, one per issue | Build one whole feature from a `ready` issue and open a draft pull request | Started when an issue is labelled `ready`, plus a nightly sweep; at most three at once |

Codex stays the reviewer of every pull request ([0013](0013-review-by-the-other-vendor.md)). A **review responder**, a cloud task that starts when a review is submitted and sweeps once a day, fixes or answers each Codex comment within the two-round limit, so reviews don't sit unanswered. The steward's report lists each review's result, so the maintainer sees them.

### Decisions stay with the maintainer

Agents decide what has a traceable answer. A choice between trade-offs that facts don't settle, or that depends on experience, money or taste, goes to the maintainer as an issue labelled `decision`. That issue gives the options, the verified evidence for each with its source, what isn't known, and a recommendation. Nothing in it is guessed.

### Labels

- `ready`: agreed, with acceptance criteria. Adding the label starts a builder. The steward proposes candidates and prepares their context, and the orchestrator adds the label with the maintainer.
- `decision`: waits for the maintainer.
- `research`: a proposal from the researcher, to keep, study further or drop.

### Pull requests

- **One pull request per whole feature,** from the logic to the robot test, whatever its size. The 400-line guideline of 0013 no longer applies.
- **A pull request that changes robot behaviour stays a draft until its robot check passes** and is recorded on it, as [0012](0012-versions-and-a-stable-main.md) asks. The orchestrator gathers the checks of all draft pull requests into one robot session plan.
- **Small docs fixes** go into one pull request a week, the steward's, with one issue for the whole batch rather than one each. That keeps CI's rule that every pull request closes an issue.

### The week

1. Saturday night, the researcher answers every open research request and publishes its report.
2. Sunday morning, the steward reads the repo, the report and the week's activity, and publishes the status.
3. Sunday, the maintainer spends up to an hour on the status and the `decision` and `research` issues.
4. During the week, each session starts with the orchestrator's brief, and builders work on `ready` issues.

## Consequences

- The weekly docs check becomes part of the steward, and its old scheduled task stays off.
- Resources are watched: the steward's report counts sessions and pull requests, and how much of the plan's limit was used. After two or three weeks the maintainer decides whether to change plan.
- Each scheduled agent's instructions live in [`docs/agents/`](../agents/README.md), and its scheduled task only points there. Changing how an agent works is a pull request, reviewed like code.
- The researcher and the steward cost the most. If their reports aren't read or acted on, we cut their scope before anything else.
