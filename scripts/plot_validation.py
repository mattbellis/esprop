#!/usr/bin/env python3
"""Muon-range validation for esprop output: works on real GENIE files and on
single-energy test files alike.

Takes the primary muons (GENIE final-state mu+/mu-), bins them by their initial
kinetic energy, and compares the mean Geant4 path length in each bin with the
PDG CSDA range evaluated at each muon's own energy.

    python plot_validation.py out.root [more.root ...] -o validation.png [--bins 15]

Left : E(s) for a few muons from three energy ranges.
Right: <range>/<CSDA range> per energy bin (expect ~1 below a few hundred GeV,
       falling to ~0.9 at 10 TeV: range straggling from radiative losses).
"""
from __future__ import annotations

import argparse

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd
import uproot

import esprop_io as epio

# PDG muE_standard_rock: kinetic energy T [GeV] -> CSDA range [g/cm^2]
_T = np.array([1.0, 1.4, 2, 3, 4, 8, 10, 14, 20, 30, 40, 80, 100, 140, 200, 300, 400, 800,
               1e3, 1.4e3, 2e3, 3e3, 4e3, 8e3, 1e4, 1.4e4, 2e4, 3e4, 4e4, 8e4, 1e5])
_R = np.array([5.534e2, 7.712e2, 1.088e3, 1.599e3, 2.095e3, 3.998e3, 4.920e3, 6.724e3,
               9.360e3, 1.362e4, 1.776e4, 3.343e4, 4.084e4, 5.495e4, 7.459e4, 1.040e5,
               1.302e5, 2.129e5, 2.453e5, 2.990e5, 3.616e5, 4.384e5, 4.957e5, 6.400e5,
               6.877e5, 7.603e5, 8.379e5, 9.264e5, 9.894e5, 1.141e6, 1.189e6])

COLORS = ["#2a78d6", "#eb6834", "#1baf7a"]
INK, MUTED, GRID = "#0b0b0b", "#52514e", "#c3c2b7"


def csda_m(ke_gev, rho_gcm3):
    """PDG CSDA range in metres (log-log interpolation; valid 1 GeV - 100 TeV)."""
    return np.exp(np.interp(np.log(ke_gev), np.log(_T), np.log(_R))) / rho_gcm3 / 100.0


def load_samples_for(paths, keys):
    """Read only the sample rows of the requested (file, event, trackID) tracks."""
    out = []
    for i, p in enumerate(paths):
        want = keys[keys.file == i]
        k = want.event.to_numpy(np.int64) * 10_000_000 + want.trackID.to_numpy(np.int64)
        for chunk in uproot.iterate(f"{p}:samples", ["event", "trackID", "s_m", "KE_GeV"],
                                    step_size="200 MB", library="np"):
            ck = chunk["event"].astype(np.int64) * 10_000_000 + chunk["trackID"]
            m = np.isin(ck, k)
            if m.any():
                df = pd.DataFrame({c: v[m] for c, v in chunk.items()})
                df.insert(0, "file", i)
                out.append(df)
    return pd.concat(out, ignore_index=True) if out else pd.DataFrame()


def fmt_e(gev):
    return f"{gev:.3g} GeV" if gev < 1000 else f"{gev / 1000:.3g} TeV"


