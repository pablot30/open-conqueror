# open-conqueror

Open-source software for the ELEGOO Conqueror tank, rebuilt from scratch through AI-driven development. Start with `docs/vision.md`, `docs/roadmap.md` and `docs/architecture.md`.

## Current stage

Stage 2, in increment 3. Increment 1, the walking skeleton, passed its robot tests on 2026-11-12, and increment 2, sensors and status, on 2026-11-20 (`docs/test-reports/`). In increment 2, T3 passed by judgement and was reassessed as passed on 2026-12-17, once it was relaxed to 2 cm or 2%; F15 and S4's watchdog reset aren't covered yet. The architecture is agreed (`docs/architecture.md`, decision 0008), and the repo matches it. Increment 3, the modes, is under way: moves by angle and line tracking passed their robot checks on 2026-12-29. We build in small increments that each run on the robot, and add tools and process only when an increment needs them. See `docs/decisions/0006-walking-skeleton-first.md` and the build order in `docs/requirements.md`.

## Rules

- **Stock hardware first.** Don't propose hardware changes until stage 5, unless a decision at hand depends on one. See `docs/decisions/0001-stock-hardware-first.md`.
- **No vendor files.** Never add ELEGOO's code, manuals or firmware to this repo, and never modify a local copy of the kit. Describe hardware facts in our own words.
- **Say how you know.** Hardware facts state their source and whether they were measured on a robot.
- **Requirements.** `docs/requirements.md` defines the first goal, with IDs that issues, tests and commits refer to. The stock robot is a starting point, not the target: keep what's good, improve it, add our own, and don't reproduce stock bugs. See `docs/decisions/0014-our-own-modes.md`.
- **Novelties.** When something we create looks new, propose it in an issue labelled `novelty`, saying what was searched. It gets a page in `docs/novelties/` only after the maintainer approves. See `docs/novelties/README.md`.
- **Record what matters.** Decisions go in `docs/decisions/`, and technical lessons in `docs/notebook/`. Lessons about how to run the project go in `docs/playbook.md`, and milestones and memorable moments in `docs/journey.md`.
- **The robot is physical.** Don't flash it or run its motors without the maintainer's OK. Before any step where the maintainer touches or watches the robot, say which part and where it is, what will move and for how long, what to do and when, and what to watch for.
- **Done means tested where it could fail.** Work that can only fail on the computer, such as replaying a recording, is done once it's *verified*: tested there with real data, which agents can do alone. Work that depends on the robot is done once it's *validated with the robot*. Firmware always is. A live view can merge when verified, and is validated the first time it runs with the robot connected. Say which of the two a change has reached.
- **People and agents.** Every tool gets commands that run without a prompt, readable output for people and JSON for agents. See `docs/vision.md`.
- **Units.** Firmware is built from self-contained units, each with its README, version, changelog, `src/` and `tests/`. See `docs/architecture.md`. Work still to do on a unit is a GitHub issue with its `unit:<name>` label (`part:conq` and `part:camera` for those two), never a list in the repo.
- **Public sources.** Practices borrowed from automotive, aerospace or elsewhere come from public standards, cited, with our own names.
- **Cross-platform.** Everything must work on macOS, Linux and Windows. Use each language's path APIs and avoid bash-only scripts.
- **No secrets.** Wi-Fi credentials and personal data stay out of the repo.
- **Keep computers clean.** Install with the system package manager or a project virtual environment, and only when a step needs it. List every tool in `docs/tools.md` with how to remove it, and remove what we stop needing.

## Roles and rhythm

