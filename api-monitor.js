(function () {
    const MONITOR_LAT = 51.5074;
    const MONITOR_LON = -0.1278;
    const MONITOR_COUNTRY = 'GB';
    const MONITOR_TIMEZONE = 'Europe/London';
    const MONITOR_TIMEOUT_MS = 15000;
    const MONITOR_REFRESH_MS = 5 * 60 * 1000;

    const HTTP_STATUS_NAMES = {
        400: 'Bad Request', 401: 'Unauthorized', 402: 'Payment Required', 403: 'Forbidden', 404: 'Not Found',
        408: 'Request Timeout', 429: 'Too Many Requests', 500: 'Internal Server Error', 502: 'Bad Gateway',
        503: 'Service Unavailable', 504: 'Gateway Timeout'
    };

    const monitorYear = new Date().getFullYear();
    const monitorToday = new Date().toISOString().slice(0, 10);

    // mode 'full': real request with London as location, JSON response is validated.
    // mode 'reach': no CORS / opaque check — verifies server reachability.
    const API_ENDPOINTS = [
        { screenEn: '📍 Location', screenRu: '📍 Геолокация', host: 'ipwho.is', mode: 'full',
          url: 'https://ipwho.is/',
          isValid: d => d && d.success === true && d.latitude !== undefined },
        { screenEn: '📅 Calendar', screenRu: '📅 Календарь', host: 'date.nager.at', mode: 'full',
          url: `https://date.nager.at/api/v3/PublicHolidays/${monitorYear}/${MONITOR_COUNTRY}`,
          isValid: d => Array.isArray(d) && d.length > 0 },
        { screenEn: '🌤️ Weather', screenRu: '🌤️ Погода', host: 'api.open-meteo.com', mode: 'full',
          url: `https://api.open-meteo.com/v1/forecast?latitude=${MONITOR_LAT}&longitude=${MONITOR_LON}&current=temperature_2m,weather_code`,
          isValid: d => d && d.current && d.current.temperature_2m !== undefined },
        { screenEn: '🍃 Air Quality', screenRu: '🍃 Качество воздуха', host: 'air-quality-api.open-meteo.com', mode: 'full',
          url: `https://air-quality-api.open-meteo.com/v1/air-quality?latitude=${MONITOR_LAT}&longitude=${MONITOR_LON}&current=pm2_5,pm10`,
          isValid: d => d && d.current && d.current.pm10 !== undefined },
        { screenEn: '☀️ Daylight', screenRu: '☀️ Световой день', host: 'api.sunrise-sunset.org', mode: 'full',
          url: `https://api.sunrise-sunset.org/json?lat=${MONITOR_LAT}&lng=${MONITOR_LON}&tzid=${MONITOR_TIMEZONE}`,
          isValid: d => d && d.status === 'OK' && d.results },
        { screenEn: '🌑 Moon', screenRu: '🌑 Фаза Луны', host: 'api.sunrise-sunset.org/v2', mode: 'full',
          url: `https://api.sunrise-sunset.org/v2?date=${monitorToday}&lat=${MONITOR_LAT}&lng=${MONITOR_LON}&tz=${MONITOR_TIMEZONE}`,
          isValid: d => d && typeof d.moon_phase === 'string' && d.moon_illumination !== undefined },
        { screenEn: '🛰️ ISS Tracker', screenRu: '🛰️ Трекер МКС', host: 'api.wheretheiss.at', mode: 'full',
          url: 'https://api.wheretheiss.at/v1/satellites/25544',
          isValid: d => d && d.latitude !== undefined },
        { screenEn: '🛰️ ISS Tracker', screenRu: '🛰️ Трекер МКС', host: 'api.wheretheiss.at (country)', mode: 'full',
          url: `https://api.wheretheiss.at/v1/coordinates/${MONITOR_LAT},${MONITOR_LON}`,
          isValid: d => d && d.country_code !== undefined },
        { screenEn: '🛩️ Flight Radar', screenRu: '🛩️ Радар полётов', host: 'opendata.adsb.fi', mode: 'reach',
          url: `https://opendata.adsb.fi/api/v3/lat/${MONITOR_LAT}/lon/${MONITOR_LON}/dist/25` },
        { screenEn: '🛩️ Flight Radar', screenRu: '🛩️ Радар полётов', host: 'api.adsb.lol (fallback / routes)', mode: 'reach',
          url: 'https://api.adsb.lol/api/0/routeset' },
        { screenEn: '🛩️ Flight Radar', screenRu: '🛩️ Радар полётов', host: 'api.adsbdb.com', mode: 'full',
          url: 'https://api.adsbdb.com/v0/aircraft/4CA87C',
          isValid: d => d && d.response && d.response.aircraft },
        { screenEn: '🌍 Population', screenRu: '🌍 Население', host: 'api.worldbank.org', mode: 'full',
          url: 'https://api.worldbank.org/v2/country/WLD/indicator/SP.POP.TOTL?format=json&mrnev=1',
          isValid: d => Array.isArray(d) && Array.isArray(d[1]) && d[1].length > 0 },
        { screenEn: '📊 Stock', screenRu: '📊 Акции', host: 'query1.finance.yahoo.com', mode: 'reach',
          url: 'https://query1.finance.yahoo.com/v8/finance/chart/AAPL' },
        { screenEn: '📊 Stock', screenRu: '📊 Акции', host: 'query2.finance.yahoo.com', mode: 'reach',
          url: 'https://query2.finance.yahoo.com/v8/finance/chart/AAPL' },
        { screenEn: '📈 Crypto', screenRu: '📈 Крипта', host: 'api.coinlore.net', mode: 'full',
          url: 'https://api.coinlore.net/api/ticker/?id=90',
          isValid: d => Array.isArray(d) && d[0] && d[0].price_usd !== undefined },
        { screenEn: '💱 Currency', screenRu: '💱 Валюты', host: 'cdn.jsdelivr.net (currency-api)', mode: 'full',
          url: 'https://cdn.jsdelivr.net/npm/@fawazahmed0/currency-api@latest/v1/currencies/usd.min.json',
          isValid: d => d && d.usd && d.usd.eur !== undefined },
        { screenEn: '💱 Currency', screenRu: '💱 Валюты', host: 'latest.currency-api.pages.dev (fallback)', mode: 'full',
          url: 'https://latest.currency-api.pages.dev/v1/currencies/usd.min.json',
          isValid: d => d && d.usd && d.usd.eur !== undefined },
    ];

    const monitorRows = document.getElementById('api-monitor-rows');
    const monitorSummary = document.getElementById('api-monitor-summary');
    const monitorCheckAll = document.getElementById('api-check-all');
    if (!monitorRows || !monitorSummary || !monitorCheckAll) return;

    const monitorResults = new Array(API_ENDPOINTS.length).fill(null);
    let monitorLastRun = 0;

    function isRu() {
        return document.documentElement.lang === 'ru';
    }

    function formatResultText(res) {
        const ru = isRu();
        if (!res || res.state === 'checking') return ru ? 'Проверка…' : 'Checking…';
        if (res.state === 'ok') {
            if (res.kind === 'reachable') return `${ru ? 'Доступен' : 'Reachable'} · ${res.elapsed}`;
            return `${ru ? 'ОК' : 'OK'} · ${res.elapsed}`;
        }
        if (res.kind === 'timeout') return ru ? 'Таймаут' : 'Timed out';
        if (res.kind === 'network') return ru ? 'Недоступен' : 'Unreachable';
        if (res.kind === 'bad_json') return ru ? 'Неожиданный ответ' : 'Unexpected response';
        if (res.kind === 'http') {
            const name = HTTP_STATUS_NAMES[res.code];
            return name ? `HTTP ${res.code} (${name})` : `HTTP ${res.code}`;
        }
        return ru ? 'Ошибка' : 'Error';
    }

    async function checkEndpoint(endpoint) {
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), MONITOR_TIMEOUT_MS);
        const startedAt = performance.now();
        const elapsed = () => Math.round(performance.now() - startedAt) + (isRu() ? ' мс' : ' ms');

        try {
            if (endpoint.mode === 'reach') {
                await fetch(endpoint.url, { mode: 'no-cors', cache: 'no-store', signal: controller.signal });
                return { state: 'ok', kind: 'reachable', elapsed: elapsed() };
            }
            const res = await fetch(endpoint.url, { cache: 'no-store', signal: controller.signal });
            if (!res.ok) {
                return { state: 'error', kind: 'http', code: res.status };
            }
            const data = await res.json();
            if (!endpoint.isValid(data)) {
                return { state: 'error', kind: 'bad_json' };
            }
            return { state: 'ok', kind: 'full', elapsed: elapsed() };
        } catch (err) {
            if (err && err.name === 'AbortError') return { state: 'error', kind: 'timeout' };
            return { state: 'error', kind: 'network' };
        } finally {
            clearTimeout(timer);
        }
    }

    function renderSummary() {
        const ru = isRu();
        const total = API_ENDPOINTS.length;
        const done = monitorResults.filter(r => r && r.state !== 'checking');
        const okCount = done.filter(r => r.state === 'ok').length;
        const errCount = done.filter(r => r.state === 'error').length;

        if (done.length < total) {
            monitorSummary.textContent = ru
                ? `Проверка… (${done.length}/${total})`
                : `Checking… (${done.length}/${total})`;
            monitorSummary.classList.remove('has-errors');
            return;
        }
        if (errCount === 0) {
            monitorSummary.textContent = ru
                ? `Все ${total} API работают`
                : `All ${total} APIs operational`;
            monitorSummary.classList.remove('has-errors');
        } else {
            monitorSummary.textContent = ru
                ? `${okCount}/${total} работают · ${errCount} с ошибкой`
                : `${okCount}/${total} operational · ${errCount} issue${errCount > 1 ? 's' : ''}`;
            monitorSummary.classList.add('has-errors');
        }
    }

    function renderRow(index) {
        const tr = monitorRows.children[index];
        if (!tr) return;
        const ep = API_ENDPOINTS[index];
        const res = monitorResults[index];
        const ru = isRu();

        tr.querySelector('.api-screen').textContent = ru ? ep.screenRu : ep.screenEn;
        tr.querySelector('.api-mode').textContent = ep.mode === 'full'
            ? (ru ? 'Полный запрос' : 'Full request')
            : (ru ? 'Доступность' : 'Reachability');

        const statusEl = tr.querySelector('.api-status');
        const state = res ? res.state : 'checking';
        statusEl.className = 'api-status ' + state;
        statusEl.querySelector('.api-status-text').textContent = formatResultText(res);

        const btn = tr.querySelector('button');
        btn.textContent = ru ? 'Проверить' : 'Recheck';
        btn.disabled = state === 'checking';
    }

    function buildTable() {
        monitorRows.innerHTML = '';
        API_ENDPOINTS.forEach((ep, index) => {
            const tr = document.createElement('tr');
            tr.innerHTML =
                `<td class="api-screen"></td>` +
                `<td><span class="api-endpoint"></span><span class="api-mode"></span></td>` +
                `<td><span class="api-status checking"><span class="api-dot"></span><span class="api-status-text"></span></span></td>` +
                `<td class="api-action"><button type="button" class="btn btn-small"></button></td>`;
            tr.querySelector('.api-endpoint').textContent = ep.host;
            tr.querySelector('button').addEventListener('click', () => runSingle(index));
            monitorRows.appendChild(tr);
            renderRow(index);
        });
    }

    async function runSingle(index) {
        monitorResults[index] = { state: 'checking' };
        renderRow(index);
        renderSummary();
        monitorResults[index] = await checkEndpoint(API_ENDPOINTS[index]);
        renderRow(index);
        renderSummary();
    }

    async function runAll() {
        monitorLastRun = Date.now();
        monitorCheckAll.disabled = true;
        API_ENDPOINTS.forEach((_, i) => {
            monitorResults[i] = { state: 'checking' };
            renderRow(i);
        });
        renderSummary();
        await Promise.all(API_ENDPOINTS.map((_, i) => checkEndpoint(API_ENDPOINTS[i]).then(res => {
            monitorResults[i] = res;
            renderRow(i);
            renderSummary();
        })));
        monitorCheckAll.disabled = false;
    }

    monitorCheckAll.addEventListener('click', runAll);
    buildTable();
    runAll();

    setInterval(() => {
        if (!document.hidden && Date.now() - monitorLastRun >= MONITOR_REFRESH_MS) {
            runAll();
        }
    }, 30000);

    document.addEventListener('visibilitychange', () => {
        if (!document.hidden && Date.now() - monitorLastRun >= MONITOR_REFRESH_MS) {
            runAll();
        }
    });

    new MutationObserver(() => {
        API_ENDPOINTS.forEach((_, i) => renderRow(i));
        renderSummary();
    }).observe(document.documentElement, { attributes: true, attributeFilter: ['lang'] });
})();
