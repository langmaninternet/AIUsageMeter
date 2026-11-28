# 03. Providers

Each AI CLI is an `IProvider`. The table below summarizes the known data sources. **These are all unofficial formats/endpoints and must be re-verified on a real machine before coding**, with the CLI version recorded in the "Verified" section.

## Summary

| Provider | Limit windows | Official data source | Fallback source | Primable? |
|----------|---------------|----------------------|-----------------|-----------|
| Claude Code | 5h (from the first message), weekly, weekly per model | OAuth usage endpoint ✅ | `~/.claude.json` cache ✅, then self-computed from `~/.claude/projects/**/*.jsonl` | ✅ `claude -p` |
| Codex CLI | 5h (primary), weekly (secondary) | `wham/usage` endpoint ✅ | `rate_limits` events in session JSONL ✅ | ✅ `codex exec` |
| Gemini CLI | Daily (resets at a fixed time) | ⚠️ needs verification | Count requests in local logs/telemetry | ❌ no benefit |
| GitHub Copilot CLI | Monthly (premium requests) | ⚠️ needs verification (GitHub API) | — | ❌ no benefit |

"Priming has no benefit" means the reset lands at a fixed scheduled time; sending `hi` early cannot move the reset time.

## Claude Code

**Install detection:** the `~/.claude/` folder exists or `claude` is on the PATH.