def style(ax):
    for sp in ("top", "right"):
        ax.spines[sp].set_visible(False)
    ax.tick_params(colors=MUTED)
    ax.grid(alpha=0.25, lw=0.6)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("-o", "--out", default="validation.png")
    ap.add_argument("--bins", type=int, default=15, help="log-spaced energy bins")
    ap.add_argument("--per-group", type=int, default=10, help="E(s) curves per energy group")
    a = ap.parse_args()

    rho = epio.config(a.files[0]).get("density_gcm3", 2.65)
    if not rho or rho <= 0:
        rho = 2.65
    t = epio.load_many(a.files, "tracks",
                       columns=["event", "trackID", "parentID", "pdg", "KE0_GeV",
                                "trackLength_m", "escaped"])
    mu = t[(t.parentID == 0) & (np.abs(t.pdg) == 13) & (t.escaped == 0)].copy()
    n_all = len(mu)
    mu = mu[(mu.KE0_GeV >= _T[0]) & (mu.KE0_GeV <= _T[-1])]
    if len(mu) == 0:
        raise SystemExit(f"No primary muons with 1 GeV <= KE0 <= 100 TeV in {a.files} "
                         f"({n_all} primary muons in total). NC-only sample?")
    mu["csda_m"] = csda_m(mu.KE0_GeV.to_numpy(), rho)

    # ---- binned comparison -------------------------------------------------
    lo, hi = mu.KE0_GeV.min(), mu.KE0_GeV.max()
    edges = np.geomspace(lo, hi * (1 + 1e-9), a.bins + 1) if hi / lo > 1.01 else \
        np.array([lo * 0.999, hi * 1.001])
    mu["bin"] = np.digitize(mu.KE0_GeV, edges) - 1
    rows = []
    for b, g in mu.groupby("bin"):
        if len(g) < 5:
            continue
        L, C = g.trackLength_m.to_numpy(), g.csda_m.to_numpy()
        ratio = L.mean() / C.mean()
        err = ratio * np.hypot(L.std(ddof=1) / np.sqrt(len(L)) / L.mean(), 0)
        rows.append((np.exp(np.log(g.KE0_GeV).mean()), len(g), L.mean(), C.mean(), ratio, err))
    tab = pd.DataFrame(rows, columns=["KE0_GeV", "n", "mean_range_m", "mean_csda_m", "ratio",
                                      "err"])
    print(f"density {rho:g} g/cm3; {len(mu)} primary muons used ({n_all} total)\n")
    print(tab.to_string(index=False, float_format=lambda x: f"{x:.4g}"))

    # ---- E(s) examples: lowest / middle / highest third in log energy -----
    q = np.quantile(np.log(mu.KE0_GeV), [0, 1 / 3, 2 / 3, 1])
    groups = []
    rng = np.random.default_rng(1)
    for k in range(3):
        g = mu[(np.log(mu.KE0_GeV) >= q[k]) & (np.log(mu.KE0_GeV) <= q[k + 1])]
        g = g.iloc[rng.permutation(len(g))[: a.per_group]]
        groups.append(g)
    pick = pd.concat(groups)
    samp = load_samples_for(a.files, pick[["file", "event", "trackID"]])

    fig, (a1, a2) = plt.subplots(1, 2, figsize=(11, 4.2),
                                 gridspec_kw={"width_ratios": [1.4, 1]})
    style(a1)
    style(a2)
    for g, c in zip(groups, COLORS):
        if len(g) == 0:
            continue
        for _, r in g.iterrows():
            s = samp[(samp.file == r.file) & (samp.event == r.event) &
                     (samp.trackID == r.trackID)].sort_values("s_m")
            a1.plot(s.s_m / 1000, s.KE_GeV, color=c, lw=1.1, alpha=0.75)
        a1.plot([], [], color=c, lw=2,
                label=f"KE0 {fmt_e(g.KE0_GeV.min())} \u2013 {fmt_e(g.KE0_GeV.max())}")
    a1.set_yscale("log")
    a1.set_ylim(max(0.1, mu.KE0_GeV.min() / 50), mu.KE0_GeV.max() * 2)
    a1.set_xlabel("path length s [km]", color=INK)
    a1.set_ylabel("muon kinetic energy [GeV]", color=INK)
    a1.set_title("E(s) of primary muons in rock", color=INK, loc="left")
    a1.legend(frameon=False, fontsize=9)

    a2.axhline(1.0, color=GRID, lw=1.5, label="PDG CSDA")
    a2.errorbar(tab.KE0_GeV, tab.ratio, yerr=tab.err, fmt="o-", ms=5, lw=1.5,
                color=COLORS[0], ecolor=INK, elinewidth=1, capsize=2,
                label="Geant4 mean range (± s.e.)")
    a2.set_xscale("log")
    a2.xaxis.set_minor_formatter(plt.NullFormatter())
    a2.xaxis.set_major_formatter(plt.FuncFormatter(lambda v, _: fmt_e(v)))
    a2.set_ylim(min(0.75, tab.ratio.min() - 0.05), max(1.1, tab.ratio.max() + 0.05))
    a2.set_xlabel("initial muon kinetic energy [GeV]", color=INK)
    a2.set_ylabel("<range> / <CSDA range>", color=INK)
    a2.set_title(f"range vs PDG ({len(mu)} muons)", color=INK, loc="left")
    a2.legend(frameon=False, fontsize=9, loc="lower left")

    fig.tight_layout()
    fig.savefig(a.out, dpi=150)
    print("\nwrote", a.out)


if __name__ == "__main__":
    main()
