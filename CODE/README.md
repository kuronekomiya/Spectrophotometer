# Juice spectrophotometer firmware for the Pico 1 (RP2040): colour screen + SD card logging

Raspberry Pi Pico 1 (RP2040) + AS7343 + warm-white LED (GP0), Blank/Sample buttons (GP2/GP3),
Adafruit 0.96" colour OLED (SSD1331, 96x64) with microSD slot on SPI1.
The RGB status LED and the old I2C OLED are gone.

## Juice model (firmware 3.1, 23 Dec)
After each sample the device names the juice and gives its concentration, using the
model chosen in `Calibration_data/model_v2/juice_model_comparison.ipynb`.

| File | What it does |
|---|---|
| `src/analysis/juice_model.h`, `.c` | The fitted numbers and the maths, exported by the notebook. Do not edit by hand |
| `src/analysis/identify.c` | Calls the model and adds the confidence |
| `src/states/analyse_data.c` | Absorbance, then `identify()`, then warnings |
| `tests/host/test_model.c` | Laptop test: replays all 34 recorded readings through this code |

- **Too dilute**: mean absorbance below 0.0247, so no juice or concentration is given.
- **Conc. uncertain**: shown for pineapple and apple, whose calibration slopes cannot be told apart from zero.
- **Out of cal range**: concentration outside 6.25-100 %.
- **conf.** is how much closer the best juice is than the second best. It is not the
  chance of being right: wrong answers in the recorded data had up to 94 %.
- Anything that is not one of the five juices is still given the name of the closest one.

New calibration: re-run the notebook, copy `export/juice_model.h` and `.c` into
`src/analysis/`, run the laptop test, rebuild and flash.

## Board: Pico 1 (RP2040), 17 Dec
Built for the original Raspberry Pi Pico (`PICO_BOARD pico` in CMakeLists.txt).
The Pico 1 has the same pin layout, so all GPIO and pin numbers are unchanged;
it has 2 MB flash (the 1 MB flash log still fits) and 264 kB RAM (plenty).
The screen/SD board VCC now goes to **pin 39 (VSYS)**: about 4.7 V when powered
from USB (VBUS minus a diode), fine for the board's own 3.3 V regulator.

## What changed from v2
- **RGB status LED removed** (`drivers/rgb.*`, `tests/step6_rgb.c`, every `rgb_set`).
- **New screen**: `drivers/ssd1331.c` (colour, 8 lines x 16 characters) on
  `drivers/spi_bus.c` (SPI1, shared with the SD card). The I2C OLED driver and the
  I2C pin switching are gone; I2C0 is now only the sensor.
- **Pins** (`src/config.h`, full map in `Wiring/wiring_pico1.pdf`):

  | Breakout | Pico GPIO | Pico pin |
  |---|---|---|
  | CD | GP13 | 17 |
  | MISO | GP12 | 16 |
  | MOSI | GP11 | 15 |
  | SCK | GP10 | 14 |
  | (skip, GND) | | 13 |
  | D/C | GP9 | 12 |
  | RST | GP8 | 11 |
  | OCS | GP7 | 10 |
  | SDCS | GP6 | 9 |
  | GND | GND | 8 |
  | VCC | VSYS | 39 |
- **Start-up check**: colour bars first (the screen cannot be read back by the
  Pico, so *you* check it: red, green and blue bars = screen OK), then a check
  screen: Screen, Sensor, Light (stray light), SD card, Flash log, log rows.
  The SD check starts the card, mounts FAT32, writes a test file and reads it back.
- **Every error is shown on the screen**: red error code + short explanation
  (`messages.c`, `msg_screen`), "Retry n of 3" while a hardware fault is retried,
  "FAULT: restart" when retries run out. Warnings (SD not saved, stray light, ...)
  appear in yellow under results. Calibration prompts, redo notes, saturation and
  SD write failures are on the screen too. Each screen is echoed over USB as `#OLEDn` lines.
