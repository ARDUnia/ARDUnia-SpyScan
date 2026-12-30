# Assembly and operating guide

## 1. Safety and scope

Operate from regulated 5 V USB power only. Do not connect this instrument or its probe to mains, an energized conductor, or an unknown voltage. It is an educational magnetic activity detector, not NCV and not a proof of absence of voltage. The analog output does not measure calibrated field strength. Disconnect power before changing wiring.

### Safety and limitation of liability

ARDUnia SpyScan is an experimental, open-source educational project (hardware designs, firmware and documentation), supplied **as is**, without warranty of any kind, express or implied. It is not a certified safety instrument, a calibrated measuring device or a guarantee of detecting hidden electronic devices.

Anyone who builds, modifies, assembles, tests or uses the project does so at their own risk and is responsible for checking component ratings, polarity, wiring, insulation, short circuits, power supply and safe working conditions before operating it. Use only a regulated 5 V USB supply; disconnect power before changing connections. Never connect the device or probe to mains or energized conductors, and never rely on it to verify the absence of voltage.

To the extent permitted by applicable law, the author, copyright holders and contributors disclaim liability for loss or damage, direct or indirect, including damage to electronic components, instruments or other property, personal injury or death, resulting from construction, modification, testing, operation, misuse, failure to detect a signal or reliance on this project. Nothing in this notice excludes or limits liability where such exclusion or limitation is prohibited by applicable law. See the [MIT License](../LICENSE).

