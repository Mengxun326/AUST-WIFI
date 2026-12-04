import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1] / "files/austnet"

class SecurityRegression(unittest.TestCase):
    def test_no_password_response(self):
        source = (ROOT / "web.lua").read_text()
        self.assertNotIn("payload.password", source)
        self.assertIn('payload.hasPassword = c.password ~= ""', source)

    def test_no_password_prefill(self):
        source = (ROOT / "austnet.htm").read_text()
        self.assertNotIn("originalPassword", source)
        self.assertNotIn("data.password", source)

    def test_retry_guard(self):
        source = (ROOT / "austnet.lua").read_text()
        self.assertIn("if paused then", source)
        self.assertIn("math.min(3600,", source)

if __name__ == "__main__":
    unittest.main()
