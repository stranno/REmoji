# Development and release

## Build

Requirements: Windows 11 x64, Windows SDK, Visual Studio C++ Build Tools
and stable Rust with the MSVC target. Run from the repository root:

```powershell
cargo test
cargo build --release
```

Output: `target/release/remoji.exe`.

The application has no runtime Rust crate dependencies outside the standard
library. The build-only `cc` crate compiles the Win32/Direct2D bridge and
`embed-resource` builds the optional PE icon resource. The x64 MSVC target
uses the static CRT. The Windows graphics and imaging APIs are provided by
the OS. Local builds without optional artwork and font files use system
fallbacks.

GitHub Actions runs the atlas generator tests, Rust tests and a native Windows
release build on main/master pushes, tags, pull requests and manual runs.
The Linux artwork job fetches pinned sparse upstream checkouts and generates
the assets with CairoSVG and Pillow. The Windows job fetches the unmodified
PxPlus IBM VGA8 font from a pinned Enricher revision and verifies its SHA-256.
The shipping executable makes no asset downloads. See
[third-party notices](THIRD_PARTY_NOTICES.md).

## Catalog and renderer

Emoji entries are generated from Unicode Emoji 15.1's emoji-test.txt:

```text
python data/generate.py path/to/emoji-test.txt
```

When updating the catalog, update the documented Unicode version and counts,
tests, source notice and artwork. The atlas map uses the exact catalog order.
To regenerate the artwork on a system with CairoSVG and Pillow from local
upstream checkouts:

```bash
python tools/build_emoji_atlas.py --fluent path/to/fluentui-emoji --twemoji path/to/twemoji
```

The generator produces `assets/emoji-atlas.pages`,
`emoji-atlas.map`, `emoji-atlas.catalog.tsv`, `remoji.ico` and upstream
artwork license notices. It also writes `emoji-atlas.png` as a build-time
reference image for inspection/tests; the PNG is no longer transferred to
the Windows build or embedded in the executable. The build verifies map
size, catalog ordering, source values, page offsets and PNG strip dimensions.
Coverage must be at least 97% overall and 50% Fluent; the tested 15.1 atlas
covers all 3,782 entries (3,145 Fluent Flat, 637 Twemoji).
Regenerate assets with the current generator if updating a local checkout
with an older full-atlas-only asset set. A build with no atlas assets
uses monochrome system-font fallback.

### Compact atlas

Since 1.0.4, the compact atlas is the only embedded artwork format.
Each 32 × 32 tile contains 30 × 30 artwork plus a transparent border.
The artwork job packages independent 256 × 32 PNG strips of eight
consecutive catalog tiles in an indexed `RMP1` file. No color
quantization, resizing or runtime SVG rendering is involved. The
generator test reconstructs the source image byte-for-byte.

The app reserves a single 512 × 768 PBGRA Direct2D bitmap (1.5 MiB).
It holds 48 strips (384 tiles); every visible page has at most 40 entries.
Before BeginDraw, resolve all requested blocks, protecting them from LRU
eviction. A missing block is decoded through WIC into a 32 KiB temporary
buffer, copied to its texture slot, and only then made available to draw.
A complete page is submitted at once; no incremental redraw timer.
The bitmap is retained while hidden and released with the target or when
switching emoji mode. Device loss resets its slot mapping and retries.
Other atlas errors fall back to monochrome for the complete page and
record an HRESULT; selecting atlas mode from the menu retries the load.
Missing individual sprites use monochrome system fonts.

The old 15 MiB full bitmap, PNG and buffered loader are removed from the
runtime. The legacy `--compact-atlas` flag is no longer needed (it is
harmless because compact is now the default); `--buffered-atlas` has no
effect. The menu provides atlas, monochrome and direct system color modes.
Exit REmoji before selecting any of these session flags:

```powershell
.\remoji.exe --show
.\remoji.exe --mono --show
.\remoji.exe --direct-color --show
```

