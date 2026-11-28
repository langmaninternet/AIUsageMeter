# CLAUDE.md

All shared project conventions live in AGENTS.md (common to every AI agent):

@AGENTS.md

## Notes specific to Claude Code

- Design first: if asked to write code for a part the docs do not yet design, propose a docs update first.
- Claude Code is both a development tool and **a provider the app tracks**. When you need to verify Claude Code's data formats (`~/.claude/projects/**/*.jsonl`, credentials, usage endpoint), only read, and **never print token contents to output**.
- **You may commit and push on your own** after each complete unit of work, without asking again. This is a standing instruction from the user; the detailed rules are in [Automatic commit & push](AGENTS.md#automatic-commit--push).
- All docs, code comments, UI text and commit messages are written in English.
