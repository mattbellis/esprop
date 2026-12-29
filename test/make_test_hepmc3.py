#!/usr/bin/env python3
"""Write a tiny NuHepMC-style HepMC3 ASCII file (status 4 beam nu, 11 target, 1 final state)."""
import math, sys
import pyhepmc as hp

out = sys.argv[1] if len(sys.argv) > 1 else "toy_nuhepmc.hepmc3"
with hp.open(out, "w") as f:
    for i in range(20):
        ev = hp.GenEvent(hp.Units.GEV, hp.Units.MM)
        ev.event_number = i
        Ev = 2000.0 + 100 * i
        nu = hp.GenParticle((0, 0, Ev, Ev), 14, 4)
        tgt = hp.GenParticle((0, 0, 0, 22 * 0.9315), 1000110220, 11)
        v = hp.GenVertex((0.0, 0.0, 1000.0 * i, 0.0))  # mm; vertex moves 1 m per event
        v.add_particle_in(nu); v.add_particle_in(tgt)
        def fs(pdg, E, m, th):
            p = math.sqrt(E * E - m * m)
            return hp.GenParticle((p * math.sin(th), 0, p * math.cos(th), E), pdg, 1)
        for p in (fs(13, 0.6 * Ev, 0.10566, 0.001), fs(411, 0.25 * Ev, 1.8697, 0.002),
                  fs(-211, 0.1 * Ev, 0.13957, 0.01), fs(2112, 1.5, 0.93957, 0.5)):
            v.add_particle_out(p)
        ev.add_vertex(v)
        f.write(ev)
print("wrote", out)
