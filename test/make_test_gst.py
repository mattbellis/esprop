#!/usr/bin/env python3
"""Write small gst-format trees (same branches/types as `gntpc -f gst`) for testing esprop.

  make_test_gst.py muons  out.root --energies 1000 10000 100000 --n 200
      single mu- per event along +z (nf = 0): range validation vs PDG tables
  make_test_gst.py single out.root --pdg 411 --energies 20 --n 2000
      one hadron (in the pdgf[] array, with a 1 GeV nu_mu NC-like lepton slot) per event
  make_test_gst.py charm  out.root --n 50
      toy nu_mu CC charm events: mu- + D+ (Ex) + pi+ + p, to exercise D -> mu decays
"""
import argparse
import math
import random
from array import array

import ROOT

NPMAX = 250


def make_tree(path, events):
    f = ROOT.TFile(path, "RECREATE")
    t = ROOT.TTree("gst", "GENIE summary event tree (test)")
    b = {}
    for name, typ in [("iev", "i"), ("neu", "i"), ("fspl", "i"), ("nf", "i")]:
        b[name] = array(typ, [0])
        t.Branch(name, b[name], f"{name}/I")
    for name in ["Ev", "El", "pxl", "pyl", "pzl", "vtxx", "vtxy", "vtxz", "vtxt"]:
        b[name] = array("d", [0.0])
        t.Branch(name, b[name], f"{name}/D")
    for name in ["cc", "charm"]:
        b[name] = array("b", [0])
        t.Branch(name, b[name], f"{name}/O")
    b["pdgf"] = array("i", [0] * NPMAX)
    t.Branch("pdgf", b["pdgf"], "pdgf[nf]/I")
    for name in ["Ef", "pxf", "pyf", "pzf"]:
        b[name] = array("d", [0.0] * NPMAX)
        t.Branch(name, b[name], f"{name}[nf]/D")

    for i, ev in enumerate(events):
        b["iev"][0] = i
        b["neu"][0] = ev["neu"]
        b["Ev"][0] = ev["Ev"]
        b["cc"][0] = 1
        b["charm"][0] = ev.get("charm", 0)
        pdg, E, px, py, pz = ev["lepton"]
        b["fspl"][0], b["El"][0], b["pxl"][0], b["pyl"][0], b["pzl"][0] = pdg, E, px, py, pz
        for k in ("vtxx", "vtxy", "vtxz", "vtxt"):
            b[k][0] = 0.0
        b["nf"][0] = len(ev["had"])
        for k, (pdg, E, px, py, pz) in enumerate(ev["had"]):
            b["pdgf"][k], b["Ef"][k], b["pxf"][k], b["pyf"][k], b["pzf"][k] = pdg, E, px, py, pz
        t.Fill()
    t.Write()
    f.Close()


def along_z(pdg, E, mass, theta=0.0, phi=0.0):
    p = math.sqrt(max(E * E - mass * mass, 0.0))
    return (pdg, E, p * math.sin(theta) * math.cos(phi), p * math.sin(theta) * math.sin(phi),
            p * math.cos(theta))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["muons", "single", "charm"])
    ap.add_argument("out")
    ap.add_argument("--energies", type=float, nargs="+", default=[1000.0, 10000.0, 100000.0])
    ap.add_argument("--n", type=int, default=100)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--pdg", type=int, default=13)
    a = ap.parse_args()
    random.seed(a.seed)
    mmu = 0.1056584
    events = []
    if a.mode == "muons":
        for E in a.energies:
            for _ in range(a.n):
                events.append({"neu": 14, "Ev": E, "lepton": along_z(13, E, mmu), "had": []})
    elif a.mode == "single":
        mass = ROOT.TDatabasePDG.Instance().GetParticle(a.pdg).Mass()
        for E in a.energies:
            for _ in range(a.n):
                events.append({"neu": 14, "Ev": E, "lepton": along_z(14, 1.0, 0.0),
                               "had": [along_z(a.pdg, E, mass)]})
    else:
        for _ in range(a.n):
            Ev = 10 ** random.uniform(3, 4)  # 1-10 TeV
            y = random.uniform(0.2, 0.8)
            ph = random.uniform(0, 2 * math.pi)
            had = [
                along_z(411, 0.6 * y * Ev, 1.86966, 1e-3, ph),
                along_z(211, 0.3 * y * Ev, 0.13957, 2e-3, ph + 0.5),
                along_z(2212, 1.2, 0.938272, 0.3, ph + 1.0),
            ]
            events.append({"neu": 14, "Ev": Ev, "charm": 1,
                           "lepton": along_z(13, (1 - y) * Ev, mmu, 1e-3, ph + math.pi),
                           "had": had})
    make_tree(a.out, events)
    print(f"wrote {len(events)} events to {a.out}")


if __name__ == "__main__":
    main()
