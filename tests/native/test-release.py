"""Exercise the real signed local bundle using disposable deployment directories."""
import importlib.util
import json
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("native_deploy", ROOT / "scripts/deploy-native-release.py")
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


class NativeReleaseTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="aust-native-release-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        receipt = release.read_json(ROOT / "build/native-release-receipt.json")
        self.bundle = self.root / "bundle"
        shutil.copytree(receipt["bundle"], self.bundle)
        self.header = ROOT / "app_config.h"
        self.updates = self.root / "server/updates"
        self.site = self.root / "server/site"
        self.backup = self.root / "backups"
        self.updates.mkdir(parents=True)
        (self.site / "downloads").mkdir(parents=True)
        shutil.copyfile(ROOT / "website/release.json", self.site / "release.json")
        (self.site / "downloads/AUST-WIFI-Setup.exe").write_bytes(b"old installer")
        shutil.copyfile(ROOT / "installer/update.json", self.updates / "update.json")
        self.installer = next(self.bundle.glob("*.exe"))

    def deploy(self, **kwargs):
        return release.deploy(self.bundle, self.header, self.updates, self.site, self.backup,
                              allow_prerelease=True, **kwargs)

    def server_files(self):
        return {str(path.relative_to(self.root / "server")): path.read_bytes()
                for path in (self.root / "server").rglob("*") if path.is_file()}

    def change_json(self, name, change):
        path = self.bundle / name
        content = release.read_json(path)
        change(content)
        path.write_text(json.dumps(content), encoding="utf-8")

    def test_default_is_read_only(self):
        before = self.server_files()
        self.assertEqual(self.deploy()["mode"], "dry-run")
        self.assertEqual(self.server_files(), before)
        self.assertFalse(self.backup.exists())

    def test_candidate_requires_explicit_permission(self):
        with self.assertRaisesRegex(ValueError, "Prerelease"):
            release.validate_bundle(self.bundle, self.header)

    def test_signature_tampering_is_rejected(self):
        self.change_json("update.json", lambda data: data.update(signature="AA=="))
        with self.assertRaisesRegex(ValueError, "signature"):
            self.deploy(apply=True)
        self.assertFalse(self.backup.exists())

    def test_legacy_field_tampering_is_rejected(self):
        self.change_json("update.json", lambda data: data.update(latest="99.0.0"))
        with self.assertRaisesRegex(ValueError, "legacy"):
            self.deploy()

    def test_installer_tampering_is_rejected(self):
        self.installer.write_bytes(b"tampered installer")
        with self.assertRaisesRegex(ValueError, "hash or size"):
            self.deploy(apply=True)
        self.assertFalse(self.backup.exists())

    def test_website_windows_mismatch_is_rejected(self):
        self.change_json("release.json", lambda data: data["windows"].update(version="99.0.0"))
        with self.assertRaisesRegex(ValueError, "Windows metadata"):
            self.deploy()

    def test_android_drift_is_rejected(self):
        self.change_json("release.json", lambda data: data["android"].update(version="99.0.0"))
        with self.assertRaisesRegex(ValueError, "Android metadata"):
            self.deploy(apply=True)
        self.assertFalse(self.backup.exists())

    def test_immutable_version_cannot_be_overwritten(self):
        destination = self.updates / "releases" / self.installer.name
        destination.parent.mkdir()
        destination.write_bytes(b"previously published different bytes")
        with self.assertRaisesRegex(ValueError, "different installer"):
            self.deploy(apply=True)

    def test_downgrade_is_rejected(self):
        shutil.copyfile(self.bundle / "update.json", self.updates / "update.json")
        shutil.copyfile(ROOT / "installer/update.json", self.bundle / "update.json")
        shutil.copyfile(ROOT / "website/release.json", self.bundle / "release.json")
        shutil.copyfile(ROOT / "installer/AUST-WIFI-Setup-4.2.2.exe", self.bundle / "AUST-WIFI-Setup-4.2.2.exe")
        with self.assertRaisesRegex(ValueError, "downgrade"):
            self.deploy(apply=True)
        self.assertFalse(self.backup.exists())

    def test_version_order(self):
        self.assertLess(release.version_key("5.0.0-rc.3"), release.version_key("5.0.0"))
        self.assertLess(release.version_key("5.0.0-rc.3"), release.version_key("5.0.0-rc.10"))
        self.assertLess(release.version_key("4.2.2"), release.version_key("5.0.0-rc.3"))

    def test_apply_preserves_android_and_retains_backup(self):
        android = release.read_json(self.site / "release.json")["android"]
        result = self.deploy(apply=True)
        self.assertEqual(result["mode"], "applied")
        self.assertEqual(release.read_json(self.site / "release.json")["android"], android)
        self.assertTrue((Path(result["backup"]) / "rollback.json").is_file())
        self.assertEqual((self.site / "downloads/AUST-WIFI-Setup.exe").read_bytes(), self.installer.read_bytes())
        self.assertEqual(self.deploy()["mode"], "dry-run")

    def test_partial_deployment_rolls_back(self):
        before = self.server_files()
        original = release.replace_file
        calls = 0

        def fail_once(source, destination):
            nonlocal calls
            calls += 1
            if calls == 3:
                raise OSError("synthetic disk failure")
            original(source, destination)

        with patch.object(release, "replace_file", side_effect=fail_once):
            with self.assertRaisesRegex(OSError, "synthetic disk"):
                self.deploy(apply=True)
        self.assertEqual(self.server_files(), before)


if __name__ == "__main__":
    unittest.main(verbosity=2)
