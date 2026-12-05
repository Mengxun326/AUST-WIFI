"""Validate a native Windows bundle; only --apply writes deployment files.

The trusted header must be provisioned separately, not taken from the bundle.
Android artifacts, Nginx configuration and website source files are untouched.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import shutil
import tempfile
import uuid


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def verify_manifest(manifest, trusted_header):
    header = trusted_header.read_text(encoding="utf-8-sig")
    numbers = []
    for name in ("MODULUS", "EXPONENT"):
        match = re.search(r'APP_UPDATE_SIGNATURE_' + name + r' "([A-Za-z0-9+/=]+)"', header)
        if not match:
            raise ValueError("Trusted client public key is missing")
        numbers.append(int.from_bytes(base64.b64decode(match[1], validate=True), "big"))
    modulus, exponent = numbers
    payload = base64.b64decode(manifest["payload"], validate=True)
    signature = base64.b64decode(manifest["signature"], validate=True)
    size = (modulus.bit_length() + 7) // 8
    if size < 256 or len(signature) != size or int.from_bytes(signature, "big") >= modulus:
        raise ValueError("Invalid RSA signature size")
    digest_info = bytes.fromhex("3031300d060960864801650304020105000420") + hashlib.sha256(payload).digest()
    expected = b"\x00\x01" + b"\xff" * (size - len(digest_info) - 3) + b"\x00" + digest_info
    actual = pow(int.from_bytes(signature, "big"), exponent, modulus).to_bytes(size, "big")
    if actual != expected:
        raise ValueError("Update signature rejected by trusted client key")
    fields = json.loads(payload)
    if not isinstance(fields, dict) or any(manifest.get(key) != value for key, value in fields.items()):
        raise ValueError("Signed and legacy fields differ")
    if manifest.get("manifest_version") != 2 or manifest.get("signature_algorithm") != "rsa-sha256-pkcs1-v1_5":
        raise ValueError("Unsupported manifest envelope")
    return fields


def validate_bundle(bundle, trusted_header, allow_prerelease=False):
    manifest = verify_manifest(read_json(bundle / "update.json"), trusted_header)
    version = manifest["latest"]
    if not isinstance(version, str) or not re.fullmatch(r"\d+\.\d+\.\d+(?:-[A-Za-z0-9.-]+)?", version):
        raise ValueError("Invalid version")
    if "-" in version and not allow_prerelease:
        raise ValueError("Prerelease cannot be promoted without --allow-prerelease")
    name = f"AUST-WIFI-Setup-{version}.exe"
    expected_url = "https://www.meng-xun.top/aust-wifi/releases/" + name
    if manifest["url"] != expected_url or type(manifest["size"]) is not int or not 0 < manifest["size"] <= 256 * 1024 * 1024:
        raise ValueError("Invalid installer metadata")
    installer = bundle / name
    if installer.is_symlink() or not installer.is_file():
        raise ValueError("Installer must be a regular bundle file")
    if installer.stat().st_size != manifest["size"] or hashlib.sha256(installer.read_bytes()).hexdigest() != manifest["sha256"]:
        raise ValueError("Installer hash or size differs from signed metadata")
    metadata = read_json(bundle / "release.json")
    for key, value in (("version", version), ("url", expected_url), ("size", manifest["size"])):
        if metadata["windows"][key] != value:
            raise ValueError("Website Windows metadata mismatch")
    return manifest, metadata, installer


def replace_file(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=destination.parent, prefix=".native-release-", delete=False) as stream:
        temporary = Path(stream.name)
    try:
        shutil.copyfile(source, temporary)
        temporary.chmod(0o644)
        temporary.replace(destination)
    finally:
        temporary.unlink(missing_ok=True)


def version_key(value):
    if not re.fullmatch(r"\d+\.\d+\.\d+(?:-[A-Za-z0-9.-]+)?", value):
        raise ValueError("Invalid published version")
    core, separator, prerelease = value.partition("-")
    identifiers = tuple((0, int(item)) if item.isdigit() else (1, item)
                        for item in prerelease.split(".")) if separator else ()
    return tuple(map(int, core.split("."))), not separator, identifiers


def deploy(bundle, trusted_header, updates, site, backup_root, apply=False, allow_prerelease=False):
    manifest, metadata, installer = validate_bundle(bundle, trusted_header, allow_prerelease)
    updates, site = updates.resolve(strict=True), site.resolve(strict=True)
    current = verify_manifest(read_json(updates / "update.json"), trusted_header)
    if version_key(manifest["latest"]) < version_key(current["latest"]):
        raise ValueError("Refusing to downgrade the published Windows version")
    if metadata.get("android") != read_json(site / "release.json").get("android"):
        raise ValueError("Android metadata changed; refresh the Windows-only bundle")
    # Never replace different bytes under a previously published immutable version URL.
    published = updates / "releases" / installer.name
    if published.exists() and hashlib.sha256(published.read_bytes()).hexdigest() != manifest["sha256"]:
        raise ValueError("Version URL already contains a different installer")
    operations = [
        (installer, published, updates),
        (installer, site / "downloads" / "AUST-WIFI-Setup.exe", site),
        (bundle / "update.json", updates / "update.json", updates),
        (bundle / "release.json", site / "release.json", site),
    ]
    for _, destination, root in operations:
        if not destination.resolve().is_relative_to(root):
            raise ValueError("Deployment destination escapes its site root")
    if not apply:
        return {"version": manifest["latest"], "mode": "dry-run", "files": [str(item[1]) for item in operations]}
    backup = backup_root.resolve() / ("native-" + manifest["latest"] + "-" + uuid.uuid4().hex)
    backup.mkdir(parents=True)
    changed = []
    try:
        for index, (source, destination, _) in enumerate(operations):
            baseline = backup / str(index) if destination.exists() else None
            if baseline is not None:
                shutil.copy2(destination, baseline)
            changed.append((destination, baseline))
            (backup / "rollback.json").write_text(json.dumps([
                {"destination": str(path), "baseline": str(old) if old else None}
                for path, old in changed
            ], indent=2), encoding="utf-8")
            replace_file(source, destination)
    except Exception:
        for destination, baseline in reversed(changed):
            if baseline is None:
                destination.unlink(missing_ok=True)
            else:
                replace_file(baseline, destination)
        raise
    return {"version": manifest["latest"], "mode": "applied", "backup": str(backup)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bundle", type=Path, required=True)
    parser.add_argument("--trusted-header", type=Path, required=True)
    parser.add_argument("--updates-root", type=Path, required=True)
    parser.add_argument("--site-root", type=Path, required=True)
    parser.add_argument("--backup-root", type=Path, required=True)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--allow-prerelease", action="store_true")
    args = parser.parse_args()
    print(json.dumps(deploy(args.bundle, args.trusted_header, args.updates_root, args.site_root,
                           args.backup_root, args.apply, args.allow_prerelease), indent=2))


if __name__ == "__main__":
    main()
