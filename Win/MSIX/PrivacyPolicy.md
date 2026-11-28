# Privacy Policy — AIUsageMeter

Last updated: November 28, 2026

AIUsageMeter shows how much of the usage limits of the AI command-line tools on your PC (Claude Code and the Codex CLI) you have used, and when each limit resets. This policy describes exactly what the app reads, sends and stores.

## What the app reads on your PC

- Claude Code: the sign-in file `%USERPROFILE%\.claude\.credentials.json`, the settings file `%USERPROFILE%\.claude.json` (only the usage figures Claude Code caches there) and the session files under `%USERPROFILE%\.claude\projects\`. If you set `CLAUDE_CONFIG_DIR`, that folder is used instead.
- Codex CLI: the sign-in file `%USERPROFILE%\.codex\auth.json` and the session files under `%USERPROFILE%\.codex\sessions\`. If you set `CODEX_HOME`, that folder is used instead.
- The list of running programs, only to show whether these tools are currently running.

These files are opened read-only. The app never changes, copies or moves them. From session files it uses only time stamps, token counts and limit information, not the content of your conversations.

## What the app sends over the network

To get up-to-date figures, the app sends your existing sign-in token, only to the official usage service of the tool it belongs to:

- `https://api.anthropic.com/api/oauth/usage` (Anthropic), for Claude Code;
- `https://chatgpt.com/backend-api/wham/usage` (OpenAI), for the Codex CLI when you signed in with a ChatGPT account.

The request contains the token (and, for Codex, your account id from the same sign-in file) and asks only for usage figures. It is made about every five minutes, less often after errors. The answer is processed under the privacy policy of Anthropic or OpenAI. The app never refreshes, saves or shares your token, and never writes it to a log; it sends nothing to the developer of AIUsageMeter or to any other party.

## What the app stores

Your settings (which tools to track and whether to start with Windows) are kept in `%APPDATA%\AIUsageMeter\config.json`. When installed from the Microsoft Store, Windows may keep this file in the app's private storage instead. It contains no tokens and no conversation content. Usage figures are kept only in memory while the app runs.

If you turn on Start with Windows, Windows records that choice; you can turn it off from the app's menu or in Settings > Apps > Startup.

## What the app does not do

There is no AIUsageMeter account, no advertising, no analytics or telemetry, and no crash reporting. The app does not send any prompt to an AI service.

## Your control

Close the app or uninstall it at any time. Uninstalling removes the app and its private storage; the files of Claude Code and Codex are not touched. You can delete the settings folders above yourself.

## Contact and changes

For privacy questions, use the support contact on the app's Microsoft Store page. Do not send tokens or sign-in files. If the way the app handles data changes, this policy will be updated together with its date.
