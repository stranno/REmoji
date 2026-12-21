# REmoji

A keyboard-first, offline Windows emoji, kaomoji and symbol picker. A compact
terminal-inspired interface, native Win32 window, Direct2D/DirectWrite
rendering and Rust catalog, history and search. No browser engine, .NET
runtime or background service.

## Getting started

On Windows 11 x64, run `remoji.exe`. The app starts in the notification area.
The default fallback shortcut is **Ctrl+Shift+F11** (if unavailable, REmoji
tries several alternative function keys). REmoji also attempts to register
Win+. and Ctrl+Shift+Alt+Win+Space with Windows. If the OS owns them,
they continue to launch the system picker. A configurable shortcut remains
available; REmoji does not install a global keyboard hook. The menu shows
when either system shortcut is unavailable. If a keyboard's supported
remapping utility can launch an application, assign `remoji.exe --show`.
The argument opens the picker on first launch, and a second invocation
opens the existing instance. Entries selected after this kind of launch
are copied without automatic paste.

Open the menu from the tray or via the picker. It contains the shortcut
capture control, clipboard-only setting, start-with-Windows, tray visibility,
performance report and explicit Exit command.

## Controls

| Key | Action |
| --- | --- |
| Registered global shortcut | Open or hide |
| Type | Search immediately |
| Tab / Shift+Tab | Next / previous tab |
| Arrow keys / Page Up / Page Down | Navigate the grid |
| Enter / click | Select and paste if possible |
| Ctrl+Enter | Copy only |
| F2 | Pin / unpin |
| F10 | Open menu |
| Escape | Hide picker |

Each tab has a draggable scrollbar with row arrows and page clicks.
The mouse wheel, including small accumulated wheel deltas, and keyboard
navigation work alongside the scrollbar.

The first tab blends frequently used, recently used and pinned items.
Search from that tab spans all dictionaries; other tabs restrict results
to their dictionary. The catalog includes all 3,782 fully qualified Emoji
15.1 entries and standalone components, including flags and sequences,
plus a curated kaomoji/ASCII/symbol catalog. English names and a starter
set of Spanish search aliases are included; Spanish aliases are not yet
a complete CLDR translation. The installed version of Segoe UI Emoji and
the receiving application determine actual glyph availability.

Selection copies the complete Unicode string to the clipboard. If the picker
was opened with a hotkey, the original window regains focus and automatic
paste is enabled, REmoji attempts a standard paste. Copy remains available if
foreground restoration or input delivery fails. When opened from the tray,
it copies without automatic paste. **Selection replaces the clipboard**;
restoring arbitrary clipboard formats is not part of v0.1.0.
Elevated windows and apps that do not accept paste may require manual paste.

## Configuration

One persistent local file is used: `%APPDATA%\REmoji\settings.tsv`.
A temporary file is used only while atomically saving changes. No
persistent cache, search log or telemetry. To add a custom dictionary
entry, exit the application, add a TSV line in that file and reopen:

```text
custom<TAB>my text<TAB>name / search keywords
```

Replace each literal <TAB> above with a real tab. The entry appears in
EXTRA and global search. Do not edit the file while the application
is running. Start with Windows is off by default and uses the ordinary
per-user Windows Run entry when explicitly enabled. The tray icon can
be hidden while a global shortcut is available; Exit is still available
from the picker menu. Use Exit rather than terminating the process.

## Build

- Windows 11 x64 / Windows SDK and Visual Studio C++ Build Tools
- Stable Rust (MSVC target)
- GitHub Actions provides a Windows x64 artifact on every main/master push,
  tag or manual run.

```powershell
cargo test
cargo build --release
```

Output: `target/release/remoji.exe`.

The application contains no runtime Rust crate dependencies. The build-only
`cc` crate compiles a thin C++ Win32/Direct2D bridge against the Windows SDK.
The x64 MSVC target uses the static CRT. Actions downloads the same
unmodified **PxPlus IBM VGA8** font as Enricher from a pinned source
revision and verifies its SHA-256; it is embedded and loaded only by this
process. Local builds without `assets/PxPlus_IBM_VGA8.ttf` fall back to
Consolas. See THIRD_PARTY_NOTICES.md.

The offline Emoji 15.1 dictionary is derived from Unicode emoji-test.txt.
To regenerate the table with a newer version, run
`python data/generate.py path/to/emoji-test.txt`, then update the documented
version and corresponding test count. The picker itself never downloads
anything.

## Performance / testing

From the picker or tray menu choose **Copiar estadísticas de rendimiento**.
Paste the report into an issue or chat. Metrics are bounded fixed-size rings
(512 recent observations per metric); min/mean/max are lifetime values.
P50/P95 are recent-sample percentiles. The report includes process working
set/peak, private commit, lifetime and completed-hidden-interval CPU,
initialization, filter, paint CPU submission, selection/clipboard dispatch,
and hotkey-to-first-successful-paint latency. Version 0.1.1 adds memory
snapshots after startup, before opening and after hiding, target creation,
paint commands vs EndDraw, first vs subsequent paints, paint times by tab
and visible-page cache hits/misses. The report retains a separate stream for
opens after at least five minutes hidden. Timing does not measure compositor
presentation, target-app paste completion or disk persistence. No polling
worker or disk performance logs.

Manual smoke test after the first Actions build:

1. Run in Windows 11; open using the tray and Ctrl+Shift+F11 (or indicated fallback).
2. In Notepad and a browser text field activate the fallback shortcut,
   select a simple emoji and a joined sequence, and test copy-only.
3. Switch tabs, search in English/Spanish, pin an entry and verify mixed
   used items after restarting.
4. Test shortcut capture, tray hiding/restoration, start-on-login and Exit.
5. Check on a second monitor at different DPI. Leave hidden for at least
   five minutes, open again and copy the performance report.

Current release history: [CHANGELOG.md](CHANGELOG.md).
