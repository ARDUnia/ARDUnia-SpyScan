# Test results and limitations

## Physical prototype results (developer observations, December 2026)

These are observations reported by the project developer during prototype development, not independent laboratory measurements or guaranteed specifications.

| Source | Observation |
|---|---|
| Mains-powered LED desk lamp | Relative RMS increased as the probe approached the exterior of the lamp; alarm response observed. |
| Loaded mobile charger | During approach from about 25 cm to the case, relative RMS rose from background to strong readings. Near the source, LIMIT flags and eventual near-zero minimum ADC readings were observed. 25 cm was the starting distance, not a measured detection range. |
| 12 V motor, lithium battery + boost module | Approx. 5 cm in one orientation; approx. 15 cm with perpendicular probe; approx. 25–30 cm with perpendicular probe in ULTRA. |
| Motor ULTRA timing | About 3–4 s to trigger, less than 1 s to clear after turning off the motor; repeated by the developer. |
| Motor/boost spectral observations | Sampled peaks around 330 and 670 Hz. A harmonic relationship or aliasing is possible; the actual source frequency was not independently verified. |
| AC50 | Software regression checked; physical validation with a known 50 Hz magnetic source remains pending. |

Earlier prototype logs showed calibrated noise near 4 ADC counts RMS, mean near 520 counts, and target sampling at 4 kHz. At a 5 V reference, ADC-count conversion is nominal only; field strength depends on sensor, frequency, orientation, gain and environment. The compiler report supplied by the developer for v1.3.0 showed 26,304 bytes of flash and 1,551 bytes of global RAM on the Uno build. Actual CI output may differ by toolchain/core version.

## Automated checks

The repository includes host regression tests with simulated ADC, time, OLED TWI bus and button. They exercise FFT peaks across 20–1,000 Hz, harmonics and 50/100 Hz flags, out-of-band/mixed cases, seeded background-noise rejection, weak repeated-signal confirmation, ULTRA response vs. SCAN, AC50 filtering, frequency lock, long/double/single button gestures, startup guard and display transfer/timeout. AddressSanitizer and UndefinedBehaviorSanitizer detect memory and undefined-behavior issues on the **host**, not AVR timing or stack use.

Local host regression on the release source passed with sanitizers (leak detection disabled because the local execution sandbox does not support it). The GitHub CI badge reports current automated checks. The AVR compilation matrix validates build/flash limits for Uno and the classic Nano; genuine hardware behaviour must still be measured. A separate static check verifies documented PCB nets and component values. It is not a substitute for ERC/DRC.

## Important limits

- Relative LF magnetic activity only; no calibrated µT, absolute sensitivity, or guaranteed detection distance.
- Not a direct detector of radio carriers, Wi-Fi/Bluetooth/cellular signals, device identity, or all hidden electronics.
- FFT bin spacing is not accuracy. The sampled spectral peak may represent a harmonic or alias if analog high-frequency content reaches the ADC.
- Not a non-contact voltage detector or electrical safety instrument.
- AC50 is experimental pending physical testing; absence of an alarm never establishes that mains voltage is absent.
- ULTRA deliberately takes longer to confirm persistent activity. Changes in ambient noise, orientation, shielding or the analog supply may affect response.