- **SD card logging** (`storage/sd_log.c`, FatFs R0.16 in `lib/fatfs`):
  - `LOG.CSV`: every blank, sample and error row, same columns as the `LOG` command.
    Blank rows carry the id of the last flash row before them.
  - `CALnnnn.CSV`: one new file per calibration run, same header and rows as
    `calib_logger` saves from USB, flushed after every insertion. A run works
    without the laptop now; with the laptop you get both copies.
  - No card / unformatted / write failure: shown on the screen, measuring carries on,
    the flash log still keeps sample and error rows. A card put in later is picked
    up at the next write.
- `HWTEST` shows the colour bars, runs the full SD check and prints the CD pin level.
- Boot: the screen test shows at once; the 10 s wait for the Serial Monitor can be
  skipped with either button.
- Tests: `step4_oled` = colour screen test, `step7_sd` = SD card on SPI1 (new pins),
  `step8_final_check` = screen + SD on SPI1, no RGB.

### Card-detect pin
`SD_CD_CARD_IN_LEVEL` in `config.h` (default 0 = low with a card in) is only used
to word the "no card" message. Run `HWTEST` with and without a card and check
`sd_cd` in the JSON; flip it to 1 if it reads the other way round.

### Format the card
FAT32 (cards up to 32 GB format as FAT32 on Windows; exFAT is not supported).

```
firmware/                 Pico SDK project (VS Code Raspberry Pi Pico extension)
  juice_spectro.uf2       ready-built: drag onto the Pico (BOOTSEL)
  src/cal_plan.h          WHAT the calibration run measures (samples, dilutions)
  src/config.h            every pin, setting, threshold (CAL_* = calibration run)
  src/states/calibrate.c  the calibration state
  src/drivers/ssd1331.c   colour OLED; spi_bus.c shared SPI1; sd_spi.c SD card
  src/storage/sd_log.c    LOG.CSV + CALnnnn.CSV on the SD card (diskio.c = FatFs glue)
  lib/fatfs/              FatFs R0.16 by ChaN (BSD-style licence, LICENSE.txt)
  tests/                  step1-step8 hardware tests (not built into the main program)
host/
  calib_logger.c          saves the run to a CSV file on the laptop
  calib_fit.c             fit for the previous model, no longer used by the firmware
docs/diagrams/            state and firmware diagrams
```

## Collecting data on the PC (blank, sample, sample, ...)
`host/collect_spectra.py` saves every Blank and Sample reading to one CSV on the
laptop and plots each spectrum. Firmware from 17 Dec 2026 on adds the raw counts
(`"dark"`, `"raw"`, 18 values each, plus `gain_code`, `atime`, `astep`) to the
`BLANK_STORED` and `RESULT` USB messages; nothing else changed.

