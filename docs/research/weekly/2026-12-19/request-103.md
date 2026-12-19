# Request #103: process over agents, an AI check-up, and the review gap

Part of the [weekly research report of 2026-12-19](../2026-12-19.md), by the researcher (decision 0015). Sources were read on 2026-12-19.

Read 2026-12-19. Labels: **verified** means I opened the source or ran the command; **inference** means my reasoning from verified facts; **unverified** means I could not open the source. openai.com, developers.openai.com and agents.md don't resolve from this cloud session, so every OpenAI claim below is unverified. Allow those hosts and the next run can check them.

## 1. Process over agents

**What Anthropic said (verified):**
- *Building effective agents* (2024-12-19): "the most successful implementations weren't using complex frameworks or specialized libraries. Instead, they were building with simple, composable patterns." It also advises "finding the simplest solution possible, and only increasing complexity when needed", and to "invest just as much effort in creating good agent-computer interfaces (ACI)" as in prompts. [1]
- *Effective context engineering* (2025-09-29): the goal is "the smallest possible set of high-signal tokens", and "smarter models require less prescriptive engineering". [2]
- *Agent Skills* (2025-10-16): "Instead of building fragmented, custom-designed agents for each use case", "anyone can now specialize their agents with composable capabilities". A 2025-12-18 update adds: "We've published Agent Skills as an open standard for cross-platform portability." [3]
- *Claude Code best practices* (docs page, undated): instructions in `CLAUDE.md` and skills are non-deterministic, while hooks, deny rules and CI are deterministic. "If something has to happen every time, make it a hook, a deny rule, or a managed setting. `CLAUDE.md` is for guidelines". On skills: "only write down what Claude can't find on its own". The page also warns: "keep the enforced set small". [4]

**What OpenAI said (unverified):** a search result lists the post "Harness engineering: leveraging Codex in an agent-first world" (dated 2026-02-11 in the result). I could not open it, so I quote none of it. Whether AGENTS.md is an open format that many tools read is also unverified here.

**Where it holds (inference):** in all four Anthropic sources the effort goes into instructions, tools, checks and the loop around the model, not into new agents. That fits a project like this one: one model writes the code, plain-text instructions sit in the repo, and CI and robot tests are the gates. It holds less where a task needs a capability that no instruction can add, such as seeing the robot. Robot tests stay the gate there, as decision 0013 already says. I found no measured study that compares "custom agents" with "better process" (**unverified** either way). METR's developer-productivity study and the DORA 2025 report are on hosts I didn't try.

**How the repo compares (verified from the repo):**
- **Already in line.** Each scheduled agent is a plain markdown file in `docs/agents/`, and "its scheduled task only points there" (decision 0015). Rules are shared in `AGENTS.md`, which Codex also reads (decision 0013). Swapping a model means pointing a different harness at the same files. That is the model-agnostic setup the request asks for.
- **Size.** `AGENTS.md` has 109 lines and 1,669 words, and every session loads it. The "Docs check" section (6 steps) and the Dependabot procedure are procedures, not rules. Source [4] says that kind of content belongs in a skill (inference).
- **A skill that isn't there.** `docs/agents/README.md:12` and `steward.md:34` say the orchestrator uses "the `make-ready` skill", but the repo has no `.claude/` folder and no `SKILL.md` anywhere. If the skill exists, it lives only in the maintainer's account, which goes against the rule that "a change to how an agent works is a pull request" (0015). The skill might exist outside the repo; that part is **unverified**.
- **Hooks.** The only hook is `.githooks/pre-push`. It needs `git config core.hooksPath .githooks` (`docs/tools.md:10`), so fresh cloud clones probably don't run it (inference). The GitHub ruleset covers the same rules anyway.

**What to move (inference, for the maintainer to decide):**
- *Into skills* in `.claude/skills/`, plain `SKILL.md` files: `make-ready`, `docs-check` (the AGENTS.md section), `status-brief` and `dependabot-review`. AGENTS.md keeps a one-line pointer to each.
- *Into hooks or CI:* only zero-exception rules that a script can decide. Examples are "no `delay()` in units" and the T8 flash/RAM limits, if CI doesn't check them yet. Keep the set small, as [4] warns.
- *Keep:* `docs/agents/*.md` as they are. They already are the "process, not custom agent" form.
- *Drop:* nothing yet. The data from #106 is the evidence for cutting anything.

## 2. A recurring check-up of how we use AI

**Practice (verified):** Anthropic's *Demystifying evals for AI agents* (2026-01-09) advises reading real runs: "You won't know if your graders are working well unless you read the transcripts and grades from many trials." It suggests starting small: "20-50 simple tasks drawn from real failures is a great start." It also ties evals to switching models: "Evals also shape how quickly you can adopt new models." [5]

