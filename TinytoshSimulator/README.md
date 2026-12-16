🌐 Language: **English** | [Русский](README.ru.md)

# 🕹️ Tinytosh Simulator

![Tinytosh Simulator](../img/simulator.png)

This is a [Wokwi](https://wokwi.com/) simulation of **[Tinytosh](https://github.com/f0nwa/Tinytosh)** — a way to try the device's screens, navigation, and button behavior without soldering a single wire, printing a case, or assembling any hardware. One click and you're looking at a live, ticking Tinytosh in your browser:

- [▶️ **Open in Browser (English)**](https://wokwi.com/projects/483533982032159745)
- [▶️ **Open in Browser (Russian / Cyrillic OLED)**](https://wokwi.com/projects/483534302256849921)

> ⚠️ **The simulator is a preview, not firmware for your device.** Everything it shows is mock data: there's no Wi-Fi, no location detection, no live APIs, no settings panel, and no PC connection. Don't flash the simulator build onto a real Tinytosh — use the [Web Installer](https://f0nwa.github.io/Tinytosh/) or build `TinytoshESP32/` to get the complete firmware.

## 🧐 Why this exists

Not everyone wants to commit to buying parts, printing a case, and wiring up an OLED before knowing if Tinytosh is for them. This simulator lets you poke around the real screen layouts, cycle through screens with the button, and get a feel for the device first — no hardware required.

It's a simplified, standalone build of the display logic: no WiFi, no API calls, no settings web panel, no persistence. All the weather, air quality, stocks, crypto, flights, and everything else you see is realistic mock data hardcoded into `structs.h`, driven by the same `Config` struct and the same screen-drawing code as the real firmware. Every screen, layout option, and button gesture (single tap, double tap, long press) behaves exactly as it does on real hardware — it just isn't fetching anything live.

**Pixel Macintosh** is the first screen in the simulator. Click once to reach the clock and double-click to return to the face. Hold the button to pin the current screen. The face chooses gestures at random.

Triple-click to toggle a repeating 72-second demo. Click four times to toggle pop-up reactions. Both gestures are specific to the simulator.

- Pin the face to see gestures, rain, snow, heat, music and high PC load.
- Pin the clock to check that it returns after each four-second reaction. The demo simulates a print starting and finishing at 20 and 30 seconds, Wi-Fi loss and recovery at 37 and 42 seconds, and a new print followed by an error at 48 and 54 seconds.

## 💻 Run it locally in VS Code

You can run the fork's EN/RU simulation locally in VS Code with Wokwi:

1. Install [VS Code](https://code.visualstudio.com/), the [Wokwi for VS Code](https://marketplace.visualstudio.com/items?itemName=wokwi.wokwi-vscode) extension, and the [PlatformIO IDE](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide) extension.
2. Open this folder (`TinytoshSimulator/`) in VS Code.
3. Build the firmware (English or Russian):
   ```bash
   pio run -e seeed_xiao_esp32c3      # English
   pio run -e seeed_xiao_esp32c3_ru   # Russian (Cyrillic OLED)
   ```
4. Open the Command Palette and run **`Wokwi: Start Simulator`**.

The first build downloads the ESP32 toolchain and libraries, so it may take a few minutes — after that, `pio run` only takes a few seconds. Whenever you edit `sketch.ino`, `structs.h`, or `images.h`, just re-run `pio run` and restart the simulator to see your changes.

## 📁 What's in here

| File | Purpose |
|---|---|
| `sketch.ino` | The simulation's screen-drawing, navigation, and button-handling logic. |
| `structs.h` | The shared `Config`/data structs, plus all the mock data defaults. |
| `PixelMac.h` | Facial expressions and frame timing. |
| `images.h` | Icon bitmaps used across the screens. |
| `diagram.json` | The simulated hardware wiring (ESP32-C3, SSD1306 OLED, pushbutton). |
| `platformio.ini` | Local build configuration (board, framework, libraries). |
| `wokwi.toml` | Tells the Wokwi extension where to find the compiled firmware. |
