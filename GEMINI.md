# KURAN-LORA-Encryption

- **Rules:** 
  - Wichtige Sachen für zukünftige Agents sehr Kurz und Bündig mitschreiben.
- **Hardware / Env:** `4d_systems_esp32s3_gen4_r8n16` (ESP32-S3, 16 MB QIO Flash, 8 MB OPI PSRAM).
- **Stack:** PlatformIO + `pioarduino` `61.04.00` (**ESP-IDF 6.1** + **Arduino-ESP32 4.0.0** als Komponente via `framework = espidf, arduino`).
- **Architektur (ESP-IDF-first):**
  - Einstiegspunkt ist `extern "C" void app_main(void)` in `src/main.cpp` (`CONFIG_AUTOSTART_ARDUINO=n`), **kein** `setup()`/`loop()`.
  - `initArduino();` einmal zu Beginn von `app_main()` vor jeder Arduino-API aufrufen.
  - System/RTOS/Treiber/Crypto bevorzugt über ESP-IDF-APIs; Arduino gezielt für Library-Support nutzen.
  - IDF 6.1 beachten: Picolibc Standard, GCC 15 strenger, entfernte Core-Komponenten (z. B. `espressif/cjson`) via `idf_component.yml`.
  - SD: `src/storage/sdcard.*` (`SPI2_HOST`, Pins in `src/hardware/wiring.h`, Mount `/sdcard`, Befehle `sdinfo`/`sd_mount`/`sd_unmount`/`format_sd --confirm`). REPL-Stack 8192.
- **Libraries & Config:**
  - Arduino-/PIO-Libs: `lib_deps` in `platformio.ini` (lokale Libs in `lib/`).
  - IDF-Komponenten: `src/idf_component.yml` (oder `components/`).
  - `sdkconfig.defaults` pflegen (`CONFIG_FREERTOS_HZ=1000` Pflicht für Arduino). Bei Änderungen `sdkconfig.4d_systems_esp32s3_gen4_r8n16` löschen oder `pio run -t menuconfig` nutzen.
  - `src/CMakeLists.txt` bindet `src/**/*.c` und `src/**/*.cpp` automatisch ein (`REQUIRES` weglassen).
  - `scripts/fix_libpath.py` (`extra_scripts`) behebt einen `espidf.py`-Bug (`-LORA` im Ordnernamen) – behalten.
- **Build/CLI:** Auf diesem Host über `distrobox enter Ubuntu -- ~/.platformio/penv/bin/pio <cmd>` (Python-3.12-Env): `run`, `run -t upload`, `device monitor` (115200), `run -t menuconfig`.

## Zukunfts Visionen für fertiges Projekt ##
**Hardware & Basis-Setup**
- **Board:** ESP32-S3-N16R8 (16 MB Flash, 8 MB Octal-PSRAM).
- **PSRAM:** In der bestehenden `sdkconfig` **bereits konfiguriert** — für den ELF Loader zusätzlich `ELF_LOADER_LOAD_PSRAM=y` aktivieren.
- **Pin-Sperre:** **GPIO 35, 36, 37** frei lassen (intern mit Octal-PSRAM belegt).
- **Storage:** SPI-SD-Karte unter `/sdcard` (`esp_vfs_fat_sdspi_mount`, `CONFIG_FATFS_LFN_HEAP=y` für lange Dateinamen).

**Architektur (2 getrennte Projekte + 1 Vertrag)**
1. `shared/app_api.h`: Gemeinsames Struct mit Funktionszeigern der Host-Firmware (ersetzt aufwendige Symbol-Tabellen).
2. `host_firmware/`: ESP-IDF Hauptsystem (SD-Mount, `esp_console` CLI, `espressif/elf_loader`, App-Registry).
3. `app_template/`: Eigenständiges ESP-IDF-Projekt mit `project_elf()` zum Bauen ladbarer `.app`-Binaries.

**CLI-Befehle (`esp_console`)**
- `register <name> <pfad>`: `.app` in PSRAM-Temp-Puffer laden $\rightarrow$ `esp_elf_init()` + `esp_elf_relocate()` $\rightarrow$ Temp-Puffer sofort `free()`, Slot speichern.
- `run <name> [args...]`: Bereits relozierte App per `esp_elf_request()` starten (optional gepinnt auf Core 1).
- `unload <name>`: `esp_elf_deinit()` aufrufen und Registry-Slot freigeben.
- `format_sd --confirm`: SD-Karte via `esp_vfs_fat_sdcard_format()` in FAT32 formatieren.

**PoC-App: `kman` (Key Manager)**
- CLI-Unterbefehle: `add <addr> <pubkey>`, `lookup <addr>`, `remove <addr>`, `list`.
- **Speicher-Split:** Public-Key-Verknüpfungen als kompaktes Binary-Struct auf `/sdcard/kman/` (umgeht das 15-Zeichen-Key-Limit von NVS); eigener Private Key optional im NVS.

**Umsetzungs-Reihenfolge**
1. Ordnerstruktur & `shared/app_api.h` festlegen.
2. `host_firmware`: SD-Mount + `esp_console` + `elf_loader` (`ELF_LOADER_LOAD_PSRAM=y`).
3. Registry-Commands (`register`, `run`, `unload`, `format_sd`) implementieren.
4. `app_template` erstellen und minimale Hello-World-`.app` auf SD testen.
5. `kman` als `.app` bauen und über `register` $\rightarrow$ `run kman ...` $\rightarrow$ `unload` vorführen.
