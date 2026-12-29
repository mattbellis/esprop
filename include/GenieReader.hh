// GenieReader.hh -- loads GENIE final states into memory (master thread, before
// the run starts). Workers then read events by index without locking.
//
// Supported inputs
//   gst    : GENIE summary ntuple from `gntpc -f gst`. The primary lepton is in
//            fspl/El/pxl/pyl/pzl and is NOT part of the pdgf[] arrays, so it is
//            added explicitly as particle 0. Vertex (vtxx..vtxt) is in SI (m, s).
//   hepmc3 : HepMC3 ASCII, e.g. NuHepMC from a GENIE converter. Status-1
//            particles are taken; status-4 neutrino gives Enu / flavour.
#ifndef ESPROP_GENIEREADER_HH
#define ESPROP_GENIEREADER_HH

#include "globals.hh"

#include <vector>

struct PrimaryRec {
  int pdg = 0;
  double px = 0, py = 0, pz = 0, E = 0;  // GeV
};

struct GenieEvent {
  long entry = -1;
  int neuPDG = 0;
  double Enu = 0;  // GeV
  int cc = -1;     // -1 = unknown
  int charm = -1;
  double vx = 0, vy = 0, vz = 0, vt = 0;  // Geant4 units (mm, ns)
  std::vector<PrimaryRec> parts;
};

class GenieReader {
 public:
  static GenieReader& Get();
  void Load(const G4String& file, const G4String& format, const G4String& tree, long first,
            long n);
  size_t Size() const { return fEvents.size(); }
  const GenieEvent& At(size_t i) const { return fEvents.at(i); }

 private:
  GenieReader() = default;
  void LoadGst(const G4String& file, const G4String& tree, long first, long n);
  void LoadHepMC3(const G4String& file, long first, long n);
  std::vector<GenieEvent> fEvents;
};

#endif
