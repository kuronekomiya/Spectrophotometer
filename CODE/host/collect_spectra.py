#!/usr/bin/env python3
"""
collect_spectra.py - save every Blank and Sample reading from the spectrophotometer
to one CSV file on this computer, and plot each spectrum as it arrives.

    python collect_spectra.py COM10              (Windows: the Pico's COM port)
    python collect_spectra.py /dev/cu.usbmodem1101   (macOS)

Then measure as usual with the buttons on the box:
    BLANK button  (GP2)  water blank       -> one BLANK row
    SAMPLE button (GP3)  sample            -> one SAMPLE row (repeat as often as you like)
You can also type in this window and press Enter:
    b                 = Blank          s = Sample
    label orange 50   = fill the juice / conc_pct columns of the rows that follow
    label             = clear the label again
    note <text>       = a note on the rows that follow
    q                 = quit (the file is already saved after every row)

Files (in Documents/spectro_calibration_data in your home folder, or --out <folder>;
keep them out of OneDrive while measuring, and copy them there afterwards):
    spectra_<date>_<time>.csv           one row per reading (see COLUMNS below)
    spectra_<date>_<time>_session.txt   everything the Pico printed, with the PC time
    spectra_<date>_<time>_plots/        a PNG of the spectrum for every reading

Needs: pip install pyserial matplotlib
Needs firmware that sends "raw"/"dark" in its BLANK_STORED and RESULT messages
(Spectrophotometer_v4 from 17 Dec 2026 on). Close the VS Code Serial Monitor first:
only one program can use the COM port.
"""
import argparse
import csv
import datetime as dt
import json
import math
import os
import queue
import sys
import threading
import time

try:
    import serial
except ImportError:
    sys.exit("pyserial is missing: run  pip install pyserial matplotlib")
import matplotlib
import matplotlib.pyplot as plt

# ---- channels (same as firmware src/analysis/channels.h) -------------------------
# 18 values in the sensor's read-out order; VIS appears six times (mean is used).
READOUT = ["FZ", "FY", "FXL", "NIR", "VIS", "VIS", "F2", "F3", "F4", "F6", "VIS", "VIS",
           "F1", "F7", "F8", "F5", "VIS", "VIS"]
# 13 channels: name, peak wavelength (nm), position in the read-out (-1 = mean of VIS)
CHANNELS = [("F1", 405, 12), ("F2", 425, 6), ("FZ", 450, 0), ("F3", 475, 7), ("F4", 515, 8),
            ("F5", 550, 15), ("FY", 555, 1), ("FXL", 600, 2), ("F6", 640, 9), ("F7", 690, 13),
            ("F8", 745, 14), ("NIR", 855, 3), ("VIS", 550, -1)]
VIS_SLOTS = [4, 5, 10, 11, 16, 17]
NAMES = [c[0] for c in CHANNELS]
PLOT_CH = [i for i, c in enumerate(CHANNELS) if c[0] != "VIS"]   # VIS is broadband: not on the line plot
PLOT_NM = [CHANNELS[i][1] for i in PLOT_CH]

COLUMNS = (["seq", "pc_time", "kind", "blank_seq", "rep", "juice", "conc_pct", "note",
            "device_time_ms", "gain_code", "atime", "astep", "warnings", "dark_max", "lit_max"]
           + [f"net_{n}" for n in NAMES] + [f"A_{n}" for n in NAMES])


def select13(v18):
    """18 read-out values -> 13 channels (VIS = mean of its six slots)."""
    out = []
    for _, _, slot in CHANNELS:
        out.append(sum(v18[i] for i in VIS_SLOTS) / 6 if slot < 0 else v18[slot])
    return out


def absorbance(sample_net, blank_net):
    """A = -log10(sample / blank) per channel; empty where it cannot be computed."""
    out = []
    for s, b in zip(sample_net, blank_net):
        out.append(-math.log10(s / b) if b > 0 and s > 0 else "")
    return out


def fmt(v):
    return "" if v == "" or v is None else f"{v:.6g}"


