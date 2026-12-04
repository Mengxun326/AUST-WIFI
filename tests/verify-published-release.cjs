const fs = require('node:fs');
const crypto = require('node:crypto');
const assert = require('node:assert/strict');

(async () => {
    const remote = process.argv.includes('--remote');
    const base = 'https://www.meng-xun.top/aust-wifi/';
    const read = async (name, local) => {
        if (!remote) return fs.readFileSync(local);
        const response = await fetch(base + name, { cache: 'no-store', signal: AbortSignal.timeout(90000) });
        assert(response.ok, `${name}: HTTP ${response.status}`);
        return Buffer.from(await response.arrayBuffer());
    };
    const windows = JSON.parse(await read('update.json', 'installer/update.json'));
    const android = JSON.parse(await read('android/update.json', 'installer/android/update.json'));
    const header = fs.readFileSync('app_config.h', 'utf8');
    const field = name => Buffer.from(header.match(new RegExp(name + ' "([^"\\r\\n]+)'))[1], 'base64').toString('base64url');
    const key = crypto.createPublicKey({ key: { kty: 'RSA', n: field('APP_UPDATE_SIGNATURE_MODULUS'), e: field('APP_UPDATE_SIGNATURE_EXPONENT') }, format: 'jwk' });
    assert(crypto.verify('RSA-SHA256', Buffer.from(windows.payload, 'base64'), key, Buffer.from(windows.signature, 'base64')), 'RSA update signature');
    const payload = JSON.parse(Buffer.from(windows.payload, 'base64'));
    for (const name of Object.keys(payload)) assert.deepEqual(windows[name], payload[name], 'legacy and signed field: ' + name);
    assert.equal(windows.latest, '4.2.2');
    assert.equal(android.latest, '1.1.2');
    assert.equal(android.version_code, 19);
    assert.equal(android.package, 'top.mengxun.austwifi');
    assert.equal(android.signed, true);
    assert(android.version_code > 16, 'older Android must detect update');
    for (const [manifest, relative, local] of [
        [windows, 'releases/AUST-WIFI-Setup-4.2.2.exe', 'installer/AUST-WIFI-Setup-4.2.2.exe'],
        [android, 'android/releases/AUST-WIFI-Android-1.1.2.apk', 'installer/android/AUST-WIFI-Android-1.1.2.apk']
    ]) {
        assert.equal(manifest.url, base + relative);
        const bytes = await read(relative, local);
        assert.equal(bytes.length, manifest.size, 'download size');
        assert.equal(crypto.createHash('sha256').update(bytes).digest('hex'), manifest.sha256, 'download SHA-256');
        console.log(`${relative}: complete download and hash verified`);
    }
    const metadata = JSON.parse(fs.readFileSync('website/release.json'));
    assert.equal(metadata.windows.size, windows.size);
    assert.equal(metadata.android.size, android.size);
    console.log('Release checks passed: signed Windows manifest, legacy fields, Android upgrade version, both artifacts and website metadata.');
})().catch(error => { console.error(error.message); process.exitCode = 1; });
