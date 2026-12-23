# Build guide

How to build, test and calibrate the juice spectrophotometer. For what it can and cannot measure, see [Performance and limitations](../README.md#performance-and-limitations).

**Contents:** [Parts](#1-parts) · [Tools](#2-tools) · [Printed and cut parts](#3-printed-and-cut-parts) · [Assembly](#4-assembly) · [Wiring](#5-wiring) · [Firmware and hardware tests](#6-firmware-and-hardware-tests) · [Calibration](#7-calibration) · [Troubleshooting](#8-troubleshooting) · [Safety](#9-safety)

![Labelled exploded view of the device](images/exploded_view_labelled.png)

*Exploded view. The top hat (the screw-on cap), wiring and screws are not shown. The CAD model shows a Pico 2, but the device uses the original Raspberry Pi Pico.*

## 1. Parts

Prices include VAT. For kits and sheet stock, the cost is for the amount used. A spreadsheet version is in [`BOM.xlsx`](BOM.xlsx).

| Item | Description | Part number | Supplier | Qty | Cost (£) |
|---|---|---|---|---|---|
| Display and SD reader | Adafruit 0.96" colour OLED (SSD1331) with microSD holder | 684 | RS | 1 | 23.13 |
| Spectral sensor | Adafruit AS7343 breakout | ADA6477 | The Pi Hut | 1 | 18.90 |
| LED | Intelligent LED Solutions 3 V warm white, 3000 K | ILH-PU01-WM90-SC221-WIR200 | RS | 1 | 8.22 |
| Power supply | Raspberry Pi 12.5 W micro-USB, UK plug | SC0625 | The Pi Hut | 1 | 7.70 |
| Microcontroller | Raspberry Pi Pico (RP2040) | SC0915 | The Pi Hut | 1 | 3.80 |
| Push buttons | Schurter tactile switch, SPST-NO, through hole | 1301.9302 | RS | 2 | 1.12 |
| Stripboard | Vero stripboard, 18.2 × 44 mm used | 01-0021 | RS | 1 | 0.50 |
| Stackable headers | 6-pin | FIT0147 | The Pi Hut | 2 | 2.80 |
| Jumper wires (M/F) | 20 × 6" | 102864 | The Pi Hut | 1 | 1.70 |
| Jumper wires (F/F) | MikroElektronika MIKROE-511, 150 mm | 102805 | The Pi Hut | 1 | 1.70 |
| Resistor, 27 Ω | ±5 %, 0.25 W (red-violet-black-gold), in series with the LED | 102328 (kit) | The Pi Hut | 1 | 0.01 |
| Resistor, 1 kΩ | ±1 % (brown-black-black-brown-brown), one for the transistor base and one mirrored spare | 102328 (kit) | The Pi Hut | 2 | 0.02 |
| Transistor | onsemi 2N3904, NPN, TO-92 | 2N3904TFR | RS | 1 | 0.05 |
| PLA filament | 120 g: matte black for the cuvette holder, any colour for the rest | – | Bambu Lab | – | 1.68 |
| Aluminium plate | RS PRO 2 mm sheet, 25.4 × 20.5 mm used, holds the LED | 783-243 | RS | 1 | 0.13 |
| Screws and nuts | 16 M2×12, 4 M2×8 and 10 M2×6 screws; 6 M2 nuts | – | – | – | 0.24 |
| **Total** | | | | | **71.70** |

You also need a microSD card (32 GB or smaller, FAT32) and 10 mm cuvettes. These are not in the total.

## 2. Tools

3D printer (0.4 mm nozzle), laser cutter, drill with a 1.6 mm bit, Allen keys, screwdriver, soldering iron, wire strippers, side cutters, multimeter, glue and a laptop. To prepare samples: a 1.5 mL pipette, and a centrifuge with tubes or coffee filters.

## 3. Printed and cut parts

| File in [`CAD/`](../CAD) | Part | Print notes |
|---|---|---|
| `box.stp` | Main enclosure | PLA |
| `lid.stp` | Lid | PLA |
| `cuvette_holder.stp` | Cuvette holder, with 3 mm apertures 8.5 mm above the floor | Matte black PLA, walls at least 2 mm thick so that they are opaque |
| `Tophat.stp` | Screw-on cap over the sample chamber | PLA |
| `Button_blank.stp`, `Button_sample.stp` | Button caps, marked B and S | PLA, in two different colours |

Laser-cut the LED plate from 2 mm aluminium, using drawing E in the second figure below.

![Dimensioned drawings of the enclosure](images/fig_drawing_body.png)

*Enclosure, in mm. (A) Overview. (B) Box, side. (C) Box, top. (D) Lid, top. (E) Top hat, side. (F) Buttons, side and bottom.*

![Dimensioned drawings of the cuvette holder and LED plate](images/fig_drawing_holder.png)

*Cuvette holder and LED plate, in mm. (A) Overview. (B) Sensor side. (C) Light side. (D) Top. (E) LED plate.*

## 4. Assembly

The [assembly drawing](assembly_drawing.pdf) shows where each part goes.

### Step 1. Prepare the printed parts

Print the parts and cut the aluminium plate. Drill the screw holes, including those in the bottom of the box, with a 1.6 mm bit so that the M2 screws thread cleanly. Leave the 2.2 mm clearance holes as printed.

<img src="images/assembly/step1.jpg" width="420" alt="Drill, printed cuvette holder and printed box">

### Step 2. Fix the Pico

Solder header pins to the Pico, the AS7343 breakout and the OLED/SD breakout. On the Pico, solder them upside down, with the long pins on the chip side, so that it lies flat in the box with its pins facing up. Fix it with four M2×6 screws.

<img src="images/assembly/step2.jpg" width="420" alt="Pico with header pins soldered on the chip side">

### Step 3. Make the stripboard

Cut the tracks and solder the parts as in the [stripboard layout](#stripboard). The two buttons go on the copper side. The headers, transistor and resistors go on the other side. Trim the long leads afterwards.

<img src="images/assembly/step3.jpg" width="420" alt="Stripboard with the buttons on the copper side, before trimming the leads">

### Step 4. Prepare the screen

Trim and sand the solder joints on the back of the OLED/SD breakout so that it sits flat.

<img src="images/assembly/step4.jpg" width="420" alt="OLED and microSD breakout with header pins">

### Step 5. Assemble the light box

1. Fix the LED to the plate with four M2×8 screws and two M2 nuts.
2. Fix the plate to the cuvette holder with four M2×12 screws.
3. Press the AS7343 breakout into its slot, sanding the slot if it is tight. Fix it with four M2×12 screws.
4. Check that a cuvette slides in freely and that the two apertures line up.

<img src="images/assembly/step5.jpg" width="420" alt="LED plate fitted to the cuvette holder">

### Step 6. Fit the parts to the lid

Insert all the screws loosely before tightening any of them.

- Screen: four M2×6 screws and nuts
- Stripboard: two M2×6 screws
- Cuvette holder: four M2×12 screws

<img src="images/assembly/step6.jpg" width="420" alt="Cuvette holder, stripboard and screen fixed to the underside of the lid">

### Step 7. Wire up and test

Connect the parts as in [Wiring](#5-wiring). Then [flash the firmware and run the hardware tests](#6-firmware-and-hardware-tests) before closing the box, because the BOOTSEL button is inside.

<img src="images/assembly/step7.jpg" width="420" alt="Wiring between the lid parts and the Pico in the box">

### Step 8. Finish

1. Glue on the button caps: B on Blank and S on Sample.
2. Fold in the wires without trapping them, and line up the USB socket and SD slot with their openings.
3. Close the box with the last four M2×12 screws, one in each corner.
4. Screw on the cap.

<img src="images/assembly/step8.jpg" width="420" alt="Finished lid with the button caps and screen">

## 5. Wiring

![Wiring diagram](images/wiring_pico1.png)

The LaTeX source and a PDF are in [`Wiring/`](../Wiring).

| Pico pin | GPIO | Connects to |
|---|---|---|
| 1 | GP0 | 1 kΩ, then 2N3904 base (lamp on when high) |
| 4 | GP2 | Blank button (other side to 3V3) |
| 5 | GP3 | Sample button (other side to 3V3) |
| 9 | GP6 | OLED/SD breakout SDCS |
| 10 | GP7 | OLED/SD breakout OCS (screen chip select) |
| 11 | GP8 | OLED/SD breakout RST |
| 12 | GP9 | OLED/SD breakout D/C |
| 14 | GP10 | OLED/SD breakout SCK |
| 15 | GP11 | OLED/SD breakout MOSI |
| 16 | GP12 | OLED/SD breakout MISO |
| 17 | GP13 | OLED/SD breakout CD (card detect) |
| 24 | GP18 | AS7343 INT |
| 25 | GP19 | AS7343 GPIO (wired, but not used by the firmware) |
| 26 | GP20 | AS7343 SDA |
| 27 | GP21 | AS7343 SCL |
| 36 | 3V3(OUT) | AS7343 VIN and both buttons |
| 39 | VSYS | OLED/SD breakout VCC |
| 40 | VBUS | 27 Ω, then LED anode |
| 8, 38 | GND | OLED/SD breakout GND, AS7343 GND and 2N3904 emitter |

The LED cathode goes to the 2N3904 collector.

### Stripboard

![Stripboard layout](images/stripboard.png)

## 6. Firmware and hardware tests

**Flash a `.uf2` file (no build tools needed)**

1. If the box is closed, remove the four corner screws and lift the lid to reach the Pico.
2. Hold BOOTSEL while plugging in the USB cable. A drive called `RPI-RP2` appears.
3. Drag the `.uf2` file onto it.

**Test the hardware.** Flash each file from [`CODE/`](../CODE) in turn and check for the pass message in a serial monitor (115 200 baud). There is no step 6.

| File | Tests |
|---|---|
| `step1_hello.uf2` | Pico and USB |
| `step2_sensor.uf2` | AS7343 sensor |
| `step3_lamp.uf2` | LED |
| `step4_oled.uf2` | Screen |
| `step5_buttons.uf2` | Buttons |
| `step7_sd.uf2` | SD card |
| `step8_final_check.uf2` | Everything together |

If a part fails, use `step9_diag` (sensor and SD card), `step10_lamp_gp0` (lamp pin) or `step11_lamp_led_pico1` (lamp LED).

**Load the main firmware.** Flash `juice_spectro.uf2`. The screen shows red, green and blue bars, then a start-up check. This version (3.1) has been checked against recorded readings on a laptop, but not yet with real samples on the device. `demo_apple.uf2` is a demonstration: it always shows the same made-up result and measures nothing.

**Build from source.** Install VS Code with the Raspberry Pi Pico extension (Pico SDK 2.3.1), open `CODE/` and build the `juice_spectro` target. Pins and thresholds are in `CODE/src/config.h`.

## 7. Calibration

The model in the firmware was fitted to one device, so a new build needs its own calibration. This is the improved procedure. The calibration data in this repository used one reading per dilution, not three.

1. Centrifuge each juice (9600 × *g*, 10 min, 4 °C) and keep only the clear liquid, or use a coffee filter.
2. Prepare 3 mL of each dilution in water: 100, 50, 25, 12.5 and 6.25 % v/v. Each is 1.5 mL of the previous level plus 1.5 mL of water. Mix gently to avoid bubbles.
3. Connect the device to the laptop and start the logger. On macOS or Linux:

   ```bash
   cd CODE/host
   cc -o calib_logger calib_logger.c
   ./calib_logger <port>
   ```

   To log to the SD card only, type `CALIBRATE` in a serial monitor instead.
4. Follow the screen. The first water blank sets and locks the gain for the run.
5. Wipe the cuvette faces with lens tissue before each insertion. Hold it by the frosted sides, if it has any.
6. For each juice in order (cranberry, pineapple, apple, orange, blackcurrant), insert a water blank, then each dilution from most to least concentrated. Take the cuvette out and put it back three times for each one. Press **Sample** to measure a step, or **Blank** to redo the previous one.
7. Finish with a water blank. The run passes if this blank is within 1 % of the first in every channel, there are no SATURATED or LIT<DARK flags, and absorbance rises with concentration in each series.
8. Measure the same dilutions on a reference spectrophotometer (1 nm steps, 400–800 nm, water baseline).
9. Fit and export the model with the [notebook](../Calibration_data/model_v2/juice_model_comparison.ipynb), and check it on separate validation samples. Then [update the model on the device](../README.md#updating-the-model-on-the-device).

## 8. Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| Screen stays black | No power, OLED wiring or wrong firmware | Check the USB cable, VCC on pin 39 and the SPI wires. Reflash `juice_spectro.uf2` |
| Colour bars missing or in the wrong colours | OLED D/C, RST or CS swapped | Check GP7–GP9 and run the step 4 test |
| "Sensor not found" | I²C wiring | Check SDA (GP20), SCL (GP21), 3V3 and GND. Run the step 2 test |
| "Stray light" or "Close the lid" | Cap not fully closed, or room light leaking in | Screw the cap on fully, avoid direct sunlight and check the print for cracks |
| "Out of range (saturated or lit below dark)" | Sample too strong, lamp too bright or lamp not on | Dilute 1:2, take a new blank and run the step 3 test |
| Blank too weak | LED not lit or misaligned | Check the 2N3904 and the 27 Ω resistor. Realign the LED with the aperture |
| Absorbance negative or jumping | Different cuvette or orientation for the blank, fingerprints, bubbles or pulp | Use one cuvette, the same way round. Wipe the faces, tap out bubbles, remove the pulp and take a new blank |
| "SD: not saved" | Card missing, full or not FAT32 | Insert a FAT32 card of 32 GB or less. Results are still saved to flash memory |
| Wrong name for a pale juice | Pineapple and apple look very similar to this sensor | Known limitation. Confirm on a reference instrument |
| "Too dilute" | Mean absorbance below 0.025 | Use a more concentrated sample if you can |
| Logger says "Lost the serial port" | Cable unplugged, or a serial monitor still open | Close other serial programs, replug and restart the logger |
| `RPI-RP2` does not appear | BOOTSEL not held while plugging in | Hold BOOTSEL first, then plug in |
| Not sure which part has failed | – | Run the hardware tests one at a time |

## 9. Safety

The device runs from 5 V USB only. The LED dissipates about 0.21 W. Fill the cuvette outside the device and wipe up spills before inserting it.
