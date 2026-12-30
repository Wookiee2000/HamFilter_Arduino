# Part of HamFilter. Copyright (C) 2026 Tristan Clark. GPL v3 or later (see LICENSE).
"""Plot response.csv (written by test_dsp) to docs/response.png."""
import csv, os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

here = os.path.dirname(os.path.abspath(__file__))
rows = list(csv.DictReader(open(os.path.join(here, "response.csv"))))
f = [float(r["f"]) for r in rows]
labels = {"SSB": "SSB 300-2700 Hz", "CW200": "CW 700 Hz / 200 Hz", "CW100": "CW 700 Hz / 100 Hz",
          "AM": "AM 200-3600 Hz", "NOTCH": "NOTCH (1 kHz notch)", "LPF_res": "Resonant LPF"}
fig, ax = plt.subplots(figsize=(10, 5.5))
for key, lab in labels.items():
    ax.semilogx(f, [max(float(r[key]), -80) for r in rows], label=lab)
ax.set_xlim(50, 4000); ax.set_ylim(-80, 10)
ax.set_xlabel("Frequency (Hz)"); ax.set_ylabel("Gain (dB)")
ax.set_title("HamFilter measured fixed-point response (8 kHz sample rate, pots centred)")
ax.grid(True, which="both", alpha=0.3); ax.legend(loc="lower center", ncol=3, fontsize=9)
os.makedirs(os.path.join(here, "..", "docs"), exist_ok=True)
fig.tight_layout(); fig.savefig(os.path.join(here, "..", "docs", "response.png"), dpi=110)
print("wrote docs/response.png")
