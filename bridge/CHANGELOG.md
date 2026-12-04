# Changelog

## 0.1.1

- Questions from Claude (`AskUserQuestion`) are no longer sent to the device as a Yes/No permission request — a yes/no cannot answer them. The device gets an "asks" notification with the question text and the terminal keeps the dialog.
- Project and file names from Windows paths are shown correctly when the bridge runs on Linux or macOS (and the other way round).
- Package metadata: repository, homepage, issues.

## 0.1.0

- First release: `setup` / `uninstall` / `status`, pairing over Wi-Fi, limits from `statusLine` (your own status line keeps working), sessions and mode, permission requests with "Always" rules, notifications, task plan, daily stats from Claude Code logs.
