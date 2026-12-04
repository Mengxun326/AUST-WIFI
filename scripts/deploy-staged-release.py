"""Run on the existing server after uploading audited, signed artifacts."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess

backup = Path('/www/backup/aust-wifi-release-20261204')
stage = backup / 'staging'
updates = Path('/www/wwwroot/47_121_180_250/aust-wifi')
site = Path('/www/wwwroot/austlogin.meng-xun.top')
rewrite = Path('/www/server/panel/vhost/rewrite/html_austlogin.meng-xun.top.conf')
nginx = '/www/server/nginx/sbin/nginx'

assert backup.is_dir() and site.is_dir() and updates.is_dir()
windows = json.loads((stage / 'windows-update.json').read_text())
android = json.loads((stage / 'android-update.json').read_text())
assert windows['latest'] == '4.2.2' and windows['manifest_version'] == 2
assert android['latest'] == '1.1.2' and android['version_code'] == 19 and android['signed']
assert android['package'] == 'top.mengxun.austwifi'
artifacts = [
    (windows, 'AUST-WIFI-Setup-4.2.2.exe', updates / 'releases'),
    (android, 'AUST-WIFI-Android-1.1.2.apk', updates / 'android/releases'),
]
for manifest, name, destination in artifacts:
    data = (stage / name).read_bytes()
    assert len(data) == manifest['size']
    assert hashlib.sha256(data).hexdigest() == manifest['sha256']
metadata = json.loads((stage / 'release.json').read_text())
assert metadata['windows']['url'] == windows['url']
assert metadata['android']['url'] == android['url']
assert metadata['windows']['size'] == windows['size']
assert metadata['android']['size'] == android['size']

changed = []

def install(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    baseline = backup / ('rollback-' + str(len(changed)))
    existed = destination.exists()
    if existed:
        shutil.copy2(destination, baseline)
    changed.append((destination, baseline if existed else None))
    temporary = destination.with_name(destination.name + '.release-next')
    shutil.copyfile(source, temporary)
    os.chmod(temporary, 0o644)
    os.replace(temporary, destination)

try:
    for manifest, name, destination in artifacts:
        install(stage / name, destination / name)
    # Preserve the website's original download URL for old bookmarks.
    install(stage / 'AUST-WIFI-Setup-4.2.2.exe', site / 'downloads/AUST-WIFI-Setup.exe')
    install(stage / 'AUST-WIFI-Android-1.1.2.apk', site / 'downloads/AUST-WIFI-Android.apk')

    original = rewrite.read_text()
    marker = '# AUST-WIFI release metadata cache'
    assert marker not in original, 'Review existing managed cache rules before redeploying'
    candidate = stage / 'rewrite-next.conf'
    candidate.write_text(original + '\n' + marker + '\n' + (stage / 'nginx-release.conf').read_text())
    install(candidate, rewrite)
    subprocess.run([nginx, '-t'], check=True)
    subprocess.run([nginx, '-s', 'reload'], check=True)

    install(stage / 'windows-update.json', updates / 'update.json')
    install(stage / 'android-update.json', updates / 'android/update.json')
    for name in ['script.js', 'styles.css', 'release.json']:
        install(stage / name, site / name)
    install(stage / 'app-logo.png', site / 'assets/app-logo.png')
    install(stage / 'index.html', site / 'index.html')
    # These historical screenshots expose a real example account or obsolete UI.
    for number in range(1, 5):
        image = site / f'images/screenshot-{number}.png'
        if image.exists():
            baseline = backup / ('rollback-' + str(len(changed)))
            shutil.copy2(image, baseline)
            changed.append((image, baseline))
            image.unlink()
except Exception:
    for destination, baseline in reversed(changed):
        if baseline is None:
            destination.unlink(missing_ok=True)
        else:
            shutil.copy2(baseline, destination)
    subprocess.run([nginx, '-t'], check=True)
    subprocess.run([nginx, '-s', 'reload'], check=True)
    raise

print('Published Windows 4.2.2 and Android 1.1.2 (19).')
print('Legacy manifests and download aliases retained; website updated.')
print('Rollback files: ' + str(backup))
