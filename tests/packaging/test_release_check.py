import importlib.util
from pathlib import Path
import unittest

PATH = Path(__file__).resolve().parents[2] / "tools/Check-Release-Update.py"
SPEC = importlib.util.spec_from_file_location("release_check", PATH)
tool = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(tool)


def release(tag="v2.0", label="Windows update from 1.20, 1.21", **asset):
    return {"tag_name": tag, "assets": [{
        "name": tool.ASSET, "label": label, "state": "uploaded", "size": 5, "digest": "sha256:" + "a" * 64,
        "browser_download_url": f"https://github.com/{tool.REPOSITORY}/releases/download/{tag}/{tool.ASSET}", **asset}]}


class ReleaseCheck(unittest.TestCase):
    def test_offered(self):
        self.assertEqual(tool.check(release()), ("2.0", ["1.20", "1.21"], ""))
        feed = [release(), release("beta-1.21", "Windows update from 1.20")]
        self.assertEqual(tool.offered(feed, "1.20"), "2.0")
        self.assertIsNone(tool.offered(feed, "1.19"))

    def test_not_offered(self):
        for bad in (release(label="Windows update for older versions"), release(label="Windows update from 2.0"),
                    release(digest=None), release(state="new"), release(browser_download_url="https://example.com/x"),
                    {"tag_name": "v2.0", "assets": []}, {**release(), "draft": True}):
            self.assertEqual(tool.check(bad)[1], [])
            self.assertTrue(tool.check(bad)[2])


if __name__ == "__main__":
    unittest.main()
