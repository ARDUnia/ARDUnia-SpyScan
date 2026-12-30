# Longitudinal PCB — handle layout

[فارسی](README.fa.md) · [Main project](../../README.md) · [Assembly guide](../../docs/assembly.md)

This is the alternative narrow PCB for mounting the electronics *inside the handle* of ARDUnia SpyScan. It preserves the circuit and firmware v1.3.0 of the original tested prototype. The original, wider prototype files remain in [hardware/kicad](../kicad/). This layout is a design revision, not a second physically validated prototype.

![User-supplied front 3D preview](exports/3d-front.png)
![User-supplied bottom 3D preview](exports/3d-bottom.png)

These are the supplied KiCad 3D renders, not photographs of an assembled handle. Some module bodies are not shown by the 3D models. The older dimension annotations in the images are not the exact board outline.

## Safety and limitation of liability

ARDUnia SpyScan is an experimental, open-source educational project (hardware designs, firmware and documentation), supplied **as is**, without warranty of any kind, express or implied. It is not a certified safety instrument, a calibrated measuring device or a guarantee of detecting hidden electronic devices.

Anyone who builds, modifies, assembles, tests or uses the project does so at their own risk and is responsible for checking component ratings, polarity, wiring, insulation, short circuits, power supply and safe working conditions before operating it. Use only a regulated 5 V USB supply; disconnect power before changing connections. Never connect the device or probe to mains or energized conductors, and never rely on it to verify the absence of voltage.

To the extent permitted by applicable law, the author, copyright holders and contributors disclaim liability for loss or damage, direct or indirect, including damage to electronic components, instruments or other property, personal injury or death, resulting from construction, modification, testing, operation, misuse, failure to detect a signal or reliance on this project. Nothing in this notice excludes or limits liability where such exclusion or limitation is prohibited by applicable law. See the [MIT License](../../LICENSE).

## Design and enclosure

- PCB outline (Edge.Cuts): approximately **116.43 × 24.11 mm**. Measure the actual board and enclosure before making the handle.
- The display, pushbutton, LEDs and buzzer are grouped toward the control end; the LM358 and probe input are at the opposite end. The classic Nano occupies the middle. Separating the sensitive analog input from digital and acoustic components helps reduce coupling; no noise improvement is claimed without a bench comparison.
- A momentary normally-open SW1 is now routed **between D4 and GND**. The firmware already uses INPUT_PULLUP, so no additional pull-up or code change is needed.
- C6 (100 nF) is now near A1, approximately 4.9 mm pad-to-pad straight-line distance from the Nano A1 pin; it filters the potentiometer signal.
- Provide clearance for the OLED module, Nano USB connector, socket/header height, C5/C6 and the three resistors under the Nano, the potentiometer shaft, LED lenses and button actuator. Check R3/R6/C7 spacing, cable strain relief and the actual probe connection; the L1 3D footprint is a representation, not a requirement to install a radial inductor on the PCB.
- Use a nonconductive handle, keep the probe/cable return and sensitive input away from buzzer/digital wires, and avoid a conductive closed loop around the ferrite probe. Keep the 5 V USB input accessible. The device is not an NCV or a mains safety instrument.

## Single-sided assembly

The bottom copper is the etched layer. The five individual front-layer wire bridges must be installed as insulated jumpers (not the top GND copper zone). The F.Cu jumper preview was exported from a temporary copy with the zone removed. Connect each via endpoint through the hole to its bottom copper pad; a home-made single-sided board does not have plated-through vias.

| Jumper (net) | Via endpoint coordinates in KiCad (mm; x, y) |
|---|---|
| VREF | (153.29, 51.18) → (164.03, 51.03) |
| +5V, control section | (105.36, 36.28) → (105.36, 43.77) |
| +5V, analog section | (172.66, 41.68) → (185.05, 41.64) |
| LM358 stage 2 inverting input | (169.76, 54.90) → (171.41, 50.14) |
| D4 switch | (101.90, 56.86) → (128.24, 55.87) |

**Ground return:** the designer intentionally removed the sixth GND jumper from C5 pad 2 (connected to Nano header pad 29, GND) to Nano header pad 4 (GND). The two GND pins are intended to be connected inside the installed Nano module. Verify continuity between both module GND pins before assembly and verify all GND points after installation, with USB/power disconnected. With the Nano removed, the bare PCB has two separate GND regions; KiCad correctly reports one unconnected item. If the module does not provide continuity, or if an improved ground-return path is needed for weak-signal measurements, restore an insulated GND jumper between C5 pad 2 and Nano header pad 4. This means six jumpers instead of five. A temporary DRC check with that optional jumper restored had zero unconnected items. This is not a clean DRC result for the submitted five-jumper layout.

## CAD files and downloads

- [KiCad 10 project, PCB and schematic](kicad/)
- [Schematic SVG](exports/schematic.svg)
- [Bottom copper SVG](exports/pcb-bottom.svg)
- [Component-side jumper locations SVG](exports/pcb-component-jumpers.svg)
- [Shared bill of materials](../BOM.csv)

The supplied `ARDUnia SpyScan-l(2).zip` CAD files and 3D previews were preserved byte-for-byte; the SVGs and reports were generated separately. The SVGs are review drawings: check scale and mirroring in KiCad before etching.

## Remaining checks before manufacture

| CAD check (KiCad 10.0.8) | Result |
|---|---|
| Schematic/PCB net assignment parity | 0 discrepancies |
| DRC, as supplied | 92 violations (18 errors, 74 warnings), plus 1 unconnected item due to the module-dependent GND connection |
| DRC, top GND zone removed in temporary copy | Same 92 violations and 1 unconnected item |
| Schematic ERC | 91 messages (24 errors, 67 warnings) |

The two probe pads now have approximately 0.79 mm copper-to-edge clearance. The +5V via at (105.36, 36.28) still has only 0.37 mm clearance, below the configured 0.50 mm. The recommended change is to move it inward (e.g. toward y=36.8 mm) and reroute. The redundant 1.3 mm +5V track stub is also still reported. Other findings include overlapping courtyards, through-hole pads beneath Nano and unavailable local footprint/symbol libraries. Review the [original DRC](validation/drc-report.txt), [single-sided DRC](validation/drc-single-sided-report.txt) and [ERC](validation/erc-report.txt) before fabrication. No certification, manufacturing approval or physical performance test of this layout is claimed.

Use firmware v1.3.0 without modification. Start with the unpowered continuity checks and VREF/idle output tests in the assembly guide, then compare noise baseline and ULTRA response to the original prototype.
