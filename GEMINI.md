# KURAN-LORA-Encryption

- **Hardware / Env:** `4d_systems_esp32s3_gen4_r8n16` (ESP32-S3, 16 MB QIO Flash, 8 MB OPI PSRAM).
- **Stack:** PlatformIO + `pioarduino` `61.04.00` (**ESP-IDF 6.1** + **Arduino-ESP32 4.0.0** als Komponente via `framework = espidf, arduino`).
- **Architektur (ESP-IDF-first):**
  - Einstiegspunkt ist `extern "C" void app_main(void)` in `src/main.cpp` (`CONFIG_AUTOSTART_ARDUINO=n`), **kein** `setup()`/`loop()`.
  - `initArduino();` einmal zu Beginn von `app_main()` vor jeder Arduino-API aufrufen.
  - System/RTOS/Treiber/Crypto bevorzugt über ESP-IDF-APIs; Arduino gezielt für Library-Support nutzen.
  - IDF 6.1 beachten: Picolibc Standard, GCC 15 strenger, entfernte Core-Komponenten (z. B. `espressif/cjson`) via `idf_component.yml`.
- **Libraries & Config:**
  - Arduino-/PIO-Libs: `lib_deps` in `platformio.ini` (lokale Libs in `lib/`).
  - IDF-Komponenten: `src/idf_component.yml` (oder `components/`).
  - `sdkconfig.defaults` pflegen (`CONFIG_FREERTOS_HZ=1000` Pflicht für Arduino). Bei Änderungen `sdkconfig.4d_systems_esp32s3_gen4_r8n16` löschen oder `pio run -t menuconfig` nutzen.
  - `src/CMakeLists.txt` bindet `src/**/*.c` und `src/**/*.cpp` automatisch ein (`REQUIRES` weglassen).
  - `scripts/fix_libpath.py` (`extra_scripts`) behebt einen `espidf.py`-Bug (`-LORA` im Ordnernamen) – behalten.
- **Build/CLI:** Auf diesem Host über `distrobox enter Ubuntu -- ~/.platformio/penv/bin/pio <cmd>` (Python-3.12-Env): `run`, `run -t upload`, `device monitor` (115200), `run -t menuconfig`.