The measured 1.0.3 compact run used 13.47 MiB private resident memory
after 25 seconds, with 365 paints and no failures. The previous 1.0.2 full
atlas used 26.70 MiB after 12 minutes. These runs differ in duration and
activity. The 1.5 MiB texture and 32 KiB staging figures are logical
application-side sizes; actual process and driver allocations may be
larger.

### Direct2D target comparison

Since 1.0.2 the default is a software Direct2D HWND render target. It
leaves artwork, atlas loading, settings, and resource retention unchanged.
Use `--automatic-target` to restore Direct2D's automatic target selection
(hardware preferred, not guaranteed). `--software-target` remains an
explicit way to select software. If both are given, the last flag wins.

Compare two fresh processes, exiting through the tray between runs:

```powershell
.\remoji.exe --automatic-target
.\remoji.exe --software-target
```

Open each using the same hotkey, scroll the same pages and reopen several
times, then collect statistics after approximately five minutes hidden.
Keep the same DPI and compact atlas renderer. Compare private
resident working set, private commit, cold/warm opens, paint and EndDraw,
and responsiveness during scrolling. Target creation snapshots include the
initial brush and reflect process totals, not exclusive driver allocations.
The target creation timing includes the two memory queries. The requested
policy is reported separately from the emoji renderer. A failed software
target displays an instruction to restart with `--automatic-target`;
no target type is silently substituted. The flags are not saved and require
a fresh process (a second instance otherwise opens the existing picker).
Normal autostart uses the software default.

## Diagnostics and manual tests

The performance report stores bounded 512-sample rings; min/average/max are
lifetime values and percentiles use recent samples. It separates cold and
warm openings, first/subsequent paints, command generation and EndDraw,
per-tab metrics, atlas creation and decode/upload, explicit staging memory,
private resident memory (when supported), and search/clipboard dispatch.
The first paint includes needed atlas loading; command generation excludes
it. There is a dedicated stream for openings after five minutes hidden.
Compare results from fresh processes with the same renderer and DPI.
Do not infer monitor presentation time, app-internal paste processing time
or disk latency from these metrics. Hidden CPU samples can include the
usage save after a selection.

The optional quick-selection gesture uses a small platform-independent
state machine in `native/quick_select.h`. Test it without a Windows SDK:

```bash
c++ -std=c++17 -Wall -Wextra -Werror native/tests/quick_select_test.cpp -o /tmp/remoji-quick-select-tests
/tmp/remoji-quick-select-tests
```

The Windows adapter arms a 16 ms timer only for a registered shortcut
opened with quick selection enabled. It also checks related key-up
messages; the timer covers releases not delivered to the picker. A
stationary tap gets a 250 ms window, while intentional movement (including
wheel-driven view changes) retains the 120 ms activation threshold. Space
can activate scrolling immediately. A release observed before activation
still opens the normal picker. No extra timer is required. The adapter
hit-tests the painted grid and tabs, and cancels on unexpected view
changes or focus loss. A one-second dwell over an inactive tab requests
an intentional view change without resetting the gesture or paste target.
The existing timer measures dwell, and selection is disabled until the
new page has painted. Highlight only on dwell-target changes, not each
timer tick.
Wheel and Space-driven scrolling also use intentional view changes.
Space captures the monitor bounds once per press. A cubic response maps
the separate upward and downward travel distances (beyond an adaptive
neutral zone) to 1–120 rows/s, with full speed at the screen edges. The
anchor's monitor is retained even if the pointer crosses to another
monitor during the gesture. Fractional rows accumulate using elapsed
time capped at 100 ms.
No new timer or per-tick animation is needed. Suppress tab dwell and
selection while Space scrolls; if the shortcut is released during scroll,
wait for all keys to be released and cancel. When Space is itself the
registered shortcut key, only wheel scrolling is available.
The pointer is never captured or confined by the gesture. Diagnostics
count taps, activations, selections, cancellations, paste dispatches, tab
switches, Space sessions and actual scrolled rows, wheel rows and timer ticks/failures; `timer active=no` is expected when hidden.

