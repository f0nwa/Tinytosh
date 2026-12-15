// Запуск из корня с установленными Playwright и Chromium: node tests/pixel_mac_ui_test.cjs
const { chromium } = require('playwright');
const { readFileSync } = require('node:fs');
const assert = require('node:assert/strict');
const read = path => readFileSync(path, 'utf8');

async function webPanel(page) {
    // DOM общей формы без загрузки Tauri. Плата отдаёт флажки без disabled.
    const html = read('TinytoshPC/src/index.html')
        .replace(/<script.*?<\/script>/g, '').replace(/<link[^>]*>/g, '')
        .replaceAll('sortable-item hidden', 'sortable-item')
        .replace('name="show_pixel_mac" disabled', 'name="show_pixel_mac"')
        .replace('name="pixel_mac_reactions" disabled', 'name="pixel_mac_reactions" checked')
        .replace('</form>', '<button type="submit">save</button></form>');
    await page.setContent(html);
    await page.evaluate(() => {
        window.fetch = async (path, options) => {
            if (path !== '/save') return new Promise(() => {});
            window.saved = JSON.parse(options.body);
            return { ok: true };
        };
    });
    for (const name of ['WebI18n', 'WebAppJs']) {
        const content = read('TinytoshESP32/' + name + '.h').split('R"rawliteral(')[1].split(')rawliteral"')[0];
        await page.addScriptTag({ content });
    }
    const result = await page.evaluate(() => {
        window.applyUiLanguage('ru');
        const show = document.querySelector('#showPixelMac');
        const reactions = document.querySelector('#pixelMacReactions');
        const visible = () => !reactions.disabled && !reactions.closest('.collapsible').classList.contains('hidden');
        const before = visible();
        show.click();
        const after = visible();
        reactions.click();
        show.click();
        document.querySelector('form').dispatchEvent(new Event('submit', { cancelable: true }));
        return [before, after, visible(), window.saved.screens.pixel_mac_reactions];
    });
    assert.deepEqual(result, [false, true, false, 0]);
}

async function bridge(page) {
    await page.route('http://tinytosh.local/**', async route => {
        const name = new URL(route.request().url()).pathname.slice(1) || 'index.html';
        const types = { 'index.html': 'text/html', 'styles.css': 'text/css',
            'main.js': 'application/javascript', 'i18n.js': 'application/javascript' };
        if (!types[name]) return route.abort();
        let body = read('TinytoshPC/src/' + name);
        if (name === 'main.js') body += `
            window.loadTestConfig = async () => {
                isConnected = true;
                formDirty = false;
                isConfigLoaded = false;
                await fetchDeviceData(false);
            };`;
        await route.fulfill({ body, contentType: types[name] });
    });
    await page.addInitScript(() => {
        window.__TAURI__ = { core: { invoke: async (cmd, args) => {
            if (cmd === 'get_ports') return { ports: [], status_text: '' };
            if (cmd === 'fetch_device_data') return JSON.stringify({ config: window.config, status: {} });
            if (cmd === 'save_device_settings') window.saved = JSON.parse(args.jsonPayload);
            return true;
        } } };
    });
    await page.goto('http://tinytosh.local/');
    for (const [show, option] of [[1, undefined], [1, 1], [0, 1], [undefined, undefined], [1, undefined]]) {
        const result = await page.evaluate(async ([show, option]) => {
            const groups = 'general hardware theme night calendar weather aqi daylight moon iss flight population stocks crypto currency printer';
            window.config = Object.fromEntries(groups.split(' ').map(key => [key, {}]));
            window.config.general.ui_lang = 'ru';
            window.config.screens = { show_time: 1, show_pixel_mac: show, pixel_mac_reactions: option,
                order: Array.from({length: show === undefined ? 15 : 16}, (_, i) => i).join(',') };
            window.saved = null;
            await window.loadTestConfig();
            const cb = document.querySelector('#showPixelMac');
            const rc = document.querySelector('#pixelMacReactions');
            const visible = () => !rc.disabled && !rc.closest('.collapsible').classList.contains('hidden');
            const before = visible();
            if (option !== undefined) {
                if (cb.checked) rc.click();
                cb.click();
            }
            const save = document.querySelector('#save-settings-btn');
            save.disabled = false;
            save.click();
            return [before, visible(), window.saved.screens.pixel_mac_reactions];
        }, [show, option]);
        assert.deepEqual(result, option === undefined ? [false, false, undefined]
            : show ? [true, false, 0] : [false, true, 1]);
    }
}

(async () => {
    const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH });
    try {
        for (const check of [webPanel, bridge]) {
            const page = await browser.newPage();
            const errors = [];
            page.on('pageerror', error => errors.push(error.message));
            await check(page);
            assert.deepEqual(errors, []);
            await page.close();
        }
    } finally {
        await browser.close();
    }
})();
