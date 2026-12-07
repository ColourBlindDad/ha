import importlib.util
from pathlib import Path
import unittest

path = Path(__file__).resolve().parents[1] / "components" / "tigo_monitor" / "barcode.py"
spec = importlib.util.spec_from_file_location("tigo_barcode", path)
barcode = importlib.util.module_from_spec(spec)
spec.loader.exec_module(barcode)


class BarcodeTest(unittest.TestCase):
    def test_examples(self):
        for label, address in (
            ("4-9A57A2L", "04C05B40009A57A2"),
            ("4-D0A001L", "04C05B4000D0A001"),
        ):
            with self.subTest(label=label):
                self.assertEqual(barcode.parse_barcode(label), bytes.fromhex(address))
                self.assertEqual(barcode.format_barcode(bytes.fromhex(address)), label)

    def test_lower_case(self):
        self.assertEqual(barcode.normalize_barcode("4-d0a001l"), "4-D0A001L")

    def test_padding(self):
        self.assertEqual(barcode.normalize_barcode("4-000D0A001L"), "4-D0A001L")

    def test_wrong_letter(self):
        with self.assertRaisesRegex(ValueError, "Barcode 4-D0A001Q: the last letter should be L"):
            barcode.parse_barcode("4-D0A001Q")

    def test_bad_formats(self):
        for label in ("", "4-1G", "4-D0A0010", " 4-D0A001L", "4/D0A001L",
                      "4-D0Q001L", "4-FFFFFFFFFFG", "44-D0A001L"):
            with self.subTest(label=label), self.assertRaises(ValueError):
                barcode.parse_barcode(label)


if __name__ == "__main__":
    unittest.main()
