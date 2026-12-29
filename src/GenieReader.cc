#include "GenieReader.hh"

#include "G4Exception.hh"
#include "G4PhysicalConstants.hh"
#include "G4SystemOfUnits.hh"

#include "TFile.h"
#include "TTree.h"

#ifdef ES_WITH_HEPMC3
#include "HepMC3/GenEvent.h"
#include "HepMC3/GenParticle.h"
#include "HepMC3/GenVertex.h"
#include "HepMC3/ReaderFactory.h"
#endif

#include <algorithm>
#include <cmath>
#include <memory>

GenieReader& GenieReader::Get() {
  static GenieReader instance;
  return instance;
}

void GenieReader::Load(const G4String& file, const G4String& format, const G4String& tree,
                       long first, long n) {
  fEvents.clear();
  if (format == "gst") LoadGst(file, tree, first, n);
  else if (format == "hepmc3") LoadHepMC3(file, first, n);
  else
    G4Exception("GenieReader::Load", "ES001", FatalException,
                ("Unknown input format '" + format + "' (use gst or hepmc3)").c_str());
  G4cout << "GenieReader: loaded " << fEvents.size() << " events from " << file << G4endl;
}

// --------------------------------------------------------------------------
void GenieReader::LoadGst(const G4String& file, const G4String& treeName, long first, long n) {
  std::unique_ptr<TFile> f(TFile::Open(file.c_str(), "READ"));
  if (!f || f->IsZombie())
    G4Exception("GenieReader::LoadGst", "ES002", FatalException, ("Cannot open " + file).c_str());
  auto* t = dynamic_cast<TTree*>(f->Get(treeName.c_str()));
  if (!t)
    G4Exception("GenieReader::LoadGst", "ES003", FatalException,
                ("No TTree '" + treeName + "' in " + file).c_str());

  const long nTot = t->GetEntries();
  const int nfMax = std::max(1, (int)t->GetMaximum("nf")) + 1;

  int neu = 0, fspl = 0, nf = 0;
  double Ev = 0, El = 0, pxl = 0, pyl = 0, pzl = 0, vtx[4] = {0, 0, 0, 0};
  Bool_t cc = false, charm = false;
  std::vector<int> pdgf(nfMax);
  std::vector<double> Ef(nfMax), pxf(nfMax), pyf(nfMax), pzf(nfMax);

  t->SetBranchStatus("*", false);
  auto bind = [&](const char* name, void* addr, bool required = true) {
    if (!t->GetBranch(name)) {
      if (required)
        G4Exception("GenieReader::LoadGst", "ES004", FatalException,
                    (G4String("gst tree is missing branch ") + name).c_str());
      return false;
    }
    t->SetBranchStatus(name, true);
    t->SetBranchAddress(name, addr);
    return true;
  };
  bind("neu", &neu);
  bind("Ev", &Ev);
  bind("fspl", &fspl);
  bind("El", &El);
  bind("pxl", &pxl);
  bind("pyl", &pyl);
  bind("pzl", &pzl);
  bind("nf", &nf);
  bind("pdgf", pdgf.data());
  bind("Ef", Ef.data());
  bind("pxf", pxf.data());
  bind("pyf", pyf.data());
  bind("pzf", pzf.data());
  const bool hasVtx = bind("vtxx", &vtx[0], false) & bind("vtxy", &vtx[1], false) &
                      bind("vtxz", &vtx[2], false) & bind("vtxt", &vtx[3], false);
  const bool hasCC = bind("cc", &cc, false);
  const bool hasCharm = bind("charm", &charm, false);

  const long last = (n < 0) ? nTot : std::min(nTot, first + n);
  fEvents.reserve(std::max(0L, last - first));
  for (long i = first; i < last; ++i) {
    t->GetEntry(i);
    GenieEvent ev;
    ev.entry = i;
    ev.neuPDG = neu;
    ev.Enu = Ev;
    ev.cc = hasCC ? int(cc) : -1;
    ev.charm = hasCharm ? int(charm) : -1;
    if (hasVtx) {  // GENIE: SI units
      ev.vx = vtx[0] * m;
      ev.vy = vtx[1] * m;
      ev.vz = vtx[2] * m;
      ev.vt = vtx[3] * s;
    }
    ev.parts.reserve(nf + 1);
    ev.parts.push_back({fspl, pxl, pyl, pzl, El});  // primary lepton = particle 0
    for (int k = 0; k < nf; ++k) ev.parts.push_back({pdgf[k], pxf[k], pyf[k], pzf[k], Ef[k]});
    fEvents.push_back(std::move(ev));
  }
}

// --------------------------------------------------------------------------
void GenieReader::LoadHepMC3(const G4String& file, long first, long n) {
#ifndef ES_WITH_HEPMC3
  (void)file;
  (void)first;
  (void)n;
  G4Exception("GenieReader::LoadHepMC3", "ES005", FatalException,
              "esprop was built without HepMC3 support (reconfigure with HepMC3 available)");
#else
  auto reader = HepMC3::deduce_reader(file);
  if (!reader || reader->failed())
    G4Exception("GenieReader::LoadHepMC3", "ES006", FatalException,
                ("Cannot open " + file).c_str());
  long i = 0;
  HepMC3::GenEvent evt;
  while (n < 0 || i < first + n) {
    reader->read_event(evt);
    if (reader->failed()) break;
    if (i < first) {
      ++i;
      continue;
    }
    const double toGeV = (evt.momentum_unit() == HepMC3::Units::GEV) ? 1.0 : 1e-3;
    const double toMM = (evt.length_unit() == HepMC3::Units::MM) ? 1.0 : 10.0;

    GenieEvent ev;
    ev.entry = i;
    bool vtxSet = false;
    for (const auto& p : evt.particles()) {
      const int apdg = std::abs(p->pid());
      if (p->status() == 4 && (apdg == 12 || apdg == 14 || apdg == 16)) {
        ev.neuPDG = p->pid();
        ev.Enu = p->momentum().e() * toGeV;
      }
      if (p->status() != 1) continue;
      const auto& mom = p->momentum();
      ev.parts.push_back({p->pid(), mom.px() * toGeV, mom.py() * toGeV, mom.pz() * toGeV,
                          mom.e() * toGeV});
      if (!vtxSet && p->production_vertex()) {
        const auto& x = p->production_vertex()->position();
        ev.vx = x.x() * toMM * mm;
        ev.vy = x.y() * toMM * mm;
        ev.vz = x.z() * toMM * mm;
        ev.vt = x.t() * toMM * mm / c_light;  // HepMC stores c*t in length units
        vtxSet = true;
      }
    }
    fEvents.push_back(std::move(ev));
    ++i;
  }
  reader->close();
#endif
}
