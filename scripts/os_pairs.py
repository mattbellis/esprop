#!/usr/bin/env python3
"""Opposite-sign muon pairs from esprop output.

For every sampled muon, find where its straight-line distance from the event
vertex first reaches D (for several D), and its kinetic energy and position
there. An event "has an OS pair at D" if at least one mu+ and one mu- both
reach D with KE >= --emin. For each such pair we also record the separation
of the two muons at D (CMS needs both inside ~ a 15 m wide volume).

    python os_pairs.py out.root [more.root ...] --dist 10 30 100 300 1000 --emin 3
    python os_pairs.py out.root --pairs-csv pairs.csv
"""
from __future__ import annotations

import argparse

import numpy as np
import pandas as pd

import esprop_io as epio


def crossings(samples: pd.DataFrame, events: pd.DataFrame, dists) -> pd.DataFrame:
    """One row per (muon track, D) the muon reaches: KE and position at first |x - vtx| >= D."""
    vtx = events.set_index(["file", "event"])[["vx_m", "vy_m", "vz_m"]]
    mu = samples[np.abs(samples.pdg) == 13].sort_values(["file", "event", "trackID", "s_m"])
    rows = []
    for (f, ev, tid), g in mu.groupby(["file", "event", "trackID"], sort=False):
        v = vtx.loc[(f, ev)].to_numpy()
        x = g[["x_m", "y_m", "z_m"]].to_numpy()
        r = np.linalg.norm(x - v, axis=1)
        ke = g.KE_GeV.to_numpy()
        for D in dists:
            i = np.argmax(r >= D)
            if r[i] < D:
                continue  # never got that far
            if i == 0:
                w = 0.0
            else:  # interpolate between samples i-1 and i
                w = (D - r[i - 1]) / max(r[i] - r[i - 1], 1e-12)
            j = max(i - 1, 0)
            xi = x[j] + w * (x[i] - x[j])
            rows.append((f, ev, tid, int(g.pdg.iloc[0]), D, ke[j] + w * (ke[i] - ke[j]), *xi))
    return pd.DataFrame(rows, columns=["file", "event", "trackID", "pdg", "D_m", "KE_GeV",
                                       "x_m", "y_m", "z_m"])


def os_pairs(cr: pd.DataFrame, emin: float) -> pd.DataFrame:
    """All mu+ mu- combinations per (file, event, D) with both KE >= emin."""
    ok = cr[cr.KE_GeV >= emin]
    plus, minus = ok[ok.pdg == -13], ok[ok.pdg == 13]
    p = plus.merge(minus, on=["file", "event", "D_m"], suffixes=("_p", "_m"))
    p["sep_m"] = np.sqrt((p.x_m_p - p.x_m_m) ** 2 + (p.y_m_p - p.y_m_m) ** 2 +
                         (p.z_m_p - p.z_m_m) ** 2)
    return p


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--dist", type=float, nargs="+", default=[10, 30, 100, 300, 1000, 3000])
    ap.add_argument("--emin", type=float, default=3.0, help="KE threshold at D [GeV]")
    ap.add_argument("--maxsep", type=float, default=15.0, help="max pair separation at D [m]")
    ap.add_argument("--pairs-csv", default=None)
    a = ap.parse_args()

    events = epio.load_many(a.files, "events")
    tracks = epio.load_many(a.files, "tracks")
    samples = epio.load_many(a.files, "samples",
                             columns=["event", "trackID", "pdg", "s_m", "x_m", "y_m", "z_m",
                                      "KE_GeV"])
    n_ev = len(events)
    cr = crossings(samples, events, a.dist)
    pairs = os_pairs(cr, a.emin)

    # where do the muons in pairs come from?
    org = tracks[["file", "event", "trackID", "creatorProcess", "parentPDG", "hfAncestorPDG"]]
    for s in ("_p", "_m"):
        pairs = pairs.merge(org.rename(columns={c: c + s for c in org.columns[2:]}),
                            on=["file", "event", "trackID" + s], how="left")

    print(f"{n_ev} events, {len(cr.drop_duplicates(['file','event','trackID']))} muon tracks "
          f"reaching >= {min(a.dist):g} m;  KE threshold at D: {a.emin:g} GeV\n")
    print(f"{'D [m]':>8} {'evts w/ mu':>11} {'evts w/ OS':>11} {'OS frac':>9} "
          f"{'OS, sep<' + format(a.maxsep, 'g') + 'm':>14}")
    for D in a.dist:
        c = cr[(cr.D_m == D) & (cr.KE_GeV >= a.emin)]
        nmu = c.groupby(["file", "event"]).ngroups
        pD = pairs[pairs.D_m == D]
        nos = pD.groupby(["file", "event"]).ngroups
        nclose = pD[pD.sep_m < a.maxsep].groupby(["file", "event"]).ngroups
        print(f"{D:8g} {nmu:11d} {nos:11d} {nos / max(n_ev, 1):9.2e} {nclose:14d}")

    if len(pairs):
        print("\nOS-pair muon origins (creatorProcess / parentPDG), all D:")
        lab = lambda s: pairs["creatorProcess" + s] + "/" + pairs["parentPDG" + s].astype(str)
        print(pd.concat([lab("_p"), lab("_m")]).value_counts().head(12).to_string())
    if a.pairs_csv:
        pairs.to_csv(a.pairs_csv, index=False)
        print(f"\nwrote {len(pairs)} pairs to {a.pairs_csv}")


if __name__ == "__main__":
    main()
