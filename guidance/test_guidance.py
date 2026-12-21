import json
from pathlib import Path
import shutil
import tempfile
import unittest

import publish


class GuidanceTest(unittest.TestCase):
    def test_stable_output(self):
        data = publish.generate()
        self.assertEqual(data, publish.generate())
        ids = {t["id"] for t in json.loads(data)["topics"]}
        self.assertTrue({"table-setup", "connect-kiki", "port-instructions", "upgrade-instructions"} <= ids)

    def test_reject_invalid_sources(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder) / "library"
            shutil.copytree(publish.ROOT, root)
            for field, value in [("id", "startup"), ("id", "connect-kiki"),
                                 ("file", "../catalog.json"), ("section", "unknown")]:
                doc = json.loads((publish.ROOT / "catalog.json").read_text(encoding="utf-8"))
                doc["topics"][0][field] = value
                (root / "catalog.json").write_text(json.dumps(doc), encoding="utf-8")
                with self.subTest(field=field), self.assertRaises(ValueError):
                    publish.generate(root)
