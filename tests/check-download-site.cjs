const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const http = require('node:http');
const { chromium } = require('../build/site-check/node_modules/playwright');

(async () => {
    const root = path.resolve(__dirname, '../website');
    const server = http.createServer((request, response) => {
        const name = new URL(request.url, 'http://localhost').pathname;
        const file = path.resolve(root, '.' + (name === '/' ? '/index.html' : name));
        if (!file.startsWith(root + path.sep) || !fs.existsSync(file)) {
            response.writeHead(404).end();
            return;
        }
        const types = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.json': 'application/json', '.css': 'text/css', '.png': 'image/png' };
        response.setHeader('Content-Type', types[path.extname(file)] || 'application/octet-stream');
        fs.createReadStream(file).pipe(response);
    });
    await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
    let browser;
    try {
        browser = await chromium.launch({ headless: true, executablePath: 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe' });
        const url = process.argv[2] || `http://127.0.0.1:${server.address().port}/`;
        for (const viewport of [{ width: 1440, height: 1000 }, { width: 390, height: 844 }]) {
            const page = await browser.newPage({ viewport });
            const errors = [];
            page.on('pageerror', error => errors.push(error.message));
            await page.route('https://fonts.googleapis.com/**', route => route.abort());
            await page.goto(url, { waitUntil: 'domcontentloaded' });
            await page.locator('#windows-version').filter({ hasText: '4.2.2' }).waitFor();
            await page.locator('#android-version').filter({ hasText: '1.1.2' }).waitFor();
            assert.equal(await page.locator('#windows-download').getAttribute('href'), 'https://www.meng-xun.top/aust-wifi/releases/AUST-WIFI-Setup-4.2.2.exe');
            assert.equal(await page.locator('#android-download').getAttribute('href'), 'https://www.meng-xun.top/aust-wifi/android/releases/AUST-WIFI-Android-1.1.2.apk');
            const overflow = await page.evaluate(() => document.documentElement.scrollWidth > innerWidth);
            assert.equal(overflow, false, 'horizontal page overflow');
            assert.equal(errors.length, 0, errors.join('\n'));
            if (viewport.width < 768) {
                await page.locator('.mobile-menu-toggle').click();
                await page.locator('.nav-links a[href="#download"]').click();
                assert.equal(await page.locator('.mobile-menu-toggle').getAttribute('aria-expanded'), 'false');
            }
            await page.locator('#download').scrollIntoViewIfNeeded();
            await page.screenshot({ path: path.resolve(__dirname, `../build/site-check/download-${viewport.width}.png`), fullPage: true });
            await page.close();
        }
        console.log('Download site checks passed: desktop and mobile, both versioned links, no script errors or horizontal overflow.');
    } finally {
        if (browser) await browser.close();
        await new Promise(resolve => server.close(resolve));
    }
})().catch(error => { console.error(error.message); process.exitCode = 1; });
