# Third-party notices

The original REmoji application code and documentation are MIT-licensed
(see LICENSE). The following third-party data, assets and runtime components
retain their respective licenses. Redistribution of the executable or
generated assets should include these notices and the applicable licenses.

## Unicode Emoji 15.1 — Unicode License V3

The catalog is derived from Unicode Emoji 15.1's emoji-test.txt (2023-06-05,
© 2023 Unicode, Inc.). REmoji selects fully qualified sequences and
standalone components, converts them to TSV, and adds search aliases.

- Data: https://www.unicode.org/Public/emoji/15.1/emoji-test.txt
- Terms: https://www.unicode.org/terms_of_use.html
- License and attribution: data/UNICODE-LICENSE.txt

Unicode and the Unicode Logo are registered trademarks of Unicode, Inc.

## Microsoft Fluent Emoji Flat — MIT

Copyright (c) Microsoft Corporation. The primary atlas artwork and the
Smirking face (U+1F60F) application icon come from this pinned revision:

https://github.com/microsoft/fluentui-emoji/tree/1ffb34c752ecf5d402f04cfb4b392c77f57c54bc

The Flat SVGs are rasterized and resized to 30 × 30 pixels, then arranged in
a transparent PNG atlas. The compact atlas experiment also packages those
same tiles in independent lossless PNG strips. The icon is rasterized to nine sizes (16–256 px)
and embedded as a Windows icon resource. The MIT notice is included in
the generated PNG and distributed as assets/FLUENT-LICENSE.txt.

## Twemoji — CC BY 4.0 (graphics)

Twemoji graphics by Twitter, Inc. and other contributors, including Jason Sofonia and
Justine De Caires, maintainers of the jdecked fork. The project uses only the artwork, not the
Twemoji JavaScript library.

- Source: https://github.com/jdecked/twemoji/tree/7407fa31c51be5ab45626b8ab5554d50cc8073f6
- License: https://creativecommons.org/licenses/by/4.0/
- Full upstream graphics license: assets/TWEMOJI-LICENSE.txt

Exact Unicode matches missing from Fluent use Twemoji. The SVGs are
rasterized, resized and arranged into the same atlas; the source map
identifies contributions from each collection in both atlas layouts. Attribution is included in
the generated PNG and distribution notices.

## PxPlus IBM VGA8 — CC BY-SA 4.0

Font adaptation by **VileR**, from The Ultimate Oldschool PC Font Pack.

- Original collection: https://int10h.org/oldschool-pc-fonts/
- Author's documentation and license: https://int10h.org/oldschool-pc-fonts/readme/
- Font attribution, pinned source and SHA-256: assets/FONT-LICENSE.txt
- Full license: assets/FONT-CC-BY-SA-4.0.txt

The font is embedded unmodified and loaded only by REmoji, not installed
system-wide. The font author does not claim rights to the original raster
charsets on which the adaptations are based. See the author's documentation for that
context. The font's ShareAlike terms apply to adapted font material; the
original REmoji code is separately MIT-licensed. Keep the appropriate
credits and license when redistributing the font.

## Rust and Windows

Rust standard library code is linked into the executable. Rust Project
Contributors generally license Rust under MIT or Apache-2.0; additional
third-party components have their own notices. Release packages include
the Rust toolchain's license files and available standard-library copyright
report from the same toolchain used to build the executable (or the matching
official versioned Rust distribution if the installation omits them), under
release-notices/rust/. See https://rust-lang.org/policies/licenses/ and
https://github.com/rust-lang/rust/blob/master/COPYRIGHT.

The build uses the Windows SDK and Microsoft C++ static runtime under the
Microsoft toolchain's terms. Direct2D, DirectWrite, WIC, Segoe UI Emoji and
Consolas are supplied by Windows; no system DLL or system font files are
bundled. The build-only Rust crates and Python artwork tools are not
distributed as executable runtime dependencies.

REmoji is independent of the above projects and their rights holders.
Their names and marks identify the origin of the material, not sponsorship
or endorsement. The assets are not relicensed under the REmoji MIT license.
