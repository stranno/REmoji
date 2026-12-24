# Changelog

## 1.0.10

- Extend the stationary shortcut tap window to 250 ms for more relaxed
  normal openings. Retain the 120 ms quick-selection threshold when
  intentional pointer movement or wheel scrolling is detected.
- Keep immediate Space scrolling, tab dwell, paste behavior and the
  existing gesture timer unchanged. Add regression tests and update
  the English and Spanish quick-selection instructions.

## 1.0.9

- Localize the picker, tray menu, shortcut prompts, search cue, gesture
  hints and error messages in English and Spanish. Default to the Windows
  display language (Spanish or English fallback), with a persistent
  Language / Idioma menu override. Switch immediately without reloading
  the catalog or graphics.
- Keep existing settings compatibility, search data, gesture behavior
  and English performance report labels. Add portable localization and
  language preference migration tests and update documentation.

## 1.0.8

- Replace linear Space scrolling with a screen-relative cubic acceleration
  curve: precise near the anchor and up to 120 rows/s at either screen
  edge. Normalize each direction independently for off-center anchors and
  snapshot monitor bounds once per press.
- Keep the wheel, gesture controls, renderer and background behavior
  unchanged. Add acceleration, monitor geometry and edge-case tests.

## 1.0.7

- Allow mouse wheel scrolling during quick selection without ending the
  gesture. Hold Space and move up or down for distance-controlled scroll
  speed; release Space to resume picking. A Space-based hotkey retains
  wheel scrolling only.
- Suppress item selection and tab dwell while Space scrolls. Cancel safely
  if the main shortcut is released first; reject unpainted views.
- Reuse the gesture timer and compact renderer. Add scroll diagnostics,
  regression tests and plain-language English and Spanish instructions.

## 1.0.6

- Switch tabs during quick selection by dwelling over an inactive tab for
  one second. Keep the same held shortcut, pointer origin and original
  paste target; select from the new section on release without clicking.
- Underline the pending tab without per-tick animation. Reset dwell on
  exit or changing tabs, and reject release over tabs or unpainted views.
- Reuse the existing gesture-only timer, with no background polling or
  renderer changes. Add a tab-switch counter and dwell regression tests.

## 1.0.5

- Add optional hold-to-select mode, disabled by default. Tap the shortcut
  for the normal picker, or hold it, move the crosshair to an entry and
  release to select without clicking. Restore the pointer on deliberate
  completion and leave the conventional selection/clipboard behavior intact.
- Require intentional movement, a valid painted cell, and release of the
  shortcut key and modifiers before dispatch. Cancel on focus loss,
  empty/outside cells, Escape or an unexpected view change.
- Use a temporary gesture-only timer, with no global hooks or idle polling.
  Persist the optional preference and add diagnostic counters and portable
  state-machine tests. The compact atlas and renderer are unchanged.

## 1.0.4

- Adopt the validated compact atlas as the default and sole embedded color
  artwork format. The 1.0.3 compact test on Windows 11 (Ryzen 5 5500U)
  recorded 13.47 MiB private resident memory, 51.21 ms first opening,
  2.38 ms median page-change latency and no atlas failures across 365 paints.
  The compact run was short (25 seconds); longer idle memory and warm opens
  remain to be measured with this release.
- Keep the 1.5 MiB texture, 48-block cache, 32 KiB decode buffer, original
  artwork and whole-page synchronous rendering. Remove the duplicate
  2.26 MiB compressed full atlas, old full-atlas loaders and obsolete
  benchmark fields. No special startup flag is needed.
- Keep software Direct2D by default, the automatic target compatibility
  flag and system-font color/monochrome alternatives. On atlas errors,
  show monochrome instead of an incomplete page; recover from target loss
  by recreating the cache.
- Keep the compact diagnostics, source validation, artwork attribution and
  automatic tagged release ZIP / SHA-256 workflow. Update the documented
  benchmarks and release instructions.

## 1.0.3

- Add an experimental `--compact-atlas` mode with independently compressed
  lossless strips of eight original tiles. Decode only the blocks needed
  by the visible page, synchronously before drawing.
- Replace the 15 MiB full bitmap in that mode with a bounded 1.5 MiB
  (512 × 768) texture containing 48 blocks, plus a 32 KiB temporary decode
  buffer. Protect all blocks needed for the current page from eviction.
- Retain the full PNG and default 1.0.2 renderer for direct comparison.
  A compact load failure falls back to the full atlas for the session
  and is recorded in statistics. The comparison build embeds both assets,
  increasing executable size until the winning format is selected.
- Include counters for compact texture capacity, cache hits/misses/evictions,
  decode/upload and complete-page preparation. Add pack validation and
  lossless round-trip tests.

## 1.0.2

- Use the Direct2D software render target by default, based on the 1.0.1
  comparison on a Ryzen 5 5500U with integrated Radeon graphics. The forced
  software target reduced private resident memory after approximately five
  minutes from 39.29 MiB to 26.76 MiB, retained the same warm-opening
  latency and reduced median page-change CPU-side latency from 12.91 ms
  to 1.85 ms.
- Keep the previous automatic, hardware-preferred policy available through
  `--automatic-target` for compatibility and diagnostics. Keep
  `--software-target` as an explicit override. Neither flag is persisted.
- Keep the identical artwork, atlas, Direct WIC loader, UI and settings.
  Retain the detailed memory and performance diagnostics.

## 1.0.1

- Add an experimental, process-local `--software-target` startup flag to
  force CPU rendering through Direct2D. Keep the existing automatic,
  hardware-preferred target as the default. The atlas and UI are unchanged.
