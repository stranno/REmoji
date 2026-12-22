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

The generated files are `assets/emoji-atlas.png`, `emoji-atlas.pages`, `emoji-atlas.map`,
`emoji-atlas.catalog.tsv`, `remoji.ico` and upstream artwork license notices.
The build verifies map size, ordering, source values and PNG dimensions.
Coverage must be at least 97% overall and 50% Fluent; the tested 15.1 atlas
covers all 3,782 entries (3,145 Fluent Flat, 637 Twemoji).

Each 32 × 32 tile contains 30 × 30 artwork plus a transparent border.
The 2048 × 1920 image is 15 MiB in premultiplied BGRA, compressed to about
2.26 MiB in the executable in the tested build. WIC decodes the atlas on
first use; Direct2D creates a bitmap directly from the WIC converter and
releases the temporary source objects. No application-owned full-size
staging buffer is needed in the default loader. WIC and Direct2D may still
allocate their own internal buffers. Later draws use indexed rectangles.
The atlas/target persist while hidden, unless device loss or a change of
renderer requires rebuilding. Missing sprites use monochrome system fonts.

The menu provides atlas, monochrome and direct system color modes. The
previous buffered route remains a compatibility fallback and a diagnostic
startup option. Exit REmoji before selecting any of these session flags:

```powershell
.\remoji.exe --show
.\remoji.exe --buffered-atlas --show
.\remoji.exe --mono --show
.\remoji.exe --direct-color --show
```

### Compact atlas experiment

The experimental `--compact-atlas` flag keeps the same original 32 × 32
tiles and their transparent borders. The artwork job packages independent
256 × 32 PNG strips of eight consecutive catalog tiles in an indexed
`RMP1` file. No color quantization, resizing or runtime SVG rendering is
involved. The generator test reconstructs the source image byte-for-byte.

The app reserves a single 512 × 768 PBGRA Direct2D bitmap (1.5 MiB).
It holds 48 strips (384 tiles); every visible page has at most 40 entries.
Before BeginDraw, resolve all requested blocks, protecting them from LRU
eviction. A missing block is decoded through WIC into a 32 KiB temporary
buffer, copied to its texture slot, and only then made available to draw.
A complete page is submitted at once; no incremental redraw timer.
The bitmap is retained while hidden and released with the target or when
switching emoji mode. Device loss resets its slot mapping.

The ordinary full atlas remains the default. Both encoded assets are
embedded in this comparison build, so the executable is larger; the
unselected encoded asset is not decoded. If the compact path fails,
record the HRESULT and revert to the full atlas until the process exits.
A build without the optional compact pack can also use the full atlas.
`--buffered-atlas` controls the full-atlas loader only.

Compare fresh instances using the software target:

```powershell
.\remoji.exe
.\remoji.exe --compact-atlas
```

Open using the same hotkey, scroll the same range, try a dispersed search
and the frequently used tab, and collect hidden-state statistics after
five minutes. Check the reported requested/active layout, private working
set, commit, warm open and page latency, cache misses and compact
preparation time. The 1.5 MiB texture and 32 KiB staging figures are
logical application-side sizes; actual process and driver allocations
may be larger. No Windows benchmark for this mode is claimed yet.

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
Keep the same DPI, atlas renderer and Direct WIC loader. Compare private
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
Compare results from fresh processes with the same renderer, DPI and loader.
Do not infer monitor presentation time, app-internal paste processing time
or disk latency from these metrics. Hidden CPU samples can include the
usage save after a selection.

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
6. Verify the release ZIP extracts, all notices are present, the SHA-256
   matches and the executable reports the expected version.

## Publishing a GitHub Release

For a release, update Cargo.toml, both native version strings, README
version-specific examples and CHANGELOG.md. Commit and push, then create
and push an annotated tag matching the version. For 1.0.0:

```powershell
git tag -a v1.0.0 -m "REmoji 1.0.0"
git push origin v1.0.0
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
