import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image
from build_emoji_atlas import generate, fluent_index, normalize, rasterize


SVG = '<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32"><circle cx="16" cy="16" r="15" fill="#ffcc00"/></svg>'


class AtlasTests(unittest.TestCase):
    def test_exact_tone_and_fallback_packing(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            fl = root / "fluent"
            tw = root / "twemoji"
            hand = fl / "assets" / "Thumbs up"
            hand.mkdir(parents=True)
            (hand / "metadata.json").write_text(json.dumps({
                "unicode": "1f44d",
                "unicodeSkintones": ["1f44d", "1f44d 1f3fb", "1f44d 1f3fc",
                                     "1f44d 1f3fb 200d 1f44d 1f3fc"]
            }))
            for folder in ["Default", "Light"]:
                flat = hand / folder / "Flat"
                flat.mkdir(parents=True)
                (flat / "thumb.svg").write_text(SVG)
            (fl / "LICENSE").write_text("Fixture MIT")
            tw_svg = tw / "assets" / "svg"
            tw_svg.mkdir(parents=True)
            (tw / "LICENSE-GRAPHICS").write_text("Fixture CC BY")
            for name in ["1f44d-1f3fc", "2764", "1f44d-1f3fb-200d-1f44d-1f3fc"]:
                (tw_svg / (name + ".svg")).write_text(SVG)
            index = fluent_index(fl)
            self.assertEqual(index[(0x1f44d,)].parent.parent.name, "Default")
            self.assertEqual(index[(0x1f44d, 0x1f3fb)].parent.parent.name, "Light")
            self.assertNotIn((0x1f44d, 0x1f3fc), index)
            self.assertNotIn((0x1f44d, 0x1f3fb, 0x200d, 0x1f44d, 0x1f3fc), index)
            self.assertEqual(normalize((0x2764, 0xfe0f)), (0x2764,))
            # Use distinct source colors to detect a wrong tile index.
            def test_tile(path):
                return Image.new("RGBA", (30, 30),
                                 (255, 0, 0, 255) if fl in path.parents else (0, 255, 0, 255))
            catalog = root / "emoji.tsv"
            glyphs = ["👍", "👍🏻", "👍🏼", "❤️", "👍🏻‍👍🏼", "🫠"] + ["👍"] * 59
            catalog.write_text("".join(f"E\tTest\t{g}\tfixture\n" for g in glyphs), encoding="utf-8")
            output = root / "out"
            with patch("build_emoji_atlas.rasterize", side_effect=test_tile):
                generate(catalog, fl, tw, output)
            mapping = (output / "emoji-atlas.map").read_bytes()
            self.assertEqual(mapping[:6], bytes([1, 1, 2, 2, 2, 0]))
            self.assertEqual(len(mapping), 65)
            self.assertEqual((output / "emoji-atlas.catalog.tsv").read_bytes(), catalog.read_bytes())
            with Image.open(output / "emoji-atlas.png") as atlas:
                self.assertEqual(atlas.size, (2048, 64))
                self.assertEqual(atlas.getpixel((1, 1)), (255, 0, 0, 255))
                self.assertEqual(atlas.getpixel((65, 1)), (0, 255, 0, 255))
                self.assertEqual(atlas.getpixel((160, 1)), (0, 0, 0, 0))
                self.assertEqual(atlas.getpixel((63, 1)), (0, 0, 0, 0))
                self.assertEqual(atlas.getpixel((1, 33)), (255, 0, 0, 255))
                self.assertIn("Fixture MIT", atlas.info["Fluent Emoji license"])

    @unittest.skipUnless(importlib.util.find_spec("cairosvg"), "CairoSVG unavailable")
    def test_real_svg_raster(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "fixture.svg"
            path.write_text(SVG)
            image = rasterize(path)
            self.assertEqual(image.size, (30, 30))
            self.assertEqual(image.getpixel((15, 15)), (255, 204, 0, 255))
            self.assertEqual(image.getpixel((0, 0))[3], 0)


if __name__ == "__main__":
    unittest.main()
