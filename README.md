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
| Enter / click | Select and paste if possible; keep the picker open |
| Ctrl+Enter | Copy only |
| F2 | Pin / unpin |
| F10 | Open menu |
| Escape / click outside | Hide picker |

Each tab has a draggable scrollbar with row arrows and page clicks.
The mouse wheel, including small accumulated wheel deltas, and keyboard
navigation work alongside the scrollbar.

The first tab blends frequently used, recently used and pinned items.
Search from that tab spans all dictionaries; other tabs restrict results
to their dictionary. The catalog includes all 3,782 fully qualified Emoji
15.1 entries and standalone components, including flags and sequences,
plus a curated kaomoji/ASCII/symbol catalog. English names and a starter
set of Spanish search aliases are included; Spanish aliases are not yet
a complete CLDR translation. The picker displays embedded artwork where available. The receiving
application and its font still determine how pasted Unicode is displayed.

The picker opens centered on the current pointer, constrained to that
monitor's work area at its current DPI.

Selection copies the complete Unicode string to the clipboard and keeps
the current page open, so the same entry can be selected repeatedly without
reordering the grid. If opened with a hotkey and automatic paste is enabled,
REmoji attempts a standard paste into the original window after verifying
its identity and foreground status. It then attempts to restore the
picker's focus, using a short one-shot timer (70 ms) for the handoff.
Click outside the picker, press Escape or use the shortcut to hide it.
If Windows refuses the focus return, the original target changes, or the
pointer moves outside during the handoff, the picker may hide rather than
steal focus. Copy remains available if foreground activation or input
delivery fails. When opened from the tray, it copies without automatic
paste. **Each selection replaces the clipboard**; restoring arbitrary
clipboard formats is not supported. Elevated windows and apps that do not
accept paste may require manual paste.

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
anything. The Linux Actions artwork job fetches sparse checkouts at
pinned revisions, validates the catalog and generates the image with
CairoSVG/Pillow. It also generates a multi-resolution Windows icon from
the Fluent Flat Smirking face (U+1F60F), embedded as a PE icon resource.
A local build may use the generated files in `assets/` (`emoji-atlas.png`,
`emoji-atlas.map`, `emoji-atlas.catalog.tsv`, `remoji.ico`); without the
atlas or icon, the application uses the corresponding system fallback.
The resource compiler dependency is build-only; no runtime library is added. To regenerate offline
from local upstream checkouts:

```bash
python tools/build_emoji_atlas.py --fluent path/to/fluentui-emoji --twemoji path/to/twemoji
```

See THIRD_PARTY_NOTICES.md for artwork provenance and licenses.

## Emoji rendering

The Actions build generates a single lossless PNG sprite atlas ahead of time,
then embeds it and a catalog-indexed source map in the executable. Microsoft's
**Fluent Emoji Flat** is the primary artwork; Twemoji 15.1 supplies exact
Unicode matches missing from Fluent (including country flags). Neither
gradients from Fluent Color nor its 3D assets are used. Unavailable artwork
falls back immediately to system monochrome, without changing the Unicode
string copied to the clipboard. The build checks coverage and lists missing
entries; it fails below 97% overall artwork coverage or 50% Fluent coverage.

Each tile is 32 × 32 pixels (30 × 30 artwork plus a transparent border);
3,782 entries fit in one 2048 × 1920 atlas, exactly 15 MiB of raw
premultiplied pixel data. The compressed PNG size is printed by Actions
and reported by the application. Windows WIC decodes the atlas only when
the first visible emoji page needs it. Direct2D copies directly from the
premultiplied BGRA WIC converter with `CreateBitmapFromWicBitmap`.
The decoder, frame, converter and stream are then released. This removes
the app-owned full-size temporary pixel buffer; WIC/Direct2D may still
allocate internal staging memory. Each subsequent page draws indexed
rectangles in the same texture. No fill timer, LRU, on-demand color
rasterization or persistent cache. The texture and target are retained
across DPI changes and hidden intervals, unless the device is lost or
the renderer changes. A very high-DPI screen may show slight softness.

The menu **Renderizado de emojis** offers Fluent Flat, monochrome and
direct system color. The two experimental release-on-hide policies were
removed after the 0.1.4 comparison; stale memory-policy records are ignored
and dropped when settings are next saved. No idle worker or working-set
trim is used.

For controlled A/B comparisons, exit REmoji first; the previous explicit
15 MiB buffer route remains available as a session-only command-line flag:

```powershell
.\remoji.exe --show
.\remoji.exe --buffered-atlas --show
.\remoji.exe --mono --show
.\remoji.exe --direct-color --show
```

The mode flags must be supplied at first launch; a second invocation
only shows the existing process. If the direct WIC method fails, REmoji
automatically tries the buffered implementation and records the HRESULT.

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
and visible-page cache hits/misses. Version 0.1.3 measures the complete first paint, page readiness, embedded
PNG bytes, artwork coverage by collection, texture bytes, WIC decode time,
Direct2D bitmap creation and fallback draws. First-paint latency includes
atlas loading when needed; paint command generation excludes it. Version
0.1.5 reports the requested/actual loader, direct fallback count, peak
app-owned staging bytes, WIC initialization, combined direct decode/copy
latency (or separate buffered decode/upload latency), and memory at each
stage including after source cleanup. These measurements do not measure
internal allocations individually. Compare fresh processes without changing
the renderer or mixing loader modes; open and hide several times, then
copy the report via the tray while hidden. Version 0.1.6 also measures
private resident working set on supported Windows versions (distinct from
total working set and private commit), and automatic-paste focus handoff
times, skips, cancellations and failures.
The report retains a separate stream for
opens after at least five minutes hidden. Timing does not measure compositor
presentation, target-app paste completion or disk persistence. No polling
worker or disk performance logs.

Manual smoke test after the first Actions build:

1. Run in Windows 11; open using the tray and Ctrl+Shift+F11 (or indicated fallback).
2. In Notepad and a browser text field activate the fallback shortcut,
   select a simple emoji repeatedly without reopening, select a joined
   sequence, click outside to dismiss, and test copy-only. Check focus
   restoration and that rapid selections target the original document.
3. Switch tabs, search in English/Spanish, pin an entry and verify mixed
   used items after restarting.
4. Test shortcut capture, tray hiding/restoration, start-on-login and Exit.
5. Check cursor-centered placement near each screen edge and on a second
   monitor at different DPI. Leave hidden for at least
   five minutes, open again and copy the performance report.

Current release history: [CHANGELOG.md](CHANGELOG.md).