class Logger:
    def __init__(self, port, out_dir, baud):
        stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
        os.makedirs(out_dir, exist_ok=True)
        base = os.path.join(out_dir, f"spectra_{stamp}")
        self.csv_path = base + ".csv"
        self.plot_dir = base + "_plots"
        os.makedirs(self.plot_dir, exist_ok=True)
        self.csv_file = open(self.csv_path, "w", newline="")
        self.csv = csv.writer(self.csv_file)
        self.csv.writerow(COLUMNS)
        self.csv_file.flush()
        self.session = open(base + "_session.txt", "w", encoding="utf-8")

        self.ser = serial.Serial(port, baud, timeout=0.05)
        self.buf = b""
        self.seq = 0
        self.blank_seq = None        # seq of the blank the samples are compared with
        self.blank_net = None
        self.rep = 0
        self.juice, self.conc, self.note = "", "", ""
        self.samples = []            # (rep, A) since the last blank, for the plot
        self.blank_plot = None

        plt.ion()
        self.fig, (self.ax_n, self.ax_a) = plt.subplots(2, 1, figsize=(8, 7), sharex=True)
        self.fig.canvas.manager.set_window_title("Spectrophotometer data logger")
        self.redraw()
        print(f"Saving to {self.csv_path}")
        print("Press BLANK on the box (water first), then SAMPLE as often as you like.")
        print("Type b / s / label <juice> <conc> / note <text> / q here and press Enter.\n")

    # ---- serial -----------------------------------------------------------------
    def send(self, text):
        self.ser.write((text + "\n").encode())
        self.log(f"> {text}")

    def log(self, line):
        # session log only: a slow cloud folder (OneDrive) must never stop the run
        try:
            self.session.write(f"{dt.datetime.now().isoformat(timespec='milliseconds')}  {line}\n")
            self.session.flush()
        except OSError:
            pass

    def poll(self):
        self.buf += self.ser.read(4096)
        while b"\n" in self.buf:
            raw, self.buf = self.buf.split(b"\n", 1)
            line = raw.decode(errors="replace").strip()
            if line:
                self.log(line)
                self.handle(line)

    def handle(self, line):
        if not line.startswith("{"):
            return                                   # '#' comments, screen echo, CSV dumps
        try:
            msg = json.loads(line)
        except json.JSONDecodeError:
            return
        ev = msg.get("event")
        if ev == "BLANK_STORED":
            self.reading("BLANK", msg)
        elif ev == "RESULT":
            self.reading("SAMPLE", msg)
        elif ev == "ERROR":
            print(f"!! {msg.get('code')}: {msg.get('message')}  (nothing saved)")
        elif ev == "STRAY_LIGHT":
            print("!! " + msg.get("message", "stray light"))
        elif ev in ("READY", "STATUS"):
            print(f"Device ready. Blank stored on device: {msg.get('has_blank')}, SD card: {msg.get('sd')}")

    # ---- one reading --------------------------------------------------------------
    def reading(self, kind, msg):
        if "raw" not in msg or "dark" not in msg:
            print("!! This firmware does not send the raw counts: flash the new juice_spectro.uf2.")
            return
        raw, dark = msg["raw"], msg["dark"]
        net = select13([r - d for r, d in zip(raw, dark)])
        self.seq += 1
        if kind == "BLANK":
            self.blank_seq, self.blank_net, self.rep = self.seq, net, 0
            self.samples, self.blank_plot = [], net
            A = [""] * len(NAMES)
        else:
            self.rep += 1
            if self.blank_net is None:
                print("!! No blank measured since the logger started: absorbance left empty. Press BLANK.")
                A = [""] * len(NAMES)
            else:
                A = absorbance(net, self.blank_net)
                self.samples.append((self.rep, A))
        # sensor full scale, as as7343_full_scale() in the firmware
        fs = min((msg.get("atime", 0) + 1) * (msg.get("astep", 0) + 1), 65535)
        row = [self.seq, dt.datetime.now().isoformat(timespec="seconds"), kind,
               self.blank_seq if self.blank_seq is not None else "", self.rep if kind == "SAMPLE" else 0,
               self.juice, self.conc, self.note, msg.get("time_ms", ""), msg.get("gain_code", ""),
               msg.get("atime", ""), msg.get("astep", ""), msg.get("warnings", ""),
               fmt(max(dark) / fs), fmt(max(raw) / fs)]
        row += [fmt(v) for v in net] + [fmt(v) for v in A]
        self.csv.writerow(row)
        try:
            self.csv_file.flush()
            os.fsync(self.csv_file.fileno())
        except OSError as e:
            print(f"!! Could not write to the disk yet ({e}); the row is kept and written with the next one.")

        label = f"#{self.seq} {kind}" + (f" {self.rep}" if kind == "SAMPLE" else "")
        if kind == "SAMPLE" and A[0] != "":
            vis = A[NAMES.index("VIS")]
            print(f"{label}: saved. A(VIS) = {vis:.3f}" if vis != "" else f"{label}: saved.")
        else:
            print(f"{label}: saved. Net counts max {max(net):.0f}, gain code {msg.get('gain_code')}")
        if max(raw) >= 0.9 * fs:
            print("   (a channel is above 90 % of full scale: close to saturation)")
        self.redraw(title=label)
        self.fig.savefig(os.path.join(self.plot_dir, f"{self.seq:04d}_{kind}.png"), dpi=90)

    # ---- plot -------------------------------------------------------------------
    def redraw(self, title="waiting for a reading"):
        an, aa = self.ax_n, self.ax_a
        an.clear(); aa.clear()
        if self.blank_plot:
            an.plot(PLOT_NM, [self.blank_plot[i] for i in PLOT_CH], "k-o", label=f"blank #{self.blank_seq}")
        cmap = matplotlib.colormaps["viridis"]
        for j, (rep, A) in enumerate(self.samples):
            ys = [A[i] if A[i] != "" else float("nan") for i in PLOT_CH]
            aa.plot(PLOT_NM, ys, "-o", ms=4, color=cmap(j / max(1, len(self.samples) - 1)) if len(self.samples) > 1
                    else "C0", label=f"sample {rep}", lw=2 if j == len(self.samples) - 1 else 1)
        an.set_ylabel("net counts (lit - dark)")
        an.set_title(f"Blank spectrum   [{title}]")
        aa.set_ylabel("absorbance A = -log10(S/B)")
        aa.set_xlabel("wavelength (nm)")
        aa.set_title("Samples since the last blank" + (f"   (label: {self.juice} {self.conc})" if self.juice else ""))
        aa.axhline(0, color="0.7", lw=0.8)
        for ax in (an, aa):
            ax.grid(alpha=0.3)
            if any(not l.get_label().startswith("_") for l in ax.lines):
                ax.legend(fontsize=8, loc="best")
        self.fig.tight_layout()
        self.fig.canvas.draw_idle()

    # ---- keyboard ---------------------------------------------------------------
    def command(self, text):
        words = text.split()
        if not words:
            return True
        w = words[0].lower()
        if w in ("q", "quit", "exit"):
            return False
        if w == "b":
            self.send("BLANK")
        elif w == "s":
            self.send("SAMPLE")
        elif w == "label":
            self.juice = words[1] if len(words) > 1 else ""
            self.conc = words[2] if len(words) > 2 else ""
            print(f"Label for the next rows: juice='{self.juice}' conc_pct='{self.conc}'")
        elif w == "note":
            self.note = text[len(words[0]):].strip().replace(",", ";")
            print(f"Note for the next rows: '{self.note}'")
        else:
            self.send(text)                          # anything else goes to the Pico (STATUS, HWTEST, ...)
        return True

    def close(self):
        for f in (self.csv_file, self.session):
            try:
                f.close()
            except OSError:
                pass
        self.ser.close()
        print(f"\n{self.seq} readings saved in {self.csv_path}")