For the full project notice, see [Safety and limitation of liability](../README.md#safety-and-limitation-of-liability).

## 2. Probe

![Actual wound ferrite probe before final assembly](images/ferrite-probe.webp)

The built sample used an approximately 7.5 × 7.7 mm oval ferrite cross-section, approximately 50 mm length, a 38 mm winding area and 9.8 m of 0.2 mm enamelled wire. The estimated 350–400 turns were not counted. Three insulated layers and a partial fourth were reported; the actual resistance was about 6.4 Ω after deducting the 0.2 Ω meter-lead resistance from 6.6 Ω displayed.

Insulate the ferrite with paper tape and wind in the same electrical direction, insulate layers, remove enamel at terminations, check continuity, then protect the winding with nonconductive heat shrink. Rotate the rod during measurements to find maximum coupling. Do not use a conductive sleeve that forms a shorted turn around the sensor.

Use a shielded signal cable and a complete return path. If there is a separate return conductor, connect shield to circuit ground at the device end; if the shield is the only return path, connect it to the coil return too. Keep the remote button's wires away from sensitive signal wiring.

## 3. Analog schematic

![Schematic from the archived KiCad design](../hardware/exports/schematic.svg)

| Reference | Connection |
|---|---|
| R1 10k, R2 10k | R1 VREF–GND; R2 +5V–VREF |
| C2 10µF, C3 100nF | VREF–GND (C2 positive to VREF if polarized) |
| LM358 pins 3, 5 | VREF |
| LM358 pins 8, 4 | +5V, GND respectively |
| C4, C5 100nF | +5V–GND; place C4 very close to LM358 supply pins |
| L1 | One terminal GND; other terminal to C1 |
| C1 1µF | Between L1 and R3; if polarized, positive towards R3 |
| R3 10k | C1 to LM358 pin 2 |
| R4 100k | LM358 pins 1–2 (first-stage feedback) |
| R5 1k | LM358 pin 1 to pin 6 |
| R6 4.7k | LM358 pins 6–7 (second-stage feedback) |
| C7 10nF | In parallel with R6 |
| LM358 pin 7 | Nano A0 |

Note: both stages are inverting around VREF. Their nominal passband gains are −10 and −4.7 (combined +47). The input coupling and C7 affect gain vs. frequency. The LM358 cannot swing to both rails, and the analog circuit does not provide a complete anti-aliasing filter.

## 4. Digital connections

| Nano pin | Connection |
|---|---|
| A0 | LM358 pin 7 |
| A1 | B10K wiper; C6 100nF A1–GND; outer terminals to 5V/GND |
| A4 / A5 | OLED SDA / SCL |
| D4 | Normally open momentary pushbutton to GND, internal pull-up |
| D7 | R7 220 Ω to red LED anode; cathode GND |
| D8 | R8 220 Ω to green LED anode; cathode GND |
| D9 | R9 1 kΩ to passive piezo positive; negative GND |
| 5V / GND | Common regulated supply; OLED module must support the applied voltage |

The original drawing does not route D4: add the physical button wiring independently. The [longitudinal handle PCB](../hardware/handle/README.md) routes SW1 (D4 to GND) directly; do not duplicate the external switch unless desired. Verify the OLED module's pin order and logic voltage; do not assume all four-pin modules share the same order. Firmware checks 0x3C and 0x3D. Potentiometer controls thresholds only, not the analog gain; reverse outer terminals or set REVERSE_SENS if needed.

## 5. PCB

Choose between the original prototype below and the [longitudinal handle design](../hardware/handle/README.md) ([فارسی](../hardware/handle/README.fa.md)). The latter uses five front-layer jumpers and depends on the internal connection of the installed Nano GND pins; verify continuity before power-up. Its CAD review and mechanical notes are separate.

![Bottom copper and board outline](../hardware/exports/pcb-bottom.svg)

![Component side and front jumper paths](../hardware/exports/pcb-component-jumpers.svg)

Use the editable KiCad 10 archive and preview drawings. The physical board used bottom copper and insulated front-side wire jumpers, not fabricated top copper. Check orientation and scaling before any artwork is used. **The archive is not production-ready:** dimensions on Edge.Cuts, courtyard overlaps, missing library links and other reported items must be reviewed before manufacture. C4 was fitted under the IC socket in the built sample. See [hardware review](hardware-review.md).

## 6. First power-up

1. With power disconnected, check rail continuity and resistance, verify resistor values and capacitor orientation, confirm LM358 socket orientation and look for shorts/cold joints.
2. With the op amp removed, apply regulated 5 V and check VREF close to half the supply.
3. Disconnect power, fit the LM358, reconnect power and check the idle output at pins 1 and 7 near VREF (exact offsets depend on parts and load). Do not rely on a reading from an incorrectly numbered package.
4. Compile and upload the firmware following the [README](../README.md). During calibration keep the probe still and away from the signal to be detected. Start with moderate sensitivity.
5. For tracing sources, move and rotate the probe; for ULTRA hold it still for several seconds. A LIMIT indication is conservative headroom warning, not proof of clipping; move the probe away.

## 7. Display and controls

The header shows mode, sensitivity and READY/DETECT/WAIT/LIMIT/DC!/TIME! status. SIG and PK are relative UI percentages; Hz is a spectral estimate or a locked/held frequency (look at the neighboring indicator). RMS and Q are sampled ADC counts and spectral share, not calibrated field units. The piezo uses a 3.2 kHz tone with level-dependent intervals. Single click cycles modes, double click locks/unlocks a fresh valid peak, long press on release recalibrates (2–<5 s) or resets mode to SCAN (≥5 s).

## 8. Troubleshooting

| Symptom | Check |
|---|---|
| OLED blank | Supply, module pin order, I2C wiring/address |
| Both LEDs lit / constant alarm | Supply, VREF, LM358 pin numbering, shorts, cold joints; recalibrate in quiet environment |
| No sensitivity change | A1, pot end terminals, wiper, pot direction |
| No signal | Coil continuity, cable return, output of each analog stage, probe angle; try known low-voltage source |
| Frequency blank | Too weak, mixed, out-of-band, near headroom limit, guarded or timing fault |
| LIMIT / DC! | Back away from source / check VREF and analog bias |
| Slow response in ULTRA | Expected averaging delay; hold the probe still |

For diagnostic readings use Serial Monitor at 115200 baud; see [test results](test-results.md).
