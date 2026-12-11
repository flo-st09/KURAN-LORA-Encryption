# KURAN-LORA-Encryption (`LORA-OS`)

> **Verschlüsselte LoRa-Kommunikation auf dem ESP32-S3** – aufgebaut auf einer nativen **ESP-IDF 6.1**-Firmware mit interaktiver serieller CLI (`LORA-OS>`), 8 MB Octal-PSRAM-Support und geplanter modularer App-/Treiber-Architektur per ELF-Loader.

---

## Aktueller Projektstand

| Bereich | Status | Details |
|---|---|---|
| **Basis-Firmware** | Aktiv | `app_main()` (ESP-IDF-first) + `initArduino()` (Arduino-ESP32 als IDF-Komponente) |
| **Speicher & Board** | Aktiv | `ESP32-S3-N16R8` mit **16 MB QIO Flash** & **8 MB Octal-PSRAM** (`CONFIG_SPIRAM_USE_MALLOC=y`) |
| **Serielle CLI (`LORA-OS>`)** | Aktiv | `esp_console` (`linenoise`) über UART0 (`115200 Baud`), Tab-Auto-Complete, Command-History (32 Einträge) & Standard-Systembefehle |
| **SD-Karte (`/sdcard`, SPI)** | Aktiv | `SPI2_HOST` (`esp_vfs_fat_sdspi_mount`), FATFS mit LFN (`CONFIG_FATFS_LFN_HEAP=y`), CLI-Commands & FAT32-Formatierung |
| **LoRa / RadioLib / AES-128** | Geplant | Ansteuerung des LoRa-Moduls via RadioLib und verschlüsselte Übertragung |
| **ELF-Loader & SD-Apps** | Geplant | Dynamisch ladbare `.app`-Module von SD-Karte (u. a. Key-Manager `kman`) |

---

## Hardware & Tech-Stack

- **Mikrocontroller:** `4d_systems_esp32s3_gen4_r8n16` (**ESP32-S3**, Dual-Core, **16 MB QIO Flash**, **8 MB OPI PSRAM**)
- **Framework-Stack:** PlatformIO + `pioarduino` `61.04.00`
  - **ESP-IDF `6.1`** (Picolibc, GCC 15)
  - **Arduino-ESP32 `4.0.0`** als ESP-IDF-Komponente (`CONFIG_AUTOSTART_ARDUINO=n`)
- **Hinweis zu GPIO-Pins:** **GPIO 35, 36, 37** sind intern durch den Octal-PSRAM belegt und müssen frei bleiben.

### SD-Karten-Pinout (`SPI2_HOST`, 3,3 V)

Die Pin-Zuordnung ist in [`src/hardware/wiring.h`](src/hardware/wiring.h) definiert:

| Signal | GPIO | Hinweis |
|---|---|---|
| `CS` | `10` | Interner Pull-up aktiv; externer 10 kΩ Pull-up empfohlen |
| `MOSI` | `11` | SPI Daten zum Modul |
| `SCK` | `12` | SPI Takt |
| `MISO` | `13` | Interner Pull-up aktiv; externer 10 kΩ Pull-up empfohlen |
| `VCC` | `3,3 V` | Nur 3,3-V-Logik verwenden |

---

## Projektstruktur

```text
KURAN-LORA-Encryption/
├── platformio.ini                 # Board, pioarduino-Stack, Monitor-Filter (direct)
├── sdkconfig.defaults             # Flash/PSRAM, Konsole (UART0), FreeRTOS-Trace, Arduino-Komponente
├── dependencies.lock              # Gepinnte Versionen der ESP-IDF Managed Components
├── scripts/
│   └── fix_libpath.py             # Build-Workaround für '-LORA' im Ordnernamen
└── src/
    ├── CMakeLists.txt             # Bindet src/**/*.c und src/**/*.cpp automatisch ein
    ├── main.cpp                   # Einstiegspunkt app_main() -> initArduino() -> cli::init()/sdcard::init()/cli::start()
    ├── cli/
    │   ├── cli.h                  # Öffentliche CLI-API (init, start, registerCommand)
    │   └── cli.cpp                # esp_console REPL ('LORA-OS>') & System-Commands
    ├── hardware/
    │   └── wiring.h               # SPI-Pinout (CS, MOSI, SCK, MISO)
    └── storage/
        ├── sdcard.h               # Öffentliche SD-API (init, mount, unmount, format, isMounted)
        └── sdcard.cpp             # SPI2/FATFS-Mount unter /sdcard & SD-CLI-Befehle
```

