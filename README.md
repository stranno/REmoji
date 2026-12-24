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
- English and Spanish interface, with automatic display-language detection.
- Fast search with English names and selected Spanish keywords, keyboard
  navigation and scrollbars.
- Optional hold-to-select shortcut with mouse movement and release.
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
Get-FileHash .\REmoji-v1.0.10-windows-x64.zip -Algorithm SHA256
```

Compare the hash against the accompanying `.zip.sha256` file. This checks
integrity, not publisher identity. Current builds are not Authenticode
signed, and Windows SmartScreen may show a reputation warning. Obtain the
ZIP and checksum from the official release, verify them and do not disable
Windows security controls. Keep the included licenses and notices with any
redistribution.

To update, disable start with Windows first if you intend to change the
executable's path, select **Exit REmoji** (Salir de REmoji), replace the extracted files
and restart. Re-enable autostart if desired. Your settings are retained.

## Controls

| Key / action | Result |
| --- | --- |
| Ctrl+Shift+F11 (default fallback) | Open or hide |
| Type | Search immediately |
| Tab / Shift+Tab | Next / previous tab |
| Arrow keys / Page Up / Page Down | Navigate the grid |
| Mouse wheel / scrollbar | Scroll |
| Hold registered shortcut, move, release (optional) | Select without clicking |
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
monitor's work area at its DPI. The USED (USADOS) tab blends frequent, recent and
pinned items; searching from it spans all dictionaries. The other tabs
limit results to their own dictionary.

### Language

REmoji defaults to Spanish if your Windows display language is Spanish,
and English otherwise. Open **Language / Idioma** in the picker or tray
menu to choose English, Español or System default. Changes are immediate
and remembered across restarts. Searching works the same in both languages.

### Quick selection (optional)

Enable **Quick selection (hold shortcut)** (Selección rápida (mantener
atajo)) in the settings menu.

1. **Open normally:** tap your shortcut once, without moving the mouse
   (up to about 250 ms).
2. **Pick without clicking:** hold the shortcut, move the crosshair onto an
   emoji, kaomoji or symbol, then release the shortcut. Moving the mouse
   keeps quick selection fast (about 120 ms from pressing the shortcut).
3. **Change sections:** keep holding the shortcut and rest the pointer on
   another tab for one second. Move to an item when its section opens.
4. **Scroll with the wheel:** keep holding the shortcut and turn the wheel.
   Move to an item and release when you find it.
5. **Scroll without the wheel:** keep holding the shortcut, then hold
   **Space** too. Move the mouse up or down. The further you move from
   where you pressed Space, the faster the list scrolls: slowly near
   that point, very fast at the top or bottom of the screen. Move back to
   the starting point to stop. Release **Space first**, then aim at an item and
   release the shortcut to select it. Think of it as a joystick.

You can do all of this in one gesture. No clicks needed. The pointer goes
back to where it started when you finish. If your shortcut already uses
Space, use the wheel instead.

To cancel, release over an empty cell or outside the grid, or press
Escape. Releasing the main shortcut while Space is still held also
cancels the pick. Clicking or typing other keys switches back to the
normal picker. Focus loss cancels without moving the pointer.

The feature is off by default. It does nothing in the background when
the picker is hidden, and the normal tap-to-open mode still works.

#### Selección rápida, explicado fácil

Activa **Selección rápida (mantener atajo)** en el menú.

- **Abrir normalmente:** pulsa y suelta el atajo sin mover el ratón
  (hasta unos 250 ms).
- **Elegir:** mantén el atajo, mueve el ratón a un icono y suéltalo.
  Si mueves el ratón, la selección rápida se activa a partir de unos
  120 ms desde que pulsaste el atajo.
- **Cambiar de pestaña:** sin soltar el atajo, pon el puntero sobre la
  pestaña durante un segundo.
- **Desplazar:** gira la rueda del ratón sin soltar el atajo.
- **Desplazar sin rueda:** mantén también Espacio y mueve el ratón hacia
  arriba o hacia abajo. Cuanto más lejos del punto donde pulsaste Espacio,
  más rápido se mueve la lista: despacio cerca de ese punto y muy deprisa
  al llegar al borde superior o inferior de la pantalla. Vuelve al punto
  inicial para pararla. Suelta
  Espacio primero, busca el icono y suelta el atajo para pegarlo.
- **Cancelar:** suelta el atajo fuera de una casilla o pulsa Escape. Si
  sueltas el atajo mientras mantienes Espacio, también se cancela.

Si Espacio ya forma parte del atajo, usa la rueda. Una pulsación corta
del atajo sigue abriendo el menú de siempre.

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
aliases are partial, not a complete CLDR translation. The interface is
available in English and Spanish; catalog descriptions and performance
statistics remain in English for consistency. Very high DPI may soften
the raster artwork. Color and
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
`REmoji`. Disable **Start with Windows** (Iniciar con Windows) and exit before uninstalling.
Delete the extracted directory; optionally delete the settings directory
above to remove your history and preferences. There is no service or
driver to uninstall. If the tray icon is hidden, the shortcut still
opens the menu and allows you to exit.

## Performance

REmoji uses a software Direct2D render target by default, with a bounded
1.5 MiB texture containing 48 lossless strips of eight tiles each. Only
the blocks needed for the visible page are decoded before drawing; the
entire page is submitted at once. All 3,782 color emoji remain available
with unchanged artwork. The release embeds only the compact artwork pack.

If needed for compatibility, exit REmoji and run
`remoji.exe --automatic-target` to select the hardware-preferred
Direct2D policy for the new process. Monochrome and direct system
color rendering also remain available.

Representative Windows 11 x64 measurements on a Ryzen 5 5500U
with integrated Radeon graphics and 96 DPI:

| Metric | 1.0.1 automatic/full | 1.0.2 software/full | 1.0.3 software/compact |
| --- | ---: | ---: | ---: |
| Initialization | 24.75 ms | 25.00 ms | 22.32 ms |
| Private resident memory before first open | 3.08 MiB | 3.06 MiB | 3.06 MiB |
| Private resident memory at report (hidden) | 39.29 MiB | 26.70 MiB | 13.47 MiB |
| Total working set at report (hidden) | 67.93 MiB | 52.47 MiB | 38.77 MiB |
| Private commit at report (hidden) | 44.46 MiB | 32.40 MiB | 19.63 MiB |
| First opening | 113.24 ms | 83.66 ms | 51.21 ms |
| Reopening, atlas retained (mean) | 13.86 ms | 12.26 ms | Not measured |
| View change to fully painted page (median) | 12.91 ms | 1.77 ms | 2.38 ms |
| View change to fully painted page (P95) | 13.93 ms | 2.87 ms | 3.28 ms |
| Paint total, excluding target creation (median) | 12.67 ms | 1.63 ms | 2.25 ms |
| Search/filter (mean) | 0.21 ms | 0.14 ms | 0.11 ms |

The full-atlas runs lasted roughly six and twelve minutes respectively
(11 and 8 openings). The compact run lasted 25 seconds with one opening,
365 paints and 1,379 lossless strip decodes. Compact page preparation
averaged 0.70 ms. No artwork failures or monochrome fallbacks occurred in
the compact run. These are different workloads; longer-duration compact
memory stability and warm-opening latency still need measurement.
Version 1.0.4 adopts the tested compact rendering path.

The original full compressed PNG occupied 2,374,501 bytes and the compact
artwork pack 2,711,326 bytes. Removing the duplicate full PNG from the
experimental build keeps the executable small. The 1.5 MiB texture and
32 KiB temporary decode buffer are logical allocation sizes; actual
process and driver memory may be larger.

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
