# Low-cost open-source juice spectrophotometer

A single-beam multispectral spectrophotometer for fruit juice, built from an AS7343 filter sensor, a warm-white LED and a Raspberry Pi Pico for **£71.70** in parts. It measures the absorbance of a sample in a 10 mm cuvette against a water blank, prompts the user on a small colour screen and logs readings to a microSD card.

It was built as a proof of concept. It is not a replacement for a bench spectrophotometer: read [Performance and limitations](#performance-and-limitations) before relying on a result.

![The finished device, showing the "Ready" prompt](docs/images/device_closed.jpg)

*The finished device: sample chamber with its screw-on cap, Blank (B) and Sample (S) buttons, and the screen.*


## How it works

Light from the LED passes through a 3 mm aperture, the cuvette and a second 3 mm aperture to the sensor, 26 mm from the LED. The AS7343 selects wavelengths with on-chip interference filters, giving 12 channels from 405 to 855 nm, each 22–100 nm wide, so no grating or wavelength calibration is needed. For each channel, with sample signal *S*, water blank *B* and dark signal *D*:

```
T = (S - D) / (B - D)        A = -log10(T) = ε c l
```

The shape of the absorbance spectrum indicates the juice, and its size indicates the concentration.

| Component | Part |
|---|---|
| Sensor | AS7343 breakout (Adafruit 6477), I²C |
| Light source | 3000 K warm-white LED, switched by a 2N3904 transistor |
| Microcontroller | Raspberry Pi Pico (RP2040) |
| Screen and storage | Adafruit 0.96" colour OLED (SSD1331) with microSD slot, SPI |
| Controls | Two buttons: Blank and Sample |
| Enclosure | 3D-printed PLA with a screw-on cap over the sample chamber |

## Repository layout

| Folder | Contents |
|---|---|
| `CODE/src/` | Firmware source (C, Pico SDK). Pins and thresholds are in `config.h` |
| `CODE/tests/` | Step-by-step hardware tests, and a laptop test of the juice model (`host/`) |
| `CODE/host/` | Laptop tools for collecting data |
| `CODE/*.uf2` | Ready-built firmware and hardware tests |
| `CODE/docs/diagrams/` | State machine and firmware diagrams |
| `CAD/` | Printed parts, as STEP files |
| `Wiring/` | Wiring diagram and its LaTeX source |
| `Calibration_data/` | Dilution series, spectra from the reference spectrophotometer (`Reference/`) and the model notebook |
| `Validation_data/` | Ten blind samples, never used to fit or choose a model |
| `docs/` | [Build guide](docs/BUILD_GUIDE.md), bill of materials, assembly drawing, user instructions and images |

## Build the device

The **[build guide](docs/BUILD_GUIDE.md)** has everything you need: parts and prices, dimensioned drawings, eight assembly steps with photos, wiring, hardware tests, calibration and troubleshooting.

In short:

1. Buy the parts and print the enclosure from `CAD/`. Use matte black PLA for the cuvette holder, because light leaking through it affects the reading.
2. Solder the stripboard and headers, then fit the parts to the lid.
3. Wire everything to the Pico and run the hardware tests before closing the box.
4. Calibrate your device. The model in the firmware was fitted to one device.

![Labelled exploded view of the device](docs/images/exploded_view_labelled.png)

*Exploded view. The top hat (the screw-on cap), wiring and screws are not shown.*

## Install the firmware

1. If the box is closed, remove the four corner screws and lift the lid, because BOOTSEL is inside. Hold BOOTSEL on the Pico while plugging in the USB cable. A drive called `RPI-RP2` appears.
2. Drag `CODE/juice_spectro.uf2` onto it. The screen shows red, green and blue bars, then a start-up check.

To test the hardware first, flash `step1_hello`, `step2_sensor`, `step3_lamp`, `step4_oled`, `step5_buttons`, `step7_sd` and `step8_final_check` in turn and read the result in a serial monitor. There is no step 6. Flash `juice_spectro.uf2` again afterwards.

To build from source, open `CODE/` in VS Code with the Raspberry Pi Pico extension (Pico SDK 2.3.1) and build the `juice_spectro` target.

## Take a measurement

1. Remove the pulp. Centrifuge the juice (9600 × *g* for 10 min at 4 °C was used here), or filter it, and use only the clear liquid.
2. Plug in the device and wait for the "Ready" prompt.
3. Insert a cuvette of water, close the cap and press **B** (Blank).
4. Swap the water for the sample, close the cap and press **S** (Sample).

Use the same cuvette, facing the same way, for the blank and the sample. The screen then shows the closest of the five juices, its concentration and a confidence value, or one of these messages:

| Message | Meaning |
|---|---|
| Not identified, Too dilute | The absorbance is too low to name a juice |
| Conc. uncertain | Pineapple or apple: treat the concentration as a rough guide only |
| Out of cal range | The concentration is outside the calibrated 6.25–100 % |

The confidence is how much closer the best match is than the second best. It is **not** the chance that the answer is right. The device always picks one of its five juices, even for a different drink.

Readings are saved to `LOG.CSV` on the SD card. To restart after an error, hold both buttons for 2 seconds.

A printable guide is in [`docs/Use_instructions.pdf`](docs/Use_instructions.pdf). Its photographs were taken with the demonstration firmware.

### Record to a laptop

```bash
pip install pyserial matplotlib
python3 CODE/host/collect_spectra.py <port>
```

This saves each blank and sample to a CSV file and plots each spectrum. The port is usually `/dev/cu.usbmodem…` on macOS or `COM…` on Windows. Close any other serial monitor first.

To record a guided calibration run on macOS or Linux:

```bash
cd CODE/host
cc -o calib_logger calib_logger.c
./calib_logger <port>
```

## Performance and limitations

The device was tested on centrifuged cranberry, pineapple, apple, orange and blackcurrant juice, at 100 to 6.25 % v/v, and compared with a bench spectrophotometer.

| Test | Result |
|---|---|
| Juice type, blind samples | 7 of 10 correct (95 % CI 40–89 %). With the "too dilute" rule in the firmware: 7 right, 2 wrong, 1 not identified |
| Linearity, cranberry, orange and blackcurrant | R² ≥ 0.98 |
| Linearity, pineapple and apple | R² = 0.77 and 0.54: concentration cannot be read back |
| Calibration slope, coloured juices | Known to ±19–29 % (95 % CI), estimated from the scatter about each line |
| Concentration, blind samples | Mean absolute error of 21 percentage points, dominated by two blackcurrant samples (59 and 79 points too high) |
| Absorbance compared with the reference | About half: slope 0.54 ± 0.01 (SD across the 450–555 nm channels) |
| Highest measurable absorbance | Levels off at 0.45–0.78 between 405 and 555 nm (a good spectrometer reaches about 3) |
| Use by one technical and one non-technical user | Both completed the steps, but on the demonstration firmware, so this did not test real results |

What this means in practice:

- **Stray and out-of-band light is the main limit.** It halves the measured absorbance, flattens the spectra and sets the absorbance ceiling.
- **Pineapple and apple cannot be told apart reliably.** Both blind pineapple samples were called apple. A dilute orange sample was called pineapple.
- **The uncertainties are estimates, and they are wide.** Each dilution was measured once, so there are no repeats. The intervals come from the scatter about each five-point line (three degrees of freedom, two for apple), and the classification result rests on ten samples.
- **Blackcurrant concentrations in the blind test were far too high**, even though its calibration line was good.
- **Only five centrifuged juices were tested.** Performance on cloudy juice, blends or other juices is unknown.

The most useful next steps are predicted to be narrow-band LEDs switched in turn, to remove out-of-band light, and at least three insertions per dilution, to measure the handling error. Neither has been tested.

## Reproduce the analysis

```bash
cd Calibration_data/model_v2
pip install -r requirements.txt
jupyter notebook juice_model_comparison.ipynb
```

The notebook compares twelve classifiers and five concentration models, scores them on the blind samples and exports the chosen one as C. It finds the data by relative path, so keep the folder structure as it is.

Label corrections are listed in `Calibration_data/model_v1/label_fixes.csv` for the calibration data and in the notebook for the validation data. The raw files keep the original labels.

### Updating the model on the device

The firmware uses the two files exported by the notebook, `juice_model.h` and `juice_model.c`. After a new calibration, copy them from `Calibration_data/model_v2/export/` to `CODE/src/analysis/`, then check them on a laptop before rebuilding:

```bash
cd CODE
cc -std=c11 -Isrc -Itests/host -I../Calibration_data/model_v2/export -o test_model \
   tests/host/test_model.c src/states/analyse_data.c src/analysis/identify.c \
   src/analysis/juice_model.c src/analysis/spectra.c -lm
./test_model ..
```

The model was fitted to one device. A new build needs its own calibration.

## Safety

The device runs from 5 V USB, with no mains voltage inside. Fill cuvettes away from the device and wipe up spills before inserting them. It is not intended for food safety, medical or regulatory decisions.

## Licence

Copyright 2026 Mia Perez-Vila.

| What | Licence | Full text |
|---|---|---|
| Hardware: `CAD/`, `Wiring/` (including the stripboard layout), `docs/BOM.xlsx`, `docs/assembly_drawing.pdf`, and the dimensioned drawings and stripboard layout in `docs/images/` | CERN Open Hardware Licence v2, Strongly Reciprocal (CERN-OHL-S-2.0) | [`LICENSE-HARDWARE`](LICENSE-HARDWARE) |
| Software: everything in `CODE/` except third-party code, and the notebook, scripts and exported C model in `Calibration_data/` | GNU General Public License v3.0 (GPL-3.0) | [`LICENSE`](LICENSE) |
| Documentation and data: this README, the build guide, user instructions and other images in `docs/`, and the measurements (including the reference spectra) in `Calibration_data/` and `Validation_data/` | Creative Commons Attribution 4.0 (CC BY 4.0) | [`LICENSE-DATA`](LICENSE-DATA) |

Modified versions of the hardware or software must be shared under the same licence, with their source files. The hardware source is at <https://github.com/kuronekomiya/Spectrophotometer>.

Third-party code keeps its own licence: FatFs R0.16 by ChaN (`CODE/lib/fatfs/LICENSE.txt`) and the Raspberry Pi Pico SDK (BSD-3-Clause).