- Report the chosen target policy, creation HRESULT and process-memory
  snapshots immediately before and after target/brush creation.

## 1.0.0

First stable release, based on the verified 0.1.7 runtime.

- 4,134 built-in entries, including the Emoji 15.1 catalog, custom entries,
  ranked history, pins and an embedded Fluent Flat / Twemoji atlas.
- Cursor-centered native picker, configurable hotkeys, close-on-selection
  automatic paste, tray controls and optional start with Windows.
- No changes to the renderer, search, selection behavior or storage format
  since 0.1.7.
- Add an MIT license for the original application code, correct Unicode
  attribution and include third-party artwork, font and Rust notices.
- Streamline the README, document limitations, privacy, uninstalling,
  performance measurements and maintainers' release procedure.
- Produce a Windows x64 ZIP with SHA-256 checksum on version-tag builds
  and publish it automatically after successful tests, license collection
  and archive validation, using this changelog for the release notes.
  Keep the regular Windows Actions artifact.

## 0.1.7

- Restore the 0.1.5 close-on-selection behavior and original clipboard/paste
  and mouse event flow. Remove the repeated-selection focus handoff,
  one-shot timer and its diagnostics to avoid focus flicker.
- Keep cursor-centered placement and private resident working-set
  diagnostics from 0.1.6. Rendering, settings and artwork remain unchanged.

## 0.1.6

- Keep the picker visible after selection and preserve grid ordering for
  repeated clicks; dismiss on outside activation, Escape or the shortcut.
- Use a guarded, short focus handoff for standard automatic paste into the
  original window, with clipboard fallback and no global hooks or idle timer.
- Center the picker on the pointer, constrained to the monitor work area
  and scaled to its DPI.
- Report private resident working set when available and focus handoff
  diagnostics, separately from private commit and input acceptance.

## 0.1.5

- Retain the atlas and target while hidden; remove the two experimental
  release policies and ignore obsolete persisted policy records.
- Copy the premultiplied WIC source directly into Direct2D by default,
  without an application-owned full-size pixel buffer. Keep the buffered
  path as a startup A/B switch and compatibility fallback.
- Report WIC setup, combined direct decode/copy, buffered timings, explicit
  staging bytes and memory snapshots before/after atlas loading and cleanup.
- Generate the Fluent Flat Smirking face icon at nine native sizes and
  embed it in the executable, window class and notification area.

## 0.1.4

- Add a persistent, selectable memory policy: retain the full atlas for
  warm opens (default), release just the atlas when hidden, or release
  all graphics as a diagnostic option. Keep the Direct2D target intact
  in the atlas-only mode, with no pending hidden paints recreating it.
- Measure actual release counts, before/after memory snapshots, post-hide
  memory by policy and complete opening latency grouped by resource state.
- Preserve previous settings, add session-only CLI memory policy overrides,
  and test legacy, round-trip and invalid settings records.

## 0.1.3

- Embed a build-time lossless 32-pixel emoji atlas using Fluent Flat, with
  exact-sequence Twemoji 15.1 artwork as fallback. Keep monochrome and
  direct system color comparison modes.
- Replace incremental rasterization, pending cells and the 128-tile LRU
  with direct indexed texture draws; load the full atlas once on demand.
- Preserve the atlas during DPI changes and keep Unicode clipboard contents
  independent of artwork. Retain graphics-release controls.
- Report atlas coverage, compressed size, texture bytes, decode/upload time,
  full-frame readiness and fallback draws.
- Generate artwork on a Linux Actions job from pinned upstream revisions,
  verify coverage and bundle the appropriate license notices.

## 0.1.2

- Replace repeated color emoji drawing in WM_PAINT with a bounded 128-tile
  in-memory bitmap atlas, populated from one reusable software WIC/Direct2D
  surface. Already rasterized tiles are reused while scrolling and revisiting.
- Defer cold glyph rasterization during scrollbar drag and short bursts of
  navigation; fill visible misses in small, event-driven batches afterward,
  prioritizing the selection. No fill timer remains active while hidden.
- Keep direct-color and monochrome comparison modes, plus optional release
  of the graphics cache on hide, for controlled memory and rendering tests.
- Measure full-page readiness separately from the first paint, rasterization
  cost, atlas allocation/hits/evictions, skipped views and fallback errors.

## 0.1.1

- Add a native draggable scrollbar to each dictionary, with row arrows,
  page clicks and high-resolution wheel accumulation.
- Reuse the search edit font at the same DPI and cache only the currently
  visible page data, without retaining layouts or images for the catalog.
- Split paint diagnostics into command-generation, EndDraw, target creation,
  first/subsequent paints and per-tab statistics; report hidden memory snapshots.
- Show reservation status for the built-in emoji shortcuts. Running the
  executable again opens the existing picker; `--show` also opens it on
  first launch (clipboard-only when launched this way).

## 0.1.0

- Initial native Windows x64 picker, with a Rust catalog and Win32/Direct2D
  bridge using DirectWrite system emoji fonts and embedded VGA UI font
  in Actions builds.
- Offline Emoji 15.1, curated kaomoji, ASCII and symbol catalogs, mixed
  frequently used tab, favorites, incremental interactive search and
  a custom dictionary in the settings file.
- Configurable registered global shortcut, best-effort registration of
  Windows emoji combinations, tray controls and opt-in per-user autostart.
- Copy/optional foreground paste, keyboard navigation and a copyable
  performance report without persistent diagnostic logs.
- GitHub Actions x64 build and Rust data/configuration tests.
