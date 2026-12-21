# Changelog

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