These roles share the work, as decisions 0015, 0016 and 0017 set out (`docs/decisions/0015-roles-and-rhythm.md`, `docs/decisions/0016-a-lighter-rhythm.md`, `docs/decisions/0017-who-merges-what.md`). The scheduled agents' instructions are in `docs/agents/`. The orchestrator's routines are Claude Code skills in `.claude/skills/`: `session-start`, `make-ready`, `robot-session` and `docs-check`. A `SessionStart` hook in `.claude/settings.json` runs `python scripts/dev.py status`, so each session starts with the facts. Agents without skills read the same files as plain instructions.
- the **maintainer**, who decides;
- the **orchestrator**, the interactive session. Work starts here, usually in the maintainer's Claude project, which runs several sessions at once;
- the **steward**, on Sundays, which also keeps the playbook and the journey log up to date;
- the **researcher**, when a "Research request:" issue is open;
- **builders**, which took `ready` issues by themselves, paused since 2026-12-30;
- a **review responder**, which answers Codex's review comments.

- **Start each interactive session with a status brief,** before other work. Cover:
  - what reached `main` since the last session;
  - the latest steward report, and any new research;
  - open `decision` issues;
  - draft pull requests waiting for a robot check;
  - what you propose to do next.
- **Decisions with trade-offs belong to the maintainer.** Open an issue labelled `decision`. Give the options, the verified evidence for each with its source, what isn't known, and a recommendation. Never fill a gap with a guess.
- **`ready` issues** are the queue of agreed tasks. They have acceptance criteria. The label starts nothing: the orchestrator works through the queue when the maintainer asks, and skips what clashes with other work. Label an issue `ready` only when the maintainer has agreed to its scope.
- **Once a month, look back at how we use AI.** The orchestrator brings what went wrong in the steward's last reports, and agrees with the maintainer what to change in `docs/agents/`. Lessons go in `docs/playbook.md`.
- **Robot sessions are planned.** Gather the checks of every draft pull request into one plan for the maintainer.

## Git

- Commit to work branches, push them and open draft pull requests without asking (decision 0017).
- Every piece of work has a GitHub issue. Small docs fixes share one: they go into the steward's weekly pull request, whose issue covers the whole batch. Branches are named `<type>/<issue>-<short-description>`, pull requests close their issue with `Closes #<number>`, and commit messages and pull request titles follow Conventional Commits. See `docs/decisions/0009-issues-branches-and-commits.md`.
- Work on short branches with pull requests. Who merges depends on the risk (`docs/decisions/0017-who-merges-what.md`):
  - **Tools and documents:** the agent merges, without the maintainer, once CI passes and Codex has reviewed with no findings left open.
  - **Robot work,** meaning anything that changes what the robot does or touches safety: the maintainer merges, after its robot check. Code on the computer that moves or flashes the robot counts, and so does a mixed pull request.
  - **Direction:** a change that sets a requirement, a rule or a direction needs the maintainer's decision first.
- Dependabot's pull requests: at the start of a session, ask Codex to review each one (a local Codex session, or an `@codex review` comment, since Codex skips bot pull requests on its own). Merge it when the review is clean and CI passes, and close any that another one replaces.
- Keep the issue's checklist true. Tick a box when its pull request merges or its robot test passes, and link the result (a pull request comment or log) on the issue. A result that only lives in a pull request comment or `build/` is invisible to the next session.
- When a pull request builds on another, update it from `main` as soon as the first is merged. Never rename a branch that has an open pull request: GitHub closes the pull request.
- Never force-push, push to `main` directly, or delete `main` or a `release/` branch. `main` changes only through merged pull requests. A GitHub ruleset enforces this, and `.githooks/pre-push` catches mistakes before they reach GitHub.
- Delete work branches once they're merged, locally and on GitHub, so only live work is left.
- Commits use a GitHub noreply address.
- The other vendor's model reviews every pull request: Codex when Claude wrote it, and the other way round. Answer every review comment with a commit or a reason, and stop after two rounds to ask the maintainer. See `docs/decisions/0013-review-by-the-other-vendor.md`.
- A pull request carries one whole feature, from its logic to its robot test, whatever its size. If it changes what the robot does, it has the label `needs-robot` and stays a draft until its robot check passes and is recorded on it, and the maintainer merges it (decisions 0012, 0015 and 0017).

## Code Review Rules

For the reviewer of a pull request. Flag a change that breaks any of these:

