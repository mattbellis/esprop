# esprop: GENIE final states through kilometres of rock with Geant4

`esprop` reads GENIE neutrino-interaction events. Each event's final state is
propagated through a sphere of rock (default PDG standard rock, radius 15 km).
The output records every muon's path, its kinetic energy on a fixed path-length
grid, where and how each track ended, and the full ancestry: which GENIE
particle it came from, the parent PDG, and whether a charm/bottom hadron or τ
is upstream. This is the input you need to count opposite-sign (OS) dimuons
from rock-neutrino interactions.

## Build

Requirements: Geant4 ≥ 11.0, ROOT (to read `gst`), and optionally HepMC3 (for
NuHepMC input) and Pythia8. **Pythia8 is strongly recommended**; see "Charm
decays" below. On lxplus/CMSSW all four are available from LCG views.

```bash
# 1. edit the four *_PREFIX lines at the top of setup_env.sh, then:
source setup_env.sh  # prints a checklist; re-source after every edit until all OK
# 2. build
mkdir build && cd build
cmake ..            # prints C++ standard, and whether HepMC3 / Pythia8 were found
make -j
```

Source `setup_env.sh` in every new shell before running `esprop` as well. It
also sets the Geant4 data paths and `PYTHIA8DATA`, which are needed at run time.

Troubleshooting:
- After changing paths, delete `build/` (CMake caches what it found).
- If CMake still can't find a package, pass it directly:
  `cmake .. -DGeant4_DIR=<dir with Geant4Config.cmake> -DROOT_DIR=... -DHepMC3_DIR=...`
- **Mixed installs** (e.g. Geant4 from source, ROOT from conda) can pull in
  conflicting system libraries. If you see "found unsuitable version" for
  EXPAT/XercesC, point CMake at the matching ones with
  `-DEXPAT_INCLUDE_DIR=... -DEXPAT_LIBRARY=...`, and build with the compiler
  the packages were built with (`-DCMAKE_CXX_COMPILER=...`).

Tested here with Geant4 11.4.3, ROOT, HepMC3 and Pythia8 8.312 (conda-forge).
If Pythia8 isn't found automatically, put `pythia8-config` on `PATH`. If its XML
data isn't at the compiled-in location, set `PYTHIA8DATA=$(pythia8-config --xmldoc)`.

## Run

```bash
# GENIE native output -> summary ntuple first:
gntpc -i events.ghep.root -f gst -o events.gst.root

./esprop -i events.gst.root -o out.root -t 8                # all events, 8 threads
./esprop -i events.gst.root -n 1000 -s 5000 -o part3.root    # entries 5000-5999
./esprop -i events.hepmc3 -f hepmc3 -o out.root              # NuHepMC / HepMC3 ASCII
./esprop -i events.gst.root --pre example_pre.mac --post example_post.mac
```

Options: `-p PHYSLIST` (default `FTFP_BERT`), `--seed S`, `--tree NAME`
(default `gst`), `--no-mumu`, `--no-gmumu`, `--no-pythia8`. Each Geant4 event is
one GENIE entry (event ID *i* → entry `first + i`), so splitting a file across
jobs with `-s`/`-n` is safe. All settings are listed in the two example macros.

**Input notes**
- `gst`: GENIE stores the primary lepton separately (`fspl`, `El`, `pxl` …),
  not in `pdgf[]`. esprop adds it as particle 0, so `primaryIndex == 0` is the
  CC muon.
- Neutrinos (outgoing ν in NC) and nuclei / GENIE pseudo-particles
  (PDG ≥ 10⁹, e.g. the remnant) are not injected. They still appear in the
  `primaries` table with `injected = 0`.
