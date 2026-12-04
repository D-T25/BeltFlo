# BeltFlo Load Cell Click Rev A — engineering draft
**Do not fabricate or power this design yet.** This branch is for the external-AVDD prototype only; never flash its firmware onto the stock Click, or stock firmware onto Rev A. The existing YF1 board and development branch are unchanged.

## Requirements
Amity 998, modified rear scrub, 8 rows at 6–7 mph; two proposed 500 lb Zemic H8C shear beams, Transcell JB-PCB-4 signal-trim summing board. Confirm mechanical dead weight, asymmetric loading, chain forces, shock and overload stops before finalizing cell capacity. One combined bridge channel, no change to BeltFlo UDP/CAN packets. Four-layer plug-in board, no host modifications.

## Power and signal
YF1 schematic PCBs/YF1/YF1.kicad_sch shows CON1 P10 tied to +5V, P7 to 3.3V, P8/P9 grounds, P11 SDA and P12 SCL. Rail presence is verified in the drawing, not available current on an actual board. Confirm source converter, current margin, voltage at socket, ripple and USB-only behavior.
Two 350-ohm bridges in parallel draw 28.6 mA at 5.0 V, about 29.5 mA at 5.1 V and 346.5 ohms each. ADC roughly 2 mA typical; provision at least 100 mA spare and target 200 mA source capacity. Internal ADC LDO is not used (10 mA limit). Target excitation 5.0–5.25 V **at bridge terminals**; verify cable losses and supplier minimum. ADC operating maximum 5.5 V. The YF1 nominal 5 V rail may not satisfy the minimum under load. Do not add a 5 V linear regulator to a 5 V input and expect regulation.
Prototype supply selection: mutually exclusive, normally-open assembly links from YF1 5 V or a separate protected regulated 5.1 V supply, never both. External supply must not backfeed YF1; common ground and controlled power sequencing required. Never connect tractor battery directly. Select final protection and regulator only after host rail measurement. Fuse/current limit, low-DCR ferrite and local bypassing; monitor rail with oscilloscope. Filtered rail feeds both ADC supplies and excitation; keep AVDD <= DVDD, use same post-filter node for both. Reference connects at excitation output terminal with short Kelvin traces. Four-wire cells cannot compensate cable drop; keep summing board close to ADC and use short output lead. Verify delivered excitation at both cell connections. Shield terminates at enclosure/chassis at one end; do not use shield as return.

## ADC
NAU7802SGI SOIC-16, I2C 0x2A. Channel 1, matched 47 ohm series resistors and 100 nF differential capacitor per Nuvoton application circuit; VBG 100 nF to ground; supply/reference decoupling at pins. Channel 2 optional PGA capacitor footprint DNP and CAP_EN off initially. DRDY test point only (5 V); poll via I2C. Internal oscillator; no crystal. Confirm unused inputs/clock pins against datasheet and reference design before ERC. Nominal 3 mV/V output assumed: at 5 V and full rated load output 15 mV. Gain 128 ADC range +/-19.53 mV, gain 64 +/-39.06 mV, so start gain 64 for shock headroom; mechanical overload limits unchanged. Existing calibration counts cannot be reused: create fresh uncalibrated PC profile, zero/span, confirm no integration with old settings. Calibration compatibility/version lock still required before release.

## I2C
Proposed two BSS138 bidirectional open-drain translators (gate to host 3.3 V, source host side, drain ADC side), 4.7k pullups on ADC side and optional DNP host-side pullups; measure host pullups before populating. Host and ADC supplies must be valid together; validate no backfeed on shutdown or external supply sequencing; if not acceptable use a powered-off-high-Z I2C buffer. Do not connect 5 V SDA/SCL or DRDY directly to ESP32. Start 100 kHz. Check rise times, VOL, bus capacitance.

## Prototype assembly
See pin-net.csv and bom-draft.csv. They are engineering inputs, not a KiCad schematic/netlist or manufacturing BOM. Use actual YF1 footprint and connector spacing from host PCB; verify notch/orientation, height and clearance. Ground plane, separate bridge return from noisy digital current via layout, keep analog differential routing short/symmetric, bypass caps at pins, keep digital away from input, keep power trace sized for fault current. Add test points on 5V, 3V3, EX+/EX-, both ADC input nodes and SCL/SDA. Label EX+, EX-, SIG+, SIG-, EXTERNAL AVDD ONLY. Validate signal pin order on actual load cell/summing board, not wire colors.

## Firmware
Analog.ino in this branch uses explicit register writes and skips the SparkFun default LDO initialization. Every PU_CTRL write checks AVDDS bit 7 is zero. Startup and reconnect use the same code. Gain 64, 80 SPS, internal offset calibration, error/timeout handling and configuration readback. Not compiled or hardware tested yet. Do not use any auto-built artifact for actual hardware until release gates pass.

## Bench acceptance
1. Inspect and ERC/DRC schematic and layout; independently verify socket coordinates and part pinouts. Do not fabricate until done.
2. With board absent, measure host rail and reserve current. Verify loaded rail with 175-ohm dummy load, check ripple and startup/shutdown/USB-only state. Select one supply link only. If host rail cannot meet bridge voltage, use isolated-from-host-positive external regulated supply option after sequencing review.
3. Current-limited supply; initially no bridges. Verify 5 V-class rail, no >5.5 V transient, 3.3 V host levels, no backfeed and AVDD <= DVDD. Verify PU_CTRL bit7=0 on boot, reconnect, watchdog, reset, OTA; ensure incompatible firmware cannot be loaded before production (hardware protection/interlock still a release gate).
4. Add dummy bridge(s), then one cell, then two. Measure current and terminal excitation, common mode around half supply, correct polarity and raw output. Test open and short circuit behavior, recovery and no false accumulated pounds. Check ripple with Ethernet/WiFi/CAN active.
5. Use fresh profile; zero moving empty chain, span stopped known weight with machine locked out; verify left/right and middle with same reference weight, trim junction then recalibrate. Target bench repeatability <=1 lb (provisional, not field accuracy guarantee).
6. Check moving-belt integration with known mass and travel, no double counting, stopped belt, empty threshold and stale ADC. Verify reference ticket correction, repeat tests cold/warm and under vibration. Design mechanical overload stops based on actual cell deflection and rated loading, do not use ADC clipping as protection.

## Sources
- Nuvoton NAU7802 Rev 2.7 pp 6–8, 22–24, 26–28: https://www.nuvoton.com/export/resource-files/en-us--DS_NAU7802_DataSheet_EN_Rev2.7.pdf
- Zemic H8C datasheet: https://zemic.com.tr/upload/H8C-Datasheet1.pdf
- SparkFun library: https://github.com/sparkfun/SparkFun_Qwiic_Scale_NAU7802_Arduino_Library
- YF1 host: ../YF1/YF1.kicad_sch