### Safety

- Only the `safety` unit decides what the motors do. Every source of commands (the computer, the IR remote, the MODE button, modes) goes through it.
- A stop holds until a deliberate new command: a neutral `{D,0,0}`, then drive (S1, S5). Drive commands still expire after 300 ms (S3).
- Nothing blocks the 10 ms frame (T1, T2): no `delay()`, busy waits or polling loops in units. One exception, decided by the maintainer on 2026-12-31: a device unit may wait for a transfer with its chip if a time limit of at most 1 ms ends the wait, and its README says why it waits.

### Limits

- The UNO firmware stays within T8: at most 80% of flash and at least 512 bytes of RAM free. No dynamic memory (`new`, `malloc`, `String`) on the UNO.

### Tests and traceability

- Tests check behaviour, would fail if the code were wrong, and name the requirement IDs they cover.
- A unit whose code changes gets a new version in its `library.properties`, and an entry in its `CHANGELOG.md` that says what changed, why, and which robot test backs it. `conq`, the camera board and the dongle have one changelog each (decision 0012). A change to comments alone needs neither (decision 0019).
- A change to the messages between the robot and the computer gets a new protocol version, and older recordings stay readable (`firmware/README.md`, "Changing a message"). `dev.py protocol` checks the first part.
- In the units `dev.py apidocs` lists, interface comments follow `docs/coding.md` and match the code. A missing `@pre` is a finding, since no tool can catch it.

### Security and privacy

- Bytes from outside (the robot, a network, a file) are untrusted: lengths and memory are bounded, and nothing reaches a terminal, shell or path unescaped.
- Code that listens or connects over a network says what it talks to and why; nothing listens on more than it needs.
- Setup steps that join a network say how the computer stays protected (firewall, sharing, routes).
- No personal data in code, docs, logs, commit messages or pull request text: names, emails, network names, MAC addresses, chip IDs, home paths.

### Dependencies

- A new or updated dependency is still needed; say so if the project could drop it.
- It comes from the official source, and breaking changes in its release notes don't affect our code, workflows or supported systems.
- Pins and current docs that it makes wrong (versions in `scripts/dev.py`, other workflows, setup steps) change with it. Dated records stay as they are.

### Docs and the repo

- Hardware facts say how they're known, and whether they were measured on a robot.
- Docs that the pull request touches, or that describe code it changes, still match the code.
- No ELEGOO code, manuals or firmware; no secrets, Wi-Fi credentials or personal data.

## Docs check

The docs drift, and review only sees the docs a pull request touches. The docs check looks at all of them on `main`. The steward runs it every Sunday (decision 0015). The orchestrator also runs it after a big wave of merges, such as when everything that waited for a robot test has landed (decision 0017), and before each increment's test report and each release candidate. When asked to "run the docs check":

1. **Update `main`.** If no commit has reached `main` in the last eight days, stop and report "nothing changed".
2. **Run `python scripts/dev.py docs`** and fix what it reports: broken links and anchors, unknown requirement IDs, records missing from their folder's index, decision numbers, unit folders without their files.
3. **Read the docs for what a script can't see:** pages that contradict each other or the code and CI, statements that were true and no longer are (the current stage, what's private, what "waits"), "later" lists whose trigger has happened, and breaks of the Writing rule below. Quote both places, with file and line.
4. **Fix current docs; flag records.** The vision, roadmap, requirements, architecture, playbook, tools list, this file and the READMEs describe today, so fix them. Decisions, notebook entries, research reports and test reports are dated records: leave them, and only flag a missing "replaced by" note.
5. **Open one small, docs-only pull request** with the fixes, and an issue for anything the maintainer must decide. No findings, no pull request. If last week's docs-check pull request is still open, add to it rather than open a second.
6. **Say what wasn't covered:** list the open pull requests, since their docs aren't on `main` yet. Nobody can be asked during a scheduled run, so questions go in the pull request or an issue.

## Writing

Keep docs short and in plain English, and write them for someone who found the repo today.
