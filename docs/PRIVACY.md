# Privacy

Workbench 3D collects nothing. It runs entirely on your computer, has no account, and contains no code
that opens a socket or fetches a URL: it never contacts this project's servers or anyone else's. There
is no telemetry, no analytics, no crash reporting, no licence check and no update check.

This page exists because the [SignPath Foundation](https://signpath.org) asks projects to state what
they do with a user's data. The answer is that no data leaves the machine.

## What stays on your computer

| What | Where it lives | Why |
|---|---|---|
| Project files (`.wb`) | wherever you save them | your work |
| A recovery copy, `<project>.wb.bak` | beside the project, replaced at each autosave | the version before the last background write, so an autosave cannot lose work. Manual saves do not create one |
| Recent projects, up to eight full paths | the per-user settings file | the recent list on the start window |
| Preferences: camera speeds, display toggles, theme, pointer device and swipe action, autosave interval and its notification, interface language, tool shortcuts | the same settings file | the application remembers your setup |
| Thumbnails of recent projects, named by a hash of the project path | the per-user cache directory, under `previews/` | the pictures on the start window's cards |

The settings file is the one Qt derives from the application name: on Windows the registry key under
`HKEY_CURRENT_USER\Software\Workbench`, on Linux `~/.config/Workbench/Workbench.conf`. The cache
directory is that platform's own per-user cache (`%LOCALAPPDATA%` on Windows, `~/.cache` on Linux).

None of it is transmitted anywhere, and none of it is read by anything but the application.

## Removing it

- Delete the project file and its `.wb.bak` to remove a drawing.
- Use the start window to remove a recent entry, or delete the settings file to forget all of them.
- Delete the `previews/` folder to drop the thumbnails.
- Preferences can be reset from the Preferences dialog; deleting the settings file resets everything.

## Downloads

The releases are hosted by GitHub. Opening the download page is a request to GitHub, made by your
browser, and is covered by [GitHub's privacy statement](https://docs.github.com/en/site-policy/privacy-policies/github-privacy-statement),
not by this project. The application you download from there makes no such request.

## Changes and contact

This page describes the current release; if a future version ever sends anything anywhere, it will be
documented here and switchable off before it ships. Questions and corrections belong in the issue
tracker: <https://github.com/GanPB/workbench-3d/issues>.

Last updated: 8 December 2026.
