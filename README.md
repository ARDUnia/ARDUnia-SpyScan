# ARDUnia SpyScan

[![SpyScan CI](https://github.com/ARDUnia/ARDUnia-SpyScan/actions/workflows/ci.yml/badge.svg)](https://github.com/ARDUnia/ARDUnia-SpyScan/actions/workflows/ci.yml)
[![Firmware](https://img.shields.io/badge/firmware-v1.3.0-blue)](CHANGELOG.md)
[![MIT License](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Arduino AVR](https://img.shields.io/badge/Arduino-ATmega328P-00979D.svg)](firmware/ARDUnia_SpyScan/)
[![KiCad](https://img.shields.io/badge/KiCad-10.x-314CB0)](hardware/kicad/)
[![Project website](https://img.shields.io/badge/Website-ARDUnia-0B2C47)](https://ardunia.ir/projects/ardunia-spyscan)
[![فارسی](https://img.shields.io/badge/README-فارسی-2FB5A3)](README.fa.md)

An experimental, portable **low-frequency magnetic-field activity detector** built with an Arduino Nano, a hand-wound ferrite probe and a two-stage LM358 amplifier. It identifies relative changes in magnetic activity, estimates a dominant sampled spectral peak and helps trace a source by moving and rotating the probe.

![Actual assembled SpyScan prototype](docs/images/prototype.webp)

*Actual built prototype, including the remote probe, pushbutton, OLED and sensitivity potentiometer.*

> **Important:** this is not an RF detector, a calibrated magnetic-field meter, a hidden-camera/bug detector that can establish device identity, or a non-contact voltage tester. Never use it to establish that an electrical circuit is safe or de-energized.

## Safety and limitation of liability

ARDUnia SpyScan is an experimental, open-source educational project (hardware designs, firmware and documentation), supplied **as is**, without warranty of any kind, express or implied. It is not a certified safety instrument, a calibrated measuring device or a guarantee of detecting hidden electronic devices.

Anyone who builds, modifies, assembles, tests or uses the project does so at their own risk and is responsible for checking component ratings, polarity, wiring, insulation, short circuits, power supply and safe working conditions before operating it. Use only a regulated 5 V USB supply; disconnect power before changing connections. Never connect the device or probe to mains or energized conductors, and never rely on it to verify the absence of voltage.

To the extent permitted by applicable law, the author, copyright holders and contributors disclaim liability for loss or damage, direct or indirect, including damage to electronic components, instruments or other property, personal injury or death, resulting from construction, modification, testing, operation, misuse, failure to detect a signal or reliance on this project. Nothing in this notice excludes or limits liability where such exclusion or limitation is prohibited by applicable law. See the [MIT License](LICENSE).

## Features

- Two inverting analog stages, nominal combined gain 47 in their passband.
- 4,000 samples/s target rate, 10-bit ADC and 512-point fixed-point spectral processing.
- Approximate dominant sampled spectral peak: 20–1,000 Hz; 7.8125 Hz FFT bin spacing at the target sample rate.
- Automatic baseline noise calibration and sensitivity adjustment with the B10K potentiometer.
- Four modes: **SCAN**, **LOCATE**, **ULTRA** and **AC50**.
- Relative signal/peak bars, SSD1306 OLED, acoustic and LED indicators.
- Single pushbutton (probe-mounted on the original sample, PCB-mounted on the handle layout); serial diagnostics at 115200 baud.
- AVR firmware with built-in SSD1306 driver and shared display/FFT memory; no external Arduino libraries.

## Hardware

| Item | Specification |
|---|---|
| MCU | Classic Arduino Nano / Uno, ATmega328P, 16 MHz, 5 V |
| Sensor | Ferrite rod, approximately 7.5 × 7.7 × 50 mm; 9.8 m of 0.2 mm magnet wire |
| Analog | LM358N, two stages (10 × 4.7), VREF approximately 2.5 V |
| Display | SSD1306 I2C OLED, 128 × 64, 0.96 in |
| Power | Regulated 5 V USB supply / power bank |
| Controls | 10 kΩ potentiometer; normally open button; passive piezo; two LEDs |

See the complete [BOM](hardware/BOM.csv), [assembly and wiring guide](docs/assembly.md), [schematic (SVG)](hardware/exports/schematic.svg), [bottom copper](hardware/exports/pcb-bottom.svg) and [component-side jumper drawing](hardware/exports/pcb-component-jumpers.svg).

Two PCB layouts are available:

| PCB | Purpose | D4 button |
|---|---|---|
| [Original prototype](hardware/kicad/) | Previously built, single-sided board with insulated jumpers | External D4-to-GND retrofit |
| [Longitudinal handle layout](hardware/handle/) | New narrow design, approximately 116.43 × 24.11 mm, intended to fit inside the instrument handle | SW1 routed on PCB |

![Longitudinal handle layout (CAD render)](hardware/handle/exports/3d-front.png)

The handle layout retains firmware v1.3.0, relocates C6 near A1 and separates the analog/probe end from the control end. It uses five insulated front-layer jumpers plus the ground connection inside the installed Nano module; verify this connection before use. The original hardware remains available. See the [handle assembly notes and remaining CAD findings](hardware/handle/README.md) and [hardware review](docs/hardware-review.md). Neither layout is asserted to be production-ready; the longitudinal board has not yet been physically validated.

## Quick start

1. Choose a PCB layout and assemble using its respective schematic/button and jumper instructions, and check continuity, polarity and VREF before applying power. Power off before fitting the LM358.
2. Open [ARDUnia_SpyScan.ino](firmware/ARDUnia_SpyScan/ARDUnia_SpyScan.ino) in Arduino IDE; select a classic Nano with ATmega328P (or Uno) and its port. Select the appropriate bootloader for upload.
3. Build and upload. Keep the probe away from the test source and stationary while the firmware calibrates its environment.
4. Adjust the sensitivity potentiometer and select the mode. Optional: open Serial Monitor at 115200 baud.

Arduino CLI:
```sh
arduino-cli core update-index
arduino-cli core install arduino:avr@1.8.6
arduino-cli compile --fqbn arduino:avr:nano:cpu=atmega328 firmware/ARDUnia_SpyScan
arduino-cli compile --fqbn arduino:avr:uno firmware/ARDUnia_SpyScan
```

| Mode | Purpose |
|---|---|
| SCAN | General relative magnetic activity |
| LOCATE | Track the energy near a locked, recently measured spectral peak; move the probe to trace it, not to infer bearing |
| ULTRA | Integrate spectral activity over six windows to improve detection of persistent weak signals, with slower response |
| AC50 | Analyze magnetic activity near 45–55 Hz; hardware validation pending; not NCV |

| Button gesture | Function |
|---|---|
| Single click | SCAN → LOCATE → ULTRA → AC50 → SCAN |
| Double click | Lock/unlock a fresh valid frequency; enters LOCATE |
| Hold 2 s to less than 5 s, then release | Recalibrate |
| Hold at least 5 s, then release | Return to SCAN and recalibrate |

## Measured prototype behaviour

With a 12 V motor powered from a lithium battery and boost converter, approximate detection distances were **5 cm** in one orientation, **15 cm** in the perpendicular orientation and **25–30 cm** in ULTRA. The repeated ULTRA response was approximately 3–4 s to alarm and less than 1 s to clear after switching off the motor. Observed spectral peaks were approximately 330 and 670 Hz. These are specific to the source, orientation and environment; they do not establish device identity or guaranteed range.

[Full test notes and limitations](docs/test-results.md).

## Automated checks

The [CI workflow](.github/workflows/ci.yml) compiles for the classic Nano and Uno and runs a host regression harness with simulated ADC/SSD1306/TWI/button behaviour, plus consistency checks on both PCB layouts’ net assignments and project files.

Run the host checks locally:
```sh
mkdir -p build
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I tests/mock tests/test_firmware.cpp -o build/test_firmware
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./build/test_firmware
python3 tests/check_hardware.py
```

CI does **not** substitute for hardware measurements, electrical safety checks, EMC compliance, or full KiCad ERC/DRC.

## Documentation

- [Persian README](README.fa.md)
- [Build, wiring and troubleshooting](docs/assembly.md)
- [Recorded bench results, test scope and limitations](docs/test-results.md)
- [Hardware design review and original KiCad reports](docs/hardware-review.md)
- [Longitudinal handle PCB (English)](hardware/handle/README.md) · [فارسی](hardware/handle/README.fa.md)
- [Change log](CHANGELOG.md)
- [Project page in Persian](https://ardunia.ir/projects/ardunia-spyscan)

The [retouched presentation image](docs/images/illustrative-hero.webp) is illustrative; use the original photos and KiCad files for technical reference.

## Author and license

Designed and developed by **Hamidreza Milaninia (حمیدرضا میلانی نیا)** / ARDUnia. Released under the [MIT License](LICENSE). Contributions, measurement reports and issue descriptions are welcome.

[ARDUnia](https://ardunia.ir/) — from idea to circuit.
