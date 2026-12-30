# Changelog

## Hardware update — 2026-12-30 (firmware remains 1.3.0)

- Added the longitudinal handle PCB as an alternative to the original tested board, including updated KiCad sources and CAD renders.
- Added the PCB-mounted D4 switch, relocated C6 near A1 and documented five jumpers with the Nano-dependent GND return.
- Added English/Persian layout notes, CAD reports and checks for both layouts. The new hardware has not yet been bench-tested; the submitted CAD layout is preserved unchanged.

## 1.3.0 — initial public release source

- Four operating modes: SCAN, LOCATE, ULTRA and experimental AC50.
- Six-window spectral averaging in ULTRA and narrow magnetic field analysis near 50 Hz in AC50.
- Weak-tone tracking with calibrated spectrum and confirmation windows.
- Frequency lock/unlock, probe-button controls and recalibration.
- Compact SSD1306 driver and shared 1024-byte display/FFT buffer for ATmega328P.
- More audible 3.2 kHz passive-piezo alert, with 80 ms pulses.
- Documentation, original KiCad design and photos, compiled-board CI and host regression harness added for publication.

Earlier versions were prototype development builds. The AC50 hardware test and a clean production PCB revision remain future work.
