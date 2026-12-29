// Config.hh -- process-wide run configuration for esprop.
//
// One instance shared by master and worker threads. It is written only in the
// master (command line + UI commands, before /run/beamOn) and read by workers.
// All quantities are stored in Geant4 internal units.
#ifndef ESPROP_CONFIG_HH
#define ESPROP_CONFIG_HH

#include "G4SystemOfUnits.hh"
#include "G4ThreeVector.hh"
#include "globals.hh"

class ConfigMessenger;

class Config {
 public:
  static Config& Get();

  // ---- input -------------------------------------------------------------
  G4String inputFile;
  G4String inputFormat = "gst";  // "gst" (gntpc -f gst) or "hepmc3" (NuHepMC)
  G4String treeName = "gst";
  long firstEntry = 0;
  long nEntries = -1;            // -1 = all
  G4bool useFileVertex = false;  // false: every interaction at the origin
  G4ThreeVector vertexOffset;    // added to the vertex either way

  // ---- geometry ----------------------------------------------------------
  G4String material = "StandardRock";  // or any G4 NIST name, e.g. G4_SILICON_DIOXIDE
  G4double density = -1.;              // <0: material default (2.65 g/cm3 for StandardRock)
  G4double rockRadius = 15. * km;      // radius of the rock sphere (= world)

  // ---- recording ---------------------------------------------------------
  G4double sampleStep = 1. * m;      // grid spacing for E(s) samples
  G4bool limitSteps = true;          // cap step length at sampleStep (see README)
  G4double muonMinKE = 0.5 * GeV;    // muons born below this are tracked but not written
  G4bool sampleAllRecorded = false;  // also write E(s) samples for non-muon recorded tracks
  G4double recordAllAboveKE = -1.;   // >0: write a track row for ANY particle above this

  // ---- stacking (speed) --------------------------------------------------
  G4double emKillKE = 1. * GeV;   // secondary e+-/gamma below this are not tracked
  G4double hadKillKE = 1. * GeV;  // other secondaries (hadrons, nuclei) below this not tracked
  G4double muonKillKE = 0.;       // secondary muons below this not tracked (0 = keep all)

  // ---- physics -----------------------------------------------------------
  G4String physicsList = "FTFP_BERT";
  G4double maxEnergy = 1. * PeV;  // upper edge of EM tables / hadronic model validity
  G4bool muonToMuMu = true;       // mu N -> mu mu+ mu- N (trident)       -- OS pairs!
  G4bool gammaToMuMu = true;      // gamma N -> mu+ mu- N (Bethe-Heitler) -- OS pairs!
  G4bool positronToMuMu = true;   // e+ e- -> mu+ mu-
  G4bool muonNuclear = true;
  G4bool pythia8Decays = true;    // charm/bottom/quarkonium decays via Pythia8

  // ---- output / misc -----------------------------------------------------
  G4String outputFile = "esprop.root";
  long seed = 12345;
  int nThreads = 1;

  void Print() const;

 private:
  Config();
  ~Config();
  ConfigMessenger* fMessenger = nullptr;
};

#endif