The embedded bilingual UI strings and language resolution are in
`native/ui_text.h`. The saved `language` TSV field uses `system`, `en` or
`es`; an absent or unknown field defaults to system. The native frontend
resolves the display language at startup and when changing language.
It updates the search cue and repaints without reloading the catalog.
Performance report labels stay English, with a separate language field.
Run the portable localization test with:

```bash
c++ -std=c++17 -Wall -Wextra -Werror native/tests/ui_text_test.cpp -o /tmp/remoji-ui-text-tests
/tmp/remoji-ui-text-tests
```

Before publishing, test on Windows 11:

1. Launch from a fresh settings directory or profile, check icon and tray.
2. Open via hotkey in Notepad and a browser text field; paste basic emoji,
   joined sequences, kaomoji and symbols; verify copy-only behavior.
3. Confirm close-on-selection, outside dismissal, pointer-centered placement
   at screen edges, scrollbar, search, pins and settings after restart.
4. Check configurable shortcut conflicts, tray hide/restore, autostart
   on/off and explicit Exit.
5. Check on a second monitor/different DPI if available, then reopen after
   five minutes hidden. Copy the report.
6. Enable quick selection. Check relaxed stationary taps (120–250 ms),
   deliberate motion with the original 120 ms threshold, a held shortcut
   followed by movement and release, releasing the main key or modifier
   first, no movement, empty cells, outside, Escape, scrolling, typing,
   focus loss, restart persistence and copy-only mode. Verify the pointer
   returns on deliberate gesture completion, no paste occurs before all
   modifiers are released, and the timer is inactive once hidden. Hold over
   each inactive tab for one second, cross tabs quickly without switching,
   leave and reenter a tab to restart the dwell, switch several tabs in
   one gesture, then release over an item on the newly painted page.
   Release over a tab to cancel. Scroll with the wheel during selection,
   then pick from the new page. Hold Space, move down/up at different
   distances, return to its anchor, release Space and select; test
   releasing the shortcut first, simultaneous release, focus loss and
   the Space-based shortcut case. Verify no hidden timer remains.
7. Change the UI language from the tray and picker, check both labels
   and the search cue, confirm the preference survives a restart and
   System default selects the Windows display language. Verify search,
   selection and diagnostics remain unchanged.
8. Verify the release ZIP extracts, all notices are present, the SHA-256
   matches and the executable reports the expected version.

## Publishing a GitHub Release

For a release, update Cargo.toml, both native version strings, README
version-specific examples and CHANGELOG.md. Commit and push, then create
and push an annotated tag matching the version after the branch build and
manual smoke test pass. For 1.0.10:

```powershell
git tag -a v1.0.10 -m "REmoji 1.0.10"
git push origin v1.0.10
```

The normal `REmoji-windows-x64` Actions artifact remains available.
A version tag also produces `REmoji-release-windows-x64`, containing
the distribution ZIP and its SHA-256 sidecar. A separate publish job runs
only for tag pushes after the successful Windows job. It verifies the tag
against Cargo.toml, the SHA-256, ZIP contents and required license notices,
and extracts the matching version's release notes from CHANGELOG.md.
It then publishes the release with GitHub CLI using the workflow token;
only this job has repository contents-write permission.

No manual draft or artifact download is necessary. A normal branch push,
pull request or manual workflow run does not publish a release.
The automatic workflow accepts stable version tags such as v1.0.0.
If a release already exists, it will not overwrite its ZIP or checksum.
An existing draft requires review before retrying. Failed tag workflows
may be rerun from Actions; do not move a tag for a published release.

The ZIP puts the executable and documentation at its root, with third-party
notices under the included directories. Rust licenses are collected from
the compiler actually used, accepting both legacy LICENSE-* files and
the newer licenses/ SPDX layout. If the installed toolchain lacks the
complete notices, the collector downloads the exact official versioned Rust distribution,
verifies its published SHA-256 and extracts only the notice files.
Do not distribute a naked executable without the accompanying notices.

Assets are pinned and the font hash is checked; the Rust stable toolchain,
build dependencies and runner images may change, so the build is not
claimed to be bit-for-bit reproducible. The checksum verifies the particular
published archive; it is not a code signature.
