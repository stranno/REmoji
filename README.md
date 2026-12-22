# REmoji

A lightweight, offline emoji, kaomoji and symbol picker for Windows 11,
with a retro terminal interface and a native Win32 / Direct2D / DirectWrite
frontend backed by Rust. No browser engine, .NET runtime, account, installer
or background service.

## Features

- **4,134 built-in entries:** the 3,782 fully qualified Emoji 15.1
  sequences and standalone components, plus 352 kaomoji, ASCII emoticons
  and symbols. Add custom text snippets locally.
- Embedded Fluent Emoji Flat and Twemoji artwork; Unicode text is pasted,
  not an image.
- Ranked frequently used, recent and pinned items in the default tab.
- Fast search with English names and selected Spanish keywords, keyboard
  navigation and scrollbars.
- Configurable global shortcut, cursor-centered placement, optional
  notification-area icon and opt-in start with Windows.

## Download and run

Download the Windows x64 ZIP from this repository's GitHub Releases page.
Extract the complete archive to a directory of your choice and run
`remoji.exe`. No elevation or separate runtime installation is needed.
The program runs in the notification area.

The official release ZIP is accompanied by a SHA-256 checksum. To compare it
with the downloaded file (PowerShell 5.1 or later; substitute the actual
ZIP filename):

```powershell
Get-FileHash .\REmoji-v1.0.3-windows-x64.zip -Algorithm SHA256
```

Compare the hash against the accompanying `.zip.sha256` file. This checks
integrity, not publisher identity. Current builds are not Authenticode
signed, and Windows SmartScreen may show a reputation warning. Obtain the
ZIP and checksum from the official release, verify them and do not disable
Windows security controls. Keep the included licenses and notices with any
redistribution.

To update, disable start with Windows first if you intend to change the
executable's path, select **Salir de REmoji**, replace the extracted files
and restart. Re-enable autostart if desired. Your settings are retained.

## Controls

| Key / action | Result |
| --- | --- |
| Ctrl+Shift+F11 (default fallback) | Open or hide |
| Type | Search immediately |
| Tab / Shift+Tab | Next / previous tab |
| Arrow keys / Page Up / Page Down | Navigate the grid |
| Mouse wheel / scrollbar | Scroll |
| Enter / click | Copy, hide and automatically paste if available |
| Ctrl+Enter | Copy only and hide |
| F2 | Pin / unpin |
| F10 / MENU | Open settings menu |
| Escape / click outside | Hide picker |

If the default shortcut is taken, REmoji attempts alternative function
keys. Change the active shortcut from the menu. REmoji also attempts to
register Win+. and Ctrl+Shift+Alt+Win+Space, but Windows reserves these
combinations on many systems. This is not a guaranteed replacement for
the Windows emoji key; the app does not intercept global keystrokes.

Launching `remoji.exe --show` opens the picker. Launching another instance
brings up the running picker. These entry points and the tray open are
clipboard-only; automatic paste requires opening with a registered hotkey.

The picker opens centered on the current pointer, constrained to that
monitor's work area at its DPI. The USADOS tab blends frequent, recent and
pinned items; searching from it spans all dictionaries. The other tabs
limit results to their own dictionary.

## Clipboard and compatibility

**Each selection replaces the current clipboard contents.** REmoji does
not save or restore the previous clipboard. Automatic paste is optional:
it attempts Ctrl+V only after an explicit selection and only when the
original hotkey target is the foreground window. Windows may block
activation or input into elevated applications; manual paste remains
available. No global keyboard hook, input injection loop or timer keeps
the picker open after selection.

The catalog stores Unicode sequences, so the receiving application's
font and Unicode support determine what is ultimately displayed. This
version targets Emoji 15.1, not newer Unicode releases. Its Spanish search
aliases are partial, not a complete CLDR translation; UI labels are
currently Spanish. Very high DPI may soften the raster artwork. Color and
monochrome system-font fallback modes are available from the menu.

Windows 11 x64 is the tested target. Windows 10, ARM64 and other platforms
are not certified; no claim of compatibility with every application or
accessibility configuration is made. REmoji is an independent project,
not affiliated with or endorsed by Microsoft, Unicode or Twitter/X.

## Settings and privacy

