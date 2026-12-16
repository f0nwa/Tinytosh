# Чейнджлог форка Tinytosh

Срез на **2026-12-16**. Форк [`f0nwa/Tinytosh`](https://github.com/f0nwa/Tinytosh) ведётся с 2026-12-10 от оригинального проекта [`VladimirGitsarev/Tinytosh`](https://github.com/VladimirGitsarev/Tinytosh) (автор — Uladzimir Hitsarau).

- **Точка ответвления (`upstream/main`):** [`0541236`](https://github.com/VladimirGitsarev/Tinytosh/commit/0541236e28a88302a4ba1bb4ab0535c27aba4aa7) (тег `v1.2.5`, прошивка `1.1.5`; новых коммитов в оригинале на дату среза нет).
- **Текущий релиз форка (`origin/main`):** тег [`v1.4.2`](https://github.com/f0nwa/Tinytosh/releases/tag/v1.4.2).
- **Сравнение в GitHub:** [`0541236...v1.4.2`](https://github.com/f0nwa/Tinytosh/compare/0541236e28a88302a4ba1bb4ab0535c27aba4aa7...v1.4.2)

## Актуальные версии (`1.4.2`)

Начиная с `v1.3.0` прошивка ESP32-C3, `TinytoshPC` и манифесты веб-установщика используют единую версию SemVer (с автоматической проверкой совпадения в CI).

| Компонент | Версия | Статус |
| --- | --- | --- |
| Прошивка ESP32-C3 (EN и RU) | `1.4.2` | Сборки EN/RU (`RAM 17,2%`, `Flash 85,5%`) и 16 C++ хост-тестов проходят; оптимизация памяти загрузки/импорта конфига (`ConfigImport.h`), независимые повторы с бэкоффом и `age_sec` (`ServiceRetry.h`), потоковый разбор маршрутов радара (`AircraftResponse::readRoutes`) и удержание экрана портала Wi-Fi без реакции на сенсор до подключения |
| Приложение PC Bridge (`TinytoshPC`) | `1.4.2` | Защита от повторного запуска нескольких экземпляров (`single_instance.rs`, подтверждено на Windows); собирается в GitHub Actions для Windows, macOS и Linux с прогоном `cargo test --locked` |
| Веб-установщик и OTA-манифест | `1.4.2` | Публикуется на [`f0nwa.github.io/Tinytosh/`](https://f0nwa.github.io/Tinytosh/) · [`version.json`](https://f0nwa.github.io/Tinytosh/version.json); карточка «Пиксельный Macintosh» (EN/RU), автосброс/кнопка сброса залипших Web Serial портов и ссылки на онлайн-симуляторы Wokwi (EN/RU) |
| Симулятор Wokwi (`TinytoshSimulator`) | EN / RU | Локальная сборка EN/RU с кириллицей и экраном «Пиксельный Macintosh» (`seeed_xiao_esp32c3`, `seeed_xiao_esp32c3_ru`) |

---

## Ключевые отличия от оригинала (`0541236`)

### 1. Полная двуязычность EN / RU
- **Прошивка:** раздельные настройки `ui_lang` (веб-панель и портал первичной настройки Wi-Fi) и `display_lang` (OLED-экран с кириллицей через `U8g2_for_Adafruit_GFX`, включая медиаданные с ПК, радар полётов и экраны первичной синхронизации). Переключение языка через быстрый `POST /lang` без перезагрузки.
- **Два варианта сборки:** `esp32-c3-supermini` (английский по умолчанию) и `esp32-c3-supermini-ru` (русский с первого включения).
- **PC Bridge (`TinytoshPC`):** полный перевод интерфейса, динамических статусов и меню системного трея, синхронизация языка с ESP32.
- **Веб-установщик и документация:** единый `index.html` + словарь `site-ru.json` с мгновенным переключением EN/RU без перезагрузки, автоопределением языка браузера, переводом диалога `esp-web-tools`, редиректом `index.ru.html` и русскими руководствами (`README.ru.md`, `TinytoshPC/README.ru.md`, `TinytoshSimulator/README.ru.md`).
- **Симулятор Wokwi:** портирован рендеринг кириллицы и добавлено окружение `seeed_xiao_esp32c3_ru`.

### 2. OTA-обновление по Wi-Fi, самопроверка и аварийное восстановление
- **Двухслотовая разметка Flash:** кастомная таблица [`TinytoshESP32/partitions_ota.csv`](../TinytoshESP32/partitions_ota.csv) (два OTA-слота `app0`/`app1` по `0x1F0000` = 1,94 МБ).
- **Обновление из веб-панели и `TinytoshPC`:** проверка и скачивание с GitHub Pages (с проверкой TLS-сертификата, лимитами размера и SemVer-сравнением версий) + ручная блочная загрузка `.bin` с прогресс-баром.
- **Защита от «окирпичивания»:** новый OTA-образ подтверждается (`esp_ota_mark_app_valid_cancel_rollback`) только после 5 секунд стабильной работы в `loop()`; при сбое загрузчик автоматически возвращает прошлую версию.
- **Ручной откат:** кнопка `↩️ Rollback to Previous Firmware` (`POST /ota/rollback`) в веб-панели при наличии валидного образа во втором слоте.
- **Аварийная точка доступа с кнопки:** удержание кнопки при старте (≥ 1,5 с и отпускание за 4 с, с защитой от залипания) запускает точку доступа `Tinytosh_Setup` (`192.168.4.1`) для настройки Wi-Fi без сброса параметров и прямой загрузки `.bin` с телефона без роутера.

### 3. Резервная копия настроек (JSON) и доработки `TinytoshPC`
- **Экспорт и импорт JSON:** сохранение и восстановление конфигурации прямо из веб-панели (`GET /config/export`, `POST /config/import`) и из `TinytoshPC` (включая USB fallback через `SAVE_CFG`).
- **OTA из `TinytoshPC`:** проверка обновлений GitHub, установка по Wi-Fi и ручная загрузка `.bin` с отображением прогресса прямо в десктопном приложении.
- **Надёжность связи:** увеличенные таймауты Wi-Fi (`2500` мс для телеметрии, `5` с для настроек), привязка USB-очереди и формы к `(connection_id, device_id)`, сборка USB-кадров в байтах до декодирования UTF-8, подтверждение записи `SAVE_ACK:OK`/`SAVE_ACK:ERR`.

### 4. Надёжность, сетевые источники и отказоустойчивость
- **Доступные API и время:** геолокация переведена с `ip-api.com` на `ipwho.is` (с повторной попыткой); Moon Info переведён с USNO на `Sunrise-Sunset.org v2`; добавлены 3 NTP-сервера (`ru.pool.ntp.org`, `pool.ntp.org`, `time.cloudflare.com`) и заглушка до первой синхронизации времени; исправлены часовые пояса в `zones.cpp` (включая `Asia/Barnaul` UTC+7 и добавление `Europe/Kyiv`).
- **Неблокирующая архитектура:** неблокирующий старт `WiFiManager` (USB и подтверждение OTA работают без роутера, OLED удерживает экран настройки Wi-Fi и игнорирует касания сенсора до подключения, после подключения кратко показывает IP), принудительное закрытие SoftAP после подключения, автопереподключение с обновлением `mDNS` при смене IP, неблокирующий линейный USB-буфер `6144` Б, вынос Bambu TCP/TLS/MQTT и сканера в отдельную фоновую задачу `BambuWorker` с экспоненциальным backoff.
- **Изоляция данных и NVS:** фоновая синхронизация работает на изолированном снимке `PendingBgJob` с `configGeneration` и применяет результат строго в `loop()`; `ConfigManager` проверяет переполнение и запись в NVS, хранит резервную копию `cfg_prev` и автоматически восстанавливается при повреждении `cfg_json`; добавлен трекинг свежести (`last_success_ms` / `age_sec`) и автоскрытие просроченных бортов радара (> 3 мин).
- **Железо и питание:** `INPUT_PULLDOWN` для сенсорной кнопки TTP223 (устраняет ложное длинное нажатие на старте); `WiFi.setSleep(false)` днём для быстрого отклика и `WiFi.setSleep(true)` в ночном режиме для экономии энергии.

### 5. Оптимизация памяти, Flash и сети
- **Сжатие веб-статики при сборке:** pre-build скрипт [`TinytoshESP32/scripts/compress_web_assets.py`](../TinytoshESP32/scripts/compress_web_assets.py) сжимает `WebStyle.h`, `WebI18n.h` и `WebAppJs.h` в gzip (`PROGMEM`, с fallback для Arduino IDE) — экономия более 65 КБ Flash и ускорение загрузки веб-панели.
- **Пропуск неизменных кадров OLED:** `flushDisplay()` сравнивает буфер кадра и пропускает лишние I²C-передачи без дополнительной RAM.
- **Раздельный опрос статуса:** добавлен лёгкий `GET /status` (`DynamicJsonDocument(3072)`) для периодического опроса веб-панели и `TinytoshPC` вместо тяжёлого `/update`.
- **Отключение отладочных логов ядра:** `-D CORE_DEBUG_LEVEL=0` в `platformio.ini` (экономия ~56 КБ Flash). Итого размер `firmware.bin` снижен с ~1,88 МБ (`88,5%`) до **1,78 МБ (`83,8%` OTA-слота)**.

### 6. Исправленные дефекты оригинала (`0541236`) и аудита
Все найденные в ходе аудитов дефекты прошивки (`F1`–`F28`) и `TinytoshPC` (`P1`–`P4`, `R1`–`R3`) исправлены в коде:
- **Радар полётов:** выход за границы массива при смене режима (`F1`), пропуск бортов через линию перемены дат ±180°, битая обрезка UTF-8 (`F3`), валидация радиуса и `sqrt(1 - a)` (`F6`), `http.useHTTP10(true)` (`F7`), кэширование данных ADSBDB для того же `icao24`.
- **Световой день и Луна:** привязка к местной дате до HTTP-запроса и URL-кодирование `tzid` (знак `+`).
- **Конфигурация и веб-панель:** увеличение NVS-буфера до `5120` Б с проверкой `overflowed()` (`F4`), валидация `screen_order`, валют, GPIO и ночного окна (`F8`, `F9`, `F11`, `F23`), защита от перезаписи формы при вводе (`formDirty`), XSS-экранирование и сохранение ведущих нулей в строковых кодах Bambu (`F12`–`F14`, `P3`).
- **PC Bridge:** устранение долгой блокировки мьютекса выбора порта (`P1`), дозапись частичных USB-кадров (`P2`), защита от запоздалых Wi-Fi ответов после смены/отключения платы (`R1`–`R3`), вынос блокирующего I/O из `async` команд (`P4`).

### 7. Экран «Пиксельный Macintosh», отзывчивость панели и стабильность TLS (`v1.4.0`)
- **Пиксельный Macintosh (`PixelMac.h`):** анимированный персонаж в стиле классического Macintosh (9 выражений лица, фоновые эффекты по погоде, музыке, нагрузке ПК и времени суток, ручное подмигивание, 4-секундные реакции на события Wi-Fi и печати Bambu, пауза цикла и сон в ночном режиме). Включён по умолчанию первым перед «Временем» как при чистой установке, так и при обновлении со старых версий (текстовая заставка `Tinytosh v1.4.0` сохранена). Полностью синхронизирован в веб-панели, `TinytoshPC` и симуляторе `TinytoshSimulator`.
- **Устранение зависаний TLS/HTTPS на ESP32-C3:** кооперативная пауза TLS в `BambuWorker` на время `BgUpdateTask` (`pauseTlsForSync` / `resumeTlsAfterSync` без сброса телеметрии принтера), единый потоковый ридер [`TinytoshESP32/HttpFetch.h`](../TinytoshESP32/HttpFetch.h) во всех 10 HTTPS-сервисах (0 вызовов `HTTPClient::getString()`, закрытие TLS до разбора JSON) и компактный запрос `StockService` (`?range=1d&interval=1d`).
- **Неблокирующая панель, переходы и `/diagnostics`:** `PanelServer` / `PanelTransfer` / `PanelSocket` с бюджетом ответа (2 с простоя / 8 с всего), покадровые переходы `DisplayTransition` (OLED и кнопка не блокируются при отдаче страницы), эндпоинт `/diagnostics` для метрик задержек и памяти, доперевод страницы `192.168.4.1/update` в русском портале Wi-Fi.

### 8. Оптимизация RAM/повторов, портал Wi-Fi и веб-установщик (`v1.4.2`)
- **Память загрузки и импорта конфига (`ConfigImport.h`):** `ConfigManager::loadConfig()` использует временный `Config` вместо целого `AppState` (экономия стека `loopTask`); `POST /config/import` разбирает JSON в zero-copy режиме с `DeserializationOption::Filter` (отбрасывает `status` в обёрнутых `/update`-бэкапах, буфер снижен с `8192` до `5120` Б) и освобождает буферы запроса до записи в NVS.
- **Независимые повторы и `age_sec` для всех сервисов (`ServiceRetry.h`):** экспоненциальный бэкофф (`30 → 60 → 120 → 240 → 300 с` днём, `×10` в ночном режиме, не длиннее обычного интервала) для каждого сервиса и каждого отдельного элемента акций, криптовалют и валют; поле `age_sec` добавлено в `/status` и `/update` для всех сервисов и отдельных элементов.
- **Пиковая память радара (`AircraftResponse::readRoutes`):** потоковый разбор маршрутов `/api/0/routeset` по одному объекту (`1024` Б вместо `8192` Б — экономия ~7,5 КБ кучи при открытом TLS), уменьшены буферы одного борта (`640` Б) и метаданных ADSBDB (`512` Б).
- **Портал настройки Wi-Fi:** OLED удерживает экран подключения к Wi-Fi и игнорирует касания сенсора до входа в сеть (USB и подтверждение OTA остаются активными), а после подключения кратко показывает полученный IP (3 с).
- **Веб-установщик и симуляторы:** добавлена карточка экрана «Пиксельный Macintosh» (EN/RU), автоматическая очистка/кнопка сброса залипших разрешений Web Serial (`port.forget()`), разделённый `build`/`deploy` в `deploy-site.yml`, редактура русских текстов и живые ссылки на онлайн-симуляторы Wokwi (EN/RU).

### 9. CI/CD и тестирование
- **16 C++ хост-тестов** в [`tests/`](../tests/) (геолокация, Moon Info, кириллица OLED, лимиты интервалов, световой день, геометрия радара, OTA-передача и SemVer, `PixelMac`, `DisplayTransition`, `PanelTransfer`, `RuntimeStats`, `SyncPlan`, `BambuSession`, `FlightTiming`, `ConfigImport`, `ServiceRetry`, `AircraftResponse`).
- **GitHub Actions:** автоматическая сборка EN/RU прошивок (factory + OTA `.bin`), прогон 16 C++ тестов и Rust тестов (`cargo test --locked`), сверка единой версии тега и артефактов, автопубликация релизов и деплой веб-установщика на GitHub Pages.

---

## Хронология коммитов в `main`

| Дата | Версия / тег | Коммиты | Основные изменения |
| --- | --- | --- | --- |
| 2026-12-10 | Старт форка | [`d8fa659`](https://github.com/f0nwa/Tinytosh/commit/d8fa659) | Локализация EN/RU, кириллица на OLED, `ipwho.is`, Sunrise-Sunset.org v2 для Moon Info, `INPUT_PULLDOWN` для TTP223, EN/RU сборки PlatformIO и первые 3 C++ хост-теста |
| 2026-12-10–11 | Сборка CI и Pages | [`ccd7080`](https://github.com/f0nwa/Tinytosh/commit/ccd7080), [`8e89a68`](https://github.com/f0nwa/Tinytosh/commit/8e89a68), [`37a847a`](https://github.com/f0nwa/Tinytosh/commit/37a847a) | Отладка сборки `firmware.factory.bin` через `esptool merge_bin` и деплоя веб-установщика на GitHub Pages |
| 2026-12-11 | Сеть и руководство | [`99d3947`](https://github.com/f0nwa/Tinytosh/commit/99d3947), [`66cb8c4`](https://github.com/f0nwa/Tinytosh/commit/66cb8c4), [`c73e65f`](https://github.com/f0nwa/Tinytosh/commit/c73e65f) | Переход в `WIFI_STA` после портала, повтор геолокации, перевод экранов синхронизации, русское руководство веб-установщика, перевод ссылок на форк |
| 2026-12-11 | `1.1.5-ru.1` / `v1.2.5-ru.1` | [`d54e527`](https://github.com/f0nwa/Tinytosh/commit/d54e527), [`1588515`](https://github.com/f0nwa/Tinytosh/commit/1588515), [`0152516`](https://github.com/f0nwa/Tinytosh/commit/0152516) | Два OTA-слота (`partitions_ota.csv`), веб-OTA (GitHub + `.bin`), единая константа `TINYTOSH_FW_VERSION`, кроссплатформенная сборка `TinytoshPC` (`1.2.6`) с прикреплением 4 `.bin` |
| 2026-12-11 | `1.1.5-ru.2` | [`3779df5`](https://github.com/f0nwa/Tinytosh/commit/3779df5) | 3 резервных NTP-сервера и увеличение ожидания первой синхронизации до 15 с |
| 2026-12-11 | `1.1.5-ru.3` / `v1.2.5-ru.2` | [`5601e5e`](https://github.com/f0nwa/Tinytosh/commit/5601e5e), [`1ab2b3d`](https://github.com/f0nwa/Tinytosh/commit/1ab2b3d) | `WiFi.setSleep(false)`, таймауты `TinytoshPC 1.2.7`, экспорт/импорт JSON, русский портал Wi-Fi, перевод `esp-web-tools`, кириллица в симуляторе, автопубликация релизов в CI |
| 2026-12-11 | `1.1.5-ru.4` | [`e128861`](https://github.com/f0nwa/Tinytosh/commit/e128861) | Пауза опроса на время OTA, передача размера образа, чанковое чтение HTTPS и диагностика ошибок |
| 2026-12-13 | `1.1.5-ru.5` / `v1.2.5-ru.3` | [`5e5ab26`](https://github.com/f0nwa/Tinytosh/commit/5e5ab26) | Блочный OTA с TLS-проверкой и самопроверкой отката, gzip CSS/i18n, изоляция фоновой синхронизации (`PendingBgJob`), исправления всех багов аудита `F1`–`F28`, `P1`–`P4`, `R1`–`R3`, 7 C++ тестов, `TinytoshPC 1.2.8` |
| 2026-12-13 | `1.1.5-ru.6` / `v1.2.5-ru.4` | [`dd62ae6`](https://github.com/f0nwa/Tinytosh/commit/dd62ae6) | Неблокирующий `WiFiManager`, подтверждение `SAVE_ACK` по USB, фоновая задача `BambuWorker`, трекинг свежести `last_success_ms`/`age_sec`, автоскрытие просроченных бортов радара, `TinytoshPC 1.2.9` |
| 2026-12-13 | `1.1.5-ru.7` | [`f29df38`](https://github.com/f0nwa/Tinytosh/commit/f29df38), [`d31768f`](https://github.com/f0nwa/Tinytosh/commit/d31768f) | Фикс деплоя GitHub Pages (`./dist-site`), экспорт/импорт JSON и OTA в `TinytoshPC`, жест восстановления с кнопки + аварийная AP `Tinytosh_Setup` с OTA, ручной откат `POST /ota/rollback`, фикс экрана `Tinytosh_Setup` на OLED |
| 2026-12-14 | `1.1.5-ru.8` / `v1.2.5-ru.5` | [`a495379`](https://github.com/f0nwa/Tinytosh/commit/a495379) | Пропуск неизменных кадров OLED (`flushDisplay`), раздельный `GET /status`, gzip для `WebAppJs.h`, `-D CORE_DEBUG_LEVEL=0` (−98 КБ Flash), `TinytoshPC 1.2.10` |
| 2026-12-14 | **`1.3.0`** / **`v1.3.0`** | [`6cfb108`](https://github.com/f0nwa/Tinytosh/commit/6cfb108), [`f24e67d`](https://github.com/f0nwa/Tinytosh/commit/f24e67d) | Единый `index.html` + `site-ru.json` (убрано дублирование `index.ru.html`), удалён устаревший `Tinytosh.bin`, ссылки симулятора переведены на `TinytoshSimulator`, унифицирована версия **`1.3.0`** для всех компонентов с CI-проверкой, `WiFi.setSleep(true)` в ночном режиме, SemVer-суффиксы в `OtaVersion.h`, возврат `RU → EN` в `TinytoshPC`. На физической плате подтверждены онлайн-OTA до `1.3.0` и откат |
| 2026-12-15 | **`1.4.0`** / **`v1.4.0`** | [`df83564`](https://github.com/f0nwa/Tinytosh/commit/df83564) | Экран «Пиксельный Macintosh» (Вариант 3: мимика, фоновые эффекты, ручное подмигивание, 4-секундные реакции на Wi-Fi и печать Bambu, пауза, включён первым перед часами по умолчанию при установке и обновлении; синхронизирован в `TinytoshPC` и симуляторе). Устранены зависания TLS/HTTPS на ESP32-C3: кооперативная пауза `BambuWorker`, единый потоковый `HttpFetch.h` без `HTTPClient::getString()`, компактный `StockService` (`?range=1d&interval=1d`) — 5/5 чистых стартов на плате. Неблокирующий `PanelServer`, покадровые переходы `DisplayTransition`, `/diagnostics`, перевод `/update` в портале Wi-Fi, 14 C++ хост-тестов |
| 2026-12-15 | **`1.4.1`** / **`v1.4.1`** | [`445cacc`](https://github.com/f0nwa/Tinytosh/commit/445cacc) | Защита от повторного запуска нескольких экземпляров `TinytoshPC` (`single_instance.rs`: эксклюзивная файловая блокировка ОС на пользователя + активация окна уже запущенного экземпляра при запуске без `--minimized`, 5 Rust unit-тестов; подтверждено на Windows) |
| 2026-12-16 | **`1.4.2`** / **`v1.4.2`** | [`0196f2e`](https://github.com/f0nwa/Tinytosh/commit/0196f2e)..[`0615845`](https://github.com/f0nwa/Tinytosh/commit/0615845) | Оптимизация памяти загрузки/импорта конфига (`ConfigImport.h`), независимые повторы с бэкоффом и `age_sec` по всем сервисам (`ServiceRetry.h`), потоковый разбор маршрутов радара (`AircraftResponse::readRoutes`, −7,5 КБ пикового heap), удержание экрана портала Wi-Fi на OLED с игнорированием сенсора до подключения и показом IP после входа в сеть; на сайте — карточка «Пиксельный Macintosh» (EN/RU), сброс залипших Web Serial портов, редактура русских текстов, разделённый деплой GitHub Pages и ссылки на онлайн-симуляторы Wokwi (EN/RU) |

---

## Как сверить историю с оригиналом

```sh
git fetch upstream
git log --reverse --oneline upstream/main..HEAD
git diff --shortstat upstream/main..HEAD
```
