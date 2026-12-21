# Third-party notices

The emoji catalog is generated from Unicode Emoji 15.1, emoji-test.txt
(2023-06-05, © 2023 Unicode, Inc.), with local search aliases added.
https://www.unicode.org/Public/emoji/15.1/emoji-test.txt
See data/UNICODE-LICENSE.txt for the Unicode data notice distributed with the
source data. Unicode is a registered trademark of Unicode, Inc.
The generated table is a modified representation of the Unicode data.

Segoe UI Emoji and Consolas are system fonts supplied by Windows; no font
files are redistributed. The Windows SDK is used for the native interface.

## Interface font

PxPlus IBM VGA8, by VileR, Ultimate Oldschool PC Font Pack, CC BY-SA 4.0.
The Actions build embeds the unmodified font from Enricher at a pinned
revision and verifies its SHA-256 before building. See assets/FONT-LICENSE.txt.
Local builds without the optional font use Consolas. The application does not
install a system font or make network requests at runtime.


## Embedded emoji artwork

The default color renderer uses the Flat SVG artwork from Microsoft Fluent Emoji
(MIT; Copyright (c) Microsoft Corporation):
https://github.com/microsoft/fluentui-emoji/tree/1ffb34c752ecf5d402f04cfb4b392c77f57c54bc

Exact sequences not found there may use Twemoji graphics (Twitter, Inc. and
other contributors; CC BY 4.0):
https://github.com/jdecked/twemoji/tree/7407fa31c51be5ab45626b8ab5554d50cc8073f6
https://creativecommons.org/licenses/by/4.0/

Both collections are rasterized and resized to 30 × 30 pixels, placed
into a lossless transparent sprite atlas and embedded in the executable.
The catalog-indexed source map identifies their respective contributions.
The Actions artifact includes the upstream licenses as
assets/FLUENT-LICENSE.txt and assets/TWEMOJI-LICENSE.txt. The embedded PNG
also retains the Fluent MIT notice and Twemoji attribution.


The application icon uses the Fluent Flat Smirking face (U+1F60F) from
the same pinned Microsoft Fluent Emoji revision, rasterized at 16, 20,
24, 32, 40, 48, 64, 128 and 256 pixels and embedded as a Windows icon
resource. The same upstream Fluent MIT notice applies.