No account, network access, runtime downloads, telemetry or search logs.
REmoji stores preferences, custom entries, pinned items, selection counts
and last-used timestamps in:

```text
%APPDATA%\REmoji\settings.tsv
```

Usage keys are hex-encoded text, not encrypted. A temporary file is used
only when saving. Clipboard data may be retained or synchronized by Windows
clipboard history or other applications independently of REmoji.

For custom text, exit REmoji first and add a UTF-8 TSV line:

```text
custom<TAB>my text<TAB>name / search keywords
```

Replace each literal `<TAB>` with a real tab. The entry appears in EXTRA and
global search. Use single-line text without tabs. Do not edit the file
while REmoji is running.

Start with Windows is off by default. When enabled, REmoji sets the
per-user `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` entry named
`REmoji`. Disable **Iniciar con Windows** and exit before uninstalling.
Delete the extracted directory; optionally delete the settings directory
above to remove your history and preferences. There is no service or
driver to uninstall. If the tray icon is hidden, the shortcut still
opens the menu and allows you to exit.

## Performance

Direct2D software rendering is the default from 1.0.2. The embedded
color artwork and text-rendering code are unchanged. If needed for compatibility,
exit REmoji and run `remoji.exe --automatic-target` to select the previous
automatic (hardware-preferred) render target for that process.

Representative comparison from the tested 1.0.1 build on Windows 11 x64
(Ryzen 5 5500U, 12 logical processors, integrated Radeon graphics, 96 DPI).
Both runs used the embedded color atlas and Direct WIC loader, with 11
openings and approximately five minutes of runtime including idle time:

| Metric | Automatic | Software (1.0.2 default) |
| --- | ---: | ---: |
| Initialization | 24.75 ms | 23.18 ms |
| Private resident memory before first open | 3.08 MiB | 3.07 MiB |
| Private resident memory at report (hidden) | 39.29 MiB | 26.76 MiB |
| Total working set at report (hidden) | 67.93 MiB | 52.65 MiB |
| Private commit at report (hidden) | 44.46 MiB | 32.30 MiB |
| First opening | 113.24 ms | 74.39 ms |
| Reopening, atlas retained (10 samples, mean) | 13.86 ms | 13.85 ms |
| View change to fully painted page (median) | 12.91 ms | 1.85 ms |
| Paint total, excluding target creation (median) | 12.67 ms | 1.67 ms |
| Search/filter (mean) | 0.21 ms | 0.19 ms |
| Selection/copy/dispatch (mean) | 6.22 ms | 6.06 ms |

In the tested 0.1.7 build the executable was approximately 3 MB.
The render-target change does not add artwork or external dependencies.
The software path was selected because it reduced memory and CPU-side
paint latency on the tested machine. Hardware, driver and workload
differences can change the outcome.

Version 1.0.3 also includes an opt-in experimental compact atlas:
exit REmoji and run `remoji.exe --compact-atlas` to test a 1.5 MiB
texture cache in place of the 15 MiB full atlas. It loads lossless strips
before drawing each complete page. The default retains the full atlas
until the new route is benchmarked. Both encoded artwork formats are
included for comparison, so this build's executable is larger.
See [development notes](DEVELOPMENT.md#compact-atlas-experiment).

These are measured examples, not guarantees. Private working set is physical
memory private to the process; total working set includes shared resident
pages, and private commit is a separate allocation metric. The atlas and
render target are retained after hiding for fast reopening. No idle polling,
periodic rendering, persistent texture cache or forced working-set trimming
is used. Short hidden intervals may include post-selection settings saves.

Select **Copiar estadísticas de rendimiento** to copy a local diagnostic
report. It includes CPU identifier, DPI, shortcut, renderer, memory and
timing counters, not the clipboard contents, selected text or search terms.
Review the report before sharing. Timings measure CPU-side work and successful
paint submission, not display scanout or completion in the receiving app.

## Source and licenses

- [Build, renderer and release instructions](DEVELOPMENT.md)
- [Changelog](CHANGELOG.md)
- [MIT license for original REmoji code and documentation](LICENSE)
- [Third-party notices and artwork attribution](THIRD_PARTY_NOTICES.md)

The Unicode data, Fluent Flat and Twemoji artwork, and PxPlus IBM VGA8
font retain their own licenses. The distribution includes their notices.
Contributions and bug reports are welcome through this repository.
