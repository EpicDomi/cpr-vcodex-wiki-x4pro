import pathlib
import unittest


JS_PATH = pathlib.Path(__file__).resolve().parents[2] / "src" / "network" / "html" / "js" / "epub-optimizer.js"


class EpubOptimizerFallbackTest(unittest.TestCase):
    """An image that fails to convert keeps its original bytes, so it must also keep
    its original name, and references to it must not be rewritten to a .jpg."""

    @classmethod
    def setUpClass(cls):
        cls.source = JS_PATH.read_text(encoding="utf-8")

    def test_failed_conversion_preserves_original_path(self):
        self.assertIn("meta.processingError ? path :", self.source)

    def test_failed_conversion_drops_reference_rename(self):
        # Images are converted in a first pass and references rewritten afterwards
        # from `renamed`, so removing the entry on failure keeps references intact.
        self.assertIn("if (meta.processingError) delete renamed[path];", self.source)
        first_pass = self.source.index("// First pass: process images")
        rewrite = self.source.index("Object.entries(renamed)")
        self.assertLess(first_pass, rewrite)


if __name__ == "__main__":
    unittest.main()