**Inference:** the project already gathers the raw data. Issue #106 logs one line per agent run. Codex's findings and the answers to them sit on every pull request, and decision 0013 planned to "count how many of its findings were real". What's missing is someone who reads that data on a schedule and turns failures into changes in `docs/agents/`. A small regression set fits that need: past real failures such as the unanswered comment on #99 and the post-merge commits in #108, rechecked each week.

**Own role or steward? (inference):** make it part of the steward. Decision 0015 already gives the steward "Flow" and "resource use". It also says the steward and researcher "cost the most", and that their scope is cut first, so a sixth agent would cut against that. Add one section, "How we use AI", to `docs/agents/steward.md`:
- runs per agent, from #106;
- Codex findings: right, wrong, or left to the maintainer;
- review comments left unanswered or unfixed;
- one proposed change to an agent file, as a pull request.

Once a month, the maintainer and orchestrator hold a short retrospective on those lines and record lessons in `docs/playbook.md`. I found no established, cited practice of an "AI doctor" role (**unverified**).

## 3. Codex comments that nothing acts on

**The gap is real (verified with `gh api`):** on #99, Codex's last comment (id 4969157861, P2: the researcher should use the `decision` label) came at 21:05:17 UTC on 2026-12-17. The pull request merged at 21:09:06, and the comment has no reply. The fix never reached `main` either: `docs/agents/researcher.md:35` still says to open issues labelled `research`.

**The review responder exists and has run (verified):** `docs/agents/review-responder.md` defines it, fired by review events plus a daily sweep at 23:00 Berlin time. On #106 it logged one run, at 21:41–21:42 UTC on 2026-12-17. It fixed #113 in c5c9ea4 about 40 s after Codex's comment, and on #110 it stopped after two rounds and asked the maintainer, as the rules say. On the four open pull requests, every Codex inline comment has a reply, except #110's third-round P1, which is waiting for the maintainer. Sweeps that find nothing don't log, so I can't tell from #106 whether the daily sweep has run since. Whether the trigger is an event or was started by hand is **unverified**: the timing points to an event (inference).

**The options:**

| Option | Cost | What can go wrong |
|---|---|---|
| A. Cloud task on review events, plus a daily sweep (in place) | One session per review. Most cost little: the logged run read 3 files. | Its replies post under the maintainer's account, so they look like human answers (verified: every reply's author is the owner's account). A review on an already-merged pull request is skipped, because the responder only lists open ones: that is exactly #99's case (inference). Fix-and-push can loop with Codex re-reviews until the two-round limit. |
| B. Codex fixes its own findings (a "fix that feedback" comment) | Uses Codex's quota, not Claude's | **Unverified**: I couldn't open OpenAI's docs to confirm the feature or how it works. It would also break decision 0013's split, since the reviewer would be writing the code. |
| C. The steward catches it weekly | Already in `steward.md` ("whether every comment was answered") | Up to 7 days late. It reports but doesn't fix, which is the slowness 0015 set out to remove. |

## Recommendation

1. **Keep A and close its two holes.** Have the review responder's sweep also read comments on pull requests merged in the last 7 days, and open a follow-up issue for each unanswered one. Have the steward (C) report what A missed, as a backstop. Open an issue now for the #99 comment, which is still unfixed. Don't adopt B until its docs can be read and checked.
2. **Move procedures into repo skills** (`make-ready`, `docs-check`, `status-brief`, `dependabot-review`) under `.claude/skills/`, and shorten `AGENTS.md` to rules and pointers. Add hooks only for zero-exception, script-checkable rules. Keep `docs/agents/`.
3. **Add a "How we use AI" section to the steward,** not a new role, using #106 and the review data, plus a monthly retrospective whose lessons go into `docs/playbook.md`. Revisit after #106's week closes on 2026-12-24.

Each is a trade-off between cost and coverage, so it's the maintainer's call. The evidence above is from Anthropic only: let the next research run open the OpenAI, METR and DORA sources before the decision is final.

## Sources
1. Anthropic, "Building effective agents", 2024-12-19. https://www.anthropic.com/engineering/building-effective-agents (read 2026-12-19)
2. Anthropic, "Effective context engineering for AI agents", 2025-09-29. https://www.anthropic.com/engineering/effective-context-engineering-for-ai-agents (read 2026-12-19)
3. Anthropic, "Equipping agents for the real world with Agent Skills", 2025-10-16, updated 2025-12-18. https://www.anthropic.com/engineering/equipping-agents-for-the-real-world-with-agent-skills (read 2026-12-19)
4. Claude Code docs, "Best practices for Claude Code", undated. https://code.claude.com/docs/en/best-practices (read 2026-12-19)
5. Anthropic, "Demystifying evals for AI agents", 2026-01-09. https://www.anthropic.com/engineering/demystifying-evals-for-ai-agents (read 2026-12-19)
6. GitHub API, read-only: issue #106 comments; review comments on pull requests #97, #99, #110, #113, #114; issue #108 (read 2026-12-19)
