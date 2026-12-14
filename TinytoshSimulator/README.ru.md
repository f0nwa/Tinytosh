🌐 Язык: [English](README.md) | **Русский**

# 🕹️ Симулятор Tinytosh

![Tinytosh Simulator](../img/simulator.png)

Симуляция **[Tinytosh](https://github.com/f0nwa/Tinytosh)** в [Wokwi](https://wokwi.com/) — способ посмотреть все экраны, навигацию и работу кнопки прямо в браузере, не покупая комплектующие и не печатая корпус.

> ⚠️ **Симулятор — только предпросмотр, а не прошивка для реальной платы.** Все значения в нём тестовые: нет Wi-Fi, геолокации, живых API, веб-панели и подключения к ПК. Не прошивайте скетч симулятора в реальный Tinytosh — используйте [веб-установщик](https://f0nwa.github.io/Tinytosh/) или соберите `TinytoshESP32/`.

## 🧐 Зачем нужен симулятор

Чтобы оценить макеты экранов, анимации и жесты кнопки (одиночное нажатие, двойное нажатие, долгое удержание) ещё до сборки устройства. Симулятор использует ту же логику отрисовки и структуру `Config`, что и основная прошивка, но на заранее заданных тестовых данных из `structs.h`.

## 💻 Локальный запуск в VS Code

Запустите EN/RU симуляцию форка локально в VS Code с помощью Wokwi:

1. Установите [VS Code](https://code.visualstudio.com/), расширение [Wokwi for VS Code](https://marketplace.visualstudio.com/items?itemName=wokwi.wokwi-vscode) и [PlatformIO IDE](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide).
2. Откройте папку `TinytoshSimulator/` в VS Code.
3. Соберите скетч (английский или русский профиль):
   ```bash
   pio run -e seeed_xiao_esp32c3      # English
   pio run -e seeed_xiao_esp32c3_ru   # Русский (кириллица на OLED)
   ```
4. В палитре команд выполните **`Wokwi: Start Simulator`**.

Первая сборка скачает тулчейн ESP32 и библиотеки (несколько минут), последующие займут несколько секунд.

## 📁 Состав папки

| Файл | Назначение |
| --- | --- |
| `sketch.ino` | Логика отрисовки экранов, навигации и обработки кнопки |
| `structs.h` | Структуры данных, `Config` и тестовые значения |
| `images.h` | Растровые иконки для экранов |
| `diagram.json` | Схема подключения в Wokwi (ESP32-C3, SSD1306 OLED, кнопка) |
| `platformio.ini` | Конфигурация локальной сборки PlatformIO |
| `wokwi.toml` | Путь к собранной прошивке для расширения Wokwi |