---

## Build, Upload & Serieller Monitor

### Voraussetzungen
- [PlatformIO](https://platformio.org/) (auf diesem System z. B. über `distrobox enter Ubuntu -- ~/.platformio/penv/bin/pio`)
- USB-Verbindung zum ESP32-S3 (`115200 Baud`, Standard: UART0 via USB-UART-Bridge)

### Befehle

```bash
# Projekt klonen
git clone <repo-url>
cd KURAN-LORA-Encryption

# Bauen
pio run

# Bauen & per USB flashen
pio run -t upload

# Seriellen Monitor starten (VT100-Modus via monitor_filters = direct)
pio device monitor
```

> [!TIP]
> **Natives USB-Serial-JTAG statt UART0 nutzen?**  
> In `sdkconfig.defaults` `CONFIG_ESP_CONSOLE_UART_DEFAULT=y` durch `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` ersetzen, danach `sdkconfig.4d_systems_esp32s3_gen4_r8n16` löschen und neu bauen.

---

## Nutzung der `LORA-OS>` CLI

Nach dem Booten meldet sich die Konsole über die serielle Schnittstelle (`115200 Baud`) mit dem Prompt `LORA-OS> `.

- **Tab-Auto-Complete:** Befehlsanfang tippen und `Tab` drücken (z. B. `ver` + `Tab` $\rightarrow$ `version`)
- **History:** Mit `Pfeil-hoch` / `Pfeil-runter` durch die letzten 32 Befehle blättern

### Verfügbare Standard-Befehle

| Befehl | Beschreibung |
|---|---|
| `help` | Alphabetische Übersicht aller registrierten Befehle |
| `version` | Firmware-Version, Build-Datum, Arduino-ESP32- und ESP-IDF-Version |
| `info` | Kompakte Hardware- und Firmware-Zusammenfassung |
| `status` | Chip-Modell/Revision, Cores, Flash-Größe, Heap, Internal RAM, PSRAM, Reset-Grund & Uptime |
| `tasks` | Liste laufender FreeRTOS-Tasks (State, Priorität, freier Stack, Core) |
| `uptime` | Laufzeit seit dem letzten Reset |
| `clear` | Terminal-Ansicht leeren |
| `reboot` | ESP32-S3 neu starten |
| `sdinfo` | Status, Kartendaten und freien/gesamten Speicher unter `/sdcard` anzeigen |
| `sd_mount` | SD-Karte unter `/sdcard` einbinden |
| `sd_unmount` | SD-Karte sicher aushängen (vor dem Entnehmen) |
| `format_sd --confirm` | SD-Karte direkt am ESP32-S3 als FAT32 formatieren (löscht alle Daten) |

---

## Geplante Architektur & Roadmap

- [x] **SD-Karten-Storage (`/sdcard`)** über SPI mit langen Dateinamen (`FATFS`) & `format_sd --confirm`
- [ ] **Host/App-Vertrag (`shared/app_api.h`)** & `espressif/elf_loader` (`ELF_LOADER_LOAD_PSRAM=y`) für dynamische `.app`-Binaries
- [ ] **CLI-App-Verwaltung** (`register`, `run`, `unload`) — `format_sd` bereits umgesetzt
- [ ] **Key-Manager (`kman`)** als erste `.app` (Public-Key-Store auf SD, optional Private Key im NVS)
- [ ] **LoRa-Treiber & Verschlüsselung** via RadioLib + Hardware-AES