1. Flash the new `juice_spectro.uf2`. Close the VS Code Serial Monitor.
2. Once: `pip install pyserial matplotlib`
3. `python host\collect_spectra.py COM10` (your Pico's COM port)
4. Press **Blank** (water), then **Sample** as often as you like; new blank whenever
   you change juice. You can also type `b`, `s`, `label orange 50`, `note ...`, `q`.

Files go to `calibration_data/`: `spectra_<date>_<time>.csv` (one row per reading),
`..._session.txt` (everything the Pico printed) and `..._plots/` (one PNG per reading).

CSV columns: `seq, pc_time, kind (BLANK/SAMPLE), blank_seq (the blank this sample
is compared with), rep (1, 2, 3 ... after that blank), juice, conc_pct, note`
(empty unless you typed `label`/`note`: fill them in later), `device_time_ms,
gain_code, atime, astep, warnings, dark_max, lit_max` (fractions of full scale),
`net_F1 ... net_VIS` (13 channels, lit - dark, VIS = mean of its 6 slots) and
`A_F1 ... A_VIS` (absorbance -log10(sample/blank), samples only).
Channel order is by wavelength: F1 405, F2 425, FZ 450, F3 475, F4 515, F5 550,
FY 555, FXL 600, F6 640, F7 690, F8 745, NIR 855 nm, VIS (broadband).

## State machine
`init -> update_user(READY) -> idle`, then from idle:
BLANK / SAMPLE -> get_measurement (-> analyse_data -> save_data -> update_user),
STATUS -> update_user, HWTEST in place, **CALIBRATE [n] -> calibrate -> idle**.
init, idle, get_measurement and analyse_data follow the TikZ diagrams
(names, checks and exits).

## Calibration run
1. Flash `firmware/juice_spectro.uf2`. Close the VS Code Serial Monitor.
2. Windows: compile `host\calib_logger.c`, then `calib_logger.exe COM5` (the Pico's COM port).
   macOS: `cd host && cc -o calib_logger calib_logger.c && ./calib_logger /dev/cu.usbmodem1101`
3. The logger sends `CALIBRATE` (or type `CALIBRATE` in the Serial Monitor
   to run with the SD card only). Follow the prompts on the screen or in the window.
   The screen shows the step, what to insert, and how the last step went.
   - **Sample button** (or type `NEXT`): measure the step it asks for
   - **Blank button** (or `REDO`): measure the previous step again (cuvette still in)
   - `STATUS`, `ABORT`
4. Order: water for the gain (gain then LOCKED), then for each of the 5 juices
   (cranberry, pineapple, apple, orange, blackcurrant):
   one water blank, then 100, 50, 25, 12.5 and 6.25 % (serial 1:2, 3 mL each, most concentrated first) with 3 insertions each
   (take the cuvette out and put it back each time). It ends with a water blank.
   That is 82 insertions, each taking about 4.5 s of measuring.
5. If it stops (an error, or the cable), restart from a sample with
   `calib_logger COM5 4` (= start at orange). The gain step runs again first.

After every insertion, the spectrum is printed as a text bar chart: net counts
for water, and absorbance against that series' blank for samples.

### Files written (in the folder you run the logger from)
- `calib_<date>_<time>.csv`: every row, in order
- `calib_<date>_<time>_session.txt`: everything the device printed (settings as
  `# meta` lines, prompts, spectra, warnings), each line stamped with the laptop time

### CSV columns
`seq, time_ms, kind (GAIN/BLANK/SAMPLE/BLANK_END), sample_no, sample, conc_pct,
insertion, attempt, row, reading, gain_code, gain_x, atime, astep, tint_ms,
full_scale, lamp, saturated, max_frac`, then the 18 raw channels in read-out
order: `FZ FY FXL NIR VIS1 VIS2 F2 F3 F4 F6 VIS3 VIS4 F1 F7 F8 F5 VIS5 VIS6`.

`row` is one of:

| row | meaning |
|---|---|
| DARK (reading 1-10) | lamp off, single reading |
| DARK_AVG | mean of the 10 dark readings |
| DARK_RETRY / DARK_RETRY_AVG / DARK_STRAY | dark too bright (> 5 % FS): re-read after "close the lid" |
| LIT (reading 1-10) | lamp on, single reading |
| LIT_AVG | mean of the 10 lit readings |
| NET | LIT_AVG - DARK_AVG |
| GAIN_LOCKED | the gain chosen on water, used for the rest of the run |
| REDO | the step after it was measured again; use the highest `attempt` |

For a gain trial, `attempt` is the trial number. For ML, keep insertions
separate, and hold out whole insertions (or whole dilutions) for validation.
Never hold out single readings.

## Where the code goes beyond the diagrams
- `LOG` / `ERASE_LOG` commands are kept in idle (flash log).
- The "dark <= raw" range check allows 20 counts of read noise (`RANGE_NOISE_COUNTS`).
- In the calibration run, lit < dark or saturation is **flagged, not an error**,
  because a strong juice can absorb a channel completely. Press Blank to redo.
- Blanks no longer go to the flash log (the diagram sends them straight back to idle),
  but they do go to `LOG.CSV` on the SD card.
- init mounts the storage before the sensor, so the check screen can show the SD
  card even when the sensor fails; `state_init.tex` still shows the old order, and
  the diagram PNGs were not re-rendered (only `hardware_block` was).
- Driver and storage functions keep their module prefixes (`logbook_*`), except
  `as7343_reset/check_id/configure`, `log_mount` and `sd_mount`, which use the diagram names.
- `host/calib_fit` fits the previous model from the old `LOG` CSV. The current model
  comes from the notebook.