def main():
    ap = argparse.ArgumentParser(description="Save spectrophotometer readings to CSV and plot them.")
    ap.add_argument("port", help="serial port of the Pico, e.g. COM10 or /dev/cu.usbmodem1101")
    # not inside OneDrive: its cloud folder can stall file writes for many seconds (macOS)
    default_out = os.path.join(os.path.expanduser("~"), "Documents", "spectro_calibration_data")
    ap.add_argument("--out", default=default_out, help=f"folder for the files (default {default_out})")
    ap.add_argument("--baud", type=int, default=115200)
    args = ap.parse_args()

    try:
        lg = Logger(args.port, args.out, args.baud)
    except serial.SerialException as e:
        sys.exit(f"Cannot open {args.port}: {e}\nIs the Serial Monitor (or another program) still using it?")

    keys = queue.Queue()
    threading.Thread(target=lambda: [keys.put(l) for l in iter(sys.stdin.readline, "")] + [keys.put("q")],
                     daemon=True).start()
    time.sleep(0.3)
    lg.send("STATUS")
    try:
        running = True
        while running:
            lg.poll()
            while not keys.empty() and running:
                running = lg.command(keys.get().strip())
            if plt.fignum_exists(lg.fig.number):
                plt.pause(0.05)
            else:
                time.sleep(0.05)                    # plot window closed: keep logging
    except KeyboardInterrupt:
        pass
    except serial.SerialException as e:
        print(f"\n!! Lost the serial port: {e}")
    finally:
        lg.close()


if __name__ == "__main__":
    main()