**Credentials (read-only):**
- Windows/Linux: `~/.claude/.credentials.json`, object `claudeAiOauth` containing `accessToken`, `refreshToken`, `expiresAt` (**epoch milliseconds**), `refreshTokenExpiresAt`, `scopes[]`, `subscriptionType` (e.g. `pro`, `max`, `team`), `rateLimitTier`, `accountUuid`, `organizationUuid`. ✅ verified (Win).
- macOS: Keychain, service `Claude Code-credentials`. ⚠️ needs verification of the service name.
- Expired token: **no automatic refresh** (to avoid overwriting the CLI's credentials). Show the state "Open Claude Code to refresh the login". May be revisited later.

**Primary source: OAuth usage endpoint** ✅ verified
- `GET https://api.anthropic.com/api/oauth/usage`, header `Authorization: Bearer <token>`, `anthropic-beta: oauth-2025-04-20`. Returns HTTP 200 + JSON.
- Usable fields: `five_hour`, `seven_day`, `seven_day_opus`, `seven_day_sonnet` (may be `null`), each an object `{ "utilization": 50.0, "resets_at": "2026-11-28T07:50:00.668350+00:00", … }`. `utilization` is a % (0..100), `resets_at` is ISO 8601 with fractional seconds (microseconds) and an offset.
- The response has many other fields (`extra_usage`, `limits[]`, `spend`, many internal code-named fields that are always `null`). The parser **reads only the 4 fields above and ignores every unknown field**; a `null` field means the window does not apply.
- `limits[]` (`kind`: `session`/`weekly_all`, `percent`, `resets_at`, `is_active`) is a duplicate in array form; not used yet.
- **Call cadence** (learned from JProject): every 5 minutes after a success or when there is no token; on errors (network, 401, 429, 5xx) wait 5, 10, 20, 40, then 60 minutes. Pressing "Refresh" calls immediately but at most once per minute. HTTP 429 has been seen when calling once per minute (Claude Code and other apps also call this endpoint).
- Only use a token with > 60 seconds of validity left.
- Data folder: `$CLAUDE_CONFIG_DIR` if set, otherwise `~/.claude` (credentials, `projects/`); the `.claude.json` file is at `$CLAUDE_CONFIG_DIR/.claude.json` or `~/.claude.json`.

**Fallback source 1: `~/.claude.json` cache** ✅ verified (as used by JProject)
- Claude Code itself writes `cachedUsageUtilization = { "fetchedAtMs": …, "utilization": { "five_hour": {…}, "seven_day": {…} } }` (same shape as the endpoint response) whenever it reads usage. No network needed; freshness is given by `fetchedAtMs`.
- `oauthAccount` gives a more accurate plan name than `subscriptionType`: `organizationType` (`claude_team`) + `seatTier` (`team_standard`) → "Team Standard"; `userRateLimitTier` ending in `5x`/`20x` → "Max 5x"/"Max 20x". Email and name are never read/displayed.
- The app uses the **newer** of the live answer and the cache. A window whose `resets_at` has passed is treated as reset.

**Fallback source 2: local JSONL** (no network needed, confidence `Estimated`)
- `~/.claude/projects/<project-slug>/<session-id>.jsonl` (and `…/<session-id>/subagents/*.jsonl`): each line is an event; lines with `"type":"assistant"` have `timestamp` (ISO 8601, UTC, milliseconds), `message.id`, `message.model` and `message.usage` (`input_tokens`, `output_tokens`, `cache_creation_input_tokens`, `cache_read_input_tokens`). ✅
- **One message is written as several lines** (one line per content block, same `message.id`, same `usage`). When summing tokens you must **dedup by `message.id`**.
- JSONL only sees activity **on this machine**; the 5h quota is also consumed by the claude.ai web/app and other machines, so self-computed figures are always only estimates.
- Reconstructing the 5h window: sort events by time; a new window starts at the first event after the previous window expires. ⚠️ Needs verification whether the start time is rounded down to the hour.
- An exact % cannot be derived because the plan's absolute limit is unknown. Only tokens used and the estimated reset time are shown.
- Incremental reading: store each file's offset and read only newly appended data.

**Prime:** `claude -p "hi" --model haiku` (cheapest model), 60s timeout. Afterwards, call the usage endpoint again to record the actual `resets_at` (see the calibration section in [04-scheduler.md](04-scheduler.md)).

**Process:** `claude.exe` (native build) or `node` with a command line containing `@anthropic-ai/claude-code`.

## Codex CLI

**Install detection:** the `~/.codex/` folder (or `$CODEX_HOME`) exists.

**Primary source: live endpoint** ✅ verified (as used by JProject; also the source of `/status` in Codex)
- `GET https://chatgpt.com/backend-api/wham/usage`, headers `Authorization: Bearer <tokens.access_token>` and `ChatGPT-Account-Id: <tokens.account_id>` from `~/.codex/auth.json` (read-only). Only when `auth_mode` is ChatGPT and the JWT has > 60 seconds of validity left (read the `exp` claim, without verifying the signature). Never refresh the token automatically.
- Response: `{ "plan_type": "plus", "rate_limit": { "primary_window": { "used_percent": 100, "limit_window_seconds": 18000, "reset_after_seconds": 924, "reset_at": 1795854778 }, "secondary_window": {…} }, "credits": {…}, … }`. `reset_at` is epoch seconds.
- Same call cadence as Claude (5 minutes, back-off). The app uses the newer of the endpoint and session JSONL.

**Fallback source: session JSONL** ✅ verified
- `~/.codex/sessions/YYYY/MM/DD/rollout-*.jsonl`. Line `{"timestamp": "...Z", "type": "event_msg", "payload": {"type": "token_count", "info": {...}, "rate_limits": {...}}}`.
- `rate_limits` = `{ "limit_id": "codex", "primary": {...}, "secondary": {...}, "plan_type": "plus", "credits": {...}, … }`. `primary`/`secondary` = `{ "used_percent": 64.0, "window_minutes": 300, "resets_at": 1795854778 }` where `resets_at` is **epoch seconds** (older versions may use `resets_in_seconds`; the parser supports both: `resetsAt = timestamp_event + resets_in_seconds`).
- **There are events with a `limit_id` other than `"codex"`** (e.g. `"premium"`) with `primary`/`secondary` = `null`. Only accept events with `limit_id == "codex"` (or no `limit_id`) and a non-`null` `primary`.
- Classify windows by `window_minutes` (300 → 5h, 10080 → weekly), not by the `primary`/`secondary` names.
- Take the valid event with the newest `timestamp` across recent session files (by mtime). No need to read the whole history.
- The figures are only as fresh as the last Codex run. The UI shows "updated X minutes ago". If `resetsAt` has passed, the window is treated as reset (0%).

**Prime:** `codex exec "hi"` with the lowest model/reasoning effort. ⚠️ Needs verification of the model-selection flag.

**Process:** `codex.exe` or `node` with a command line containing `@openai/codex`.

## Gemini CLI ⚠️ needs research

- Data lives in `~/.gemini/`. The free tier/Code Assist quota counts requests per day (and per minute) and resets at a fixed time.
- Approach: count requests from local logs or local OpenTelemetry (if the user enables it). Display as `Estimated`.
- Prime is not supported.

## Adding a new provider

1. Create `Win/src/core/providers/<name>/` and implement `IProvider`.
2. Declare `capabilities()` (official figures? primable? which window kinds?).
3. Add fake fixtures to `Win/tests/fixtures/<name>/` and write parse tests.
4. Update the summary table above and the "Verified" section.

## Verified

| Provider | CLI version | Date | Notes |
|----------|-------------|------|-------|
| Claude Code | 2.1.332 (Win, VS Code extension) | 2026-11-28 | Credential file, OAuth usage endpoint, JSONL assistant events. Observed reset time exactly `07:50:00`: suspected rounding of the window start down to 10 minutes, **only 1 sample so far**, to be confirmed by calibration |
| Codex CLI | 0.171.0-alpha.13.2 (Win) | 2026-11-28 | `token_count.rate_limits`; `resets_at` in epoch seconds, no rounding observed (values differ by ±1 second between events). The `wham/usage` endpoint returns HTTP 200 |
| Claude Code | 2.1.332 (Win) | 2026-11-28 | `~/.claude.json`: `cachedUsageUtilization`, `oauthAccount` |