- By default every vertex is placed at the origin. Single-target `gevgen`
  output has vertex 0 anyway. `/es/input/vertexFromFile true` uses the GENIE
  vertex (SI units in `gst`; the event's length unit in HepMC3).

## Output (`out.root`; units m, ns, GeV)

| ntuple | one row per | key columns |
|---|---|---|
| `config` | run | every setting + Geant4 version (footer metadata for parquet) |
| `events` | GENIE event | `genieEntry`, `neuPDG`, `Enu_GeV`, `cc`, `charm`, vertex, `nMuPlus`, `nMuMinus` |
| `primaries` | GENIE final-state particle | `pdg`, 4-momentum, `injected` |
| `tracks` | recorded track | `pdg`, `parentPDG`, `hfAncestorPDG`, `primaryIndex`, `creatorProcess`, `endProcess`, start/end position, `KE0`, `KE1`, `trackLength_m`, `dispVertex_m`, `escaped` |
| `samples` | grid point | `event`, `trackID`, `s_m`, `x,y,z`, `KE_GeV`, `flag` (0 = grid, 1 = end point) |

**Which tracks are recorded:** all muons born above `muonMinKE` (0.5 GeV),
all GENIE primaries, all τ, and all charm/bottom hadrons (including J/ψ). With
`/es/record/allAboveKE X` you can add any particle above X.

**Which tracks are sampled:** E(s) is written for muons only by default
(`/es/record/sampleAllRecorded` adds the rest). One row is written every
`sampleStep` (default 1 m; 1 cm works but makes ~5×10⁵ rows per TeV muon),
plus an end row.

`KE1_GeV` is the energy entering the final step. For a track that ends in an
interaction, Geant4 reports post-step KE = 0; that raw value is kept as
`KE1post_GeV`. `endProcess` is e.g. `muMinusCaptureAtRest`, `Decay`,
`D+Inelastic`, or `OutOfWorld`.

**How the E(s) sampling works.** Grid points are interpolated linearly between
the pre- and post-step points. Steps are capped at `sampleStep` (G4StepLimiter),
so a stochastic loss at the end of a step is smeared over at most one grid cell.

## Physics configuration and why

| Setting | Why it matters for OS dimuons |
|---|---|
| `FTFP_BERT` + `G4EmExtraPhysics` with **MuonToMuons**, **GammaToMuons**, **PositronToMuons** turned ON | μN → μ μ⁺μ⁻ N (trident) and γN → μ⁺μ⁻N (Bethe–Heitler) are direct OS-pair sources. Stock Geant4 lists turn them all off. |
| Muon-nuclear ON | Hadronic showers along the track feed π/K → μ |
| EM tables and hadronic models raised to 1 PeV | The defaults stop at 100 TeV |
| **Pythia8 external decayer** for every c/b hadron and quarkonium | see below |
| Standard rock with I = 136.4 eV | Matches the PDG muon tables exactly |

### Charm decays

Geant4's built-in decay tables for D⁺, D⁰, D_s, Λ_c⁺, J/ψ … are **single-channel
placeholders**. For example, D⁺ → K⁻π⁺π⁺ has BR = 1, so stock Geant4 has no
semileptonic charm decays at all. GENIE's default config does not decay charm
hadrons or τ either (the manual, §C.3, leaves it to the detector simulation).
The result is that those muons would simply be missing.

esprop removes those tables and gives `G4Decay` a Pythia8 external decayer.
**Geant4 still decides when and where** each hadron decays, so decay competes
correctly with hadronic interaction in rock. At 10 TeV a D⁺ has γcτ ≈ 1.7 m
against λ_int ≈ 38 cm, so most interact instead of decaying. Pythia8 only
supplies the decay products, and it may further decay only states with
cτ₀ < 1 µm (ρ, K*, η, π⁰, D*). Anything with a real flight path (π, K, K⁰_S,
Λ, a D from a B, τ) goes back to Geant4. τ decays use Geant4's own (correct)
tables.

Keep GENIE's default (charm undecayed). If your GENIE config sets
`DecayParticleWithCode=411` etc. to true, the D flight path and the
decay-vs-interaction competition are lost.

## Validation (done in development; rerun with `test/` + `scripts/`)

**Muon range in standard rock**: 200 μ⁻ at each energy, compared with the PDG
CSDA ranges (`muE_standard_rock`).

| E | Geant4 mean range | PDG CSDA | ratio |
|---|---|---|---|
| 1 TeV | 0.87 km | 0.93 km | 0.94 |
| 10 TeV | 2.34 km | 2.60 km | 0.90 |
| 100 TeV | 3.89 km | 4.49 km | 0.87 |

The ratio falls with energy as expected from range straggling (CSDA ignores
fluctuations). No 100 TeV muon went beyond 6 km.

**Direct muons per decay** (2000 hadrons at 20 GeV, Pythia8 decayer):

| | esprop | PDG |
|---|---|---|
| D⁺ → μ⁺X | 15.8 ± 0.9 % | 17.6 % |
| D⁰ → μ⁺X | 7.4 % | 6.8 % |
| J/ψ → μμ | 7.1 ± 0.6 % | 6.0 % |

Muon charges come out correctly (D⁺ → μ⁺). Without Pythia8 every one of these is 0.

**Speed** for one 100 TeV muon:

| e/γ/hadron kill threshold | time per muon |
|---|---|
| 0.1 GeV | 26 s |
| 1 GeV (default) | 5 s |
| 10 GeV | 1 s |

Everything below the threshold is never tracked. That is safe for muons that
must travel more than ~10 m and arrive with a few GeV. If you need muons born
within a few metres of the cavern, lower the threshold.

## Analysis helpers (`scripts/`, need `uproot pandas pyarrow`)

```bash
python scripts/esprop_io.py out.root parquet_dir/         # parquet + b"earthshine" footer
python scripts/os_pairs.py out*.root --dist 10 100 1000 --emin 3 --pairs-csv pairs.csv
python scripts/plot_validation.py mu_val.root validation.png
```

`os_pairs.py` finds, for each muon, the first point at straight-line distance
D from the vertex, and its KE there. It then counts events with a μ⁺ and a μ⁻
both above `--emin` at D, gives their separation, and tabulates where the pair
muons came from (`primary`, `muToMuonPairProd`, `GammaToMuPair`, `Decay/411`, …).

Test inputs: `test/make_test_gst.py {muons,single,charm}` writes `gst`-format
trees; `test/make_test_hepmc3.py` writes a toy NuHepMC file.

## Known limitations / next steps
- The geometry is homogeneous rock with no cavern or detector. Acceptance is
  applied offline from the sample positions; a CMS cavern volume could be added
  later.
- The track/sample tables are written per thread and merged row-wise, so row
  order is not event order. Sort by `(event, trackID, s_m)`.
- The E(s) grid uses each track's own path length. The straight-line distance
  from the vertex is in `dispVertex_m` (end point) and derivable per sample.
