// UserActions.hh -- all user actions for esprop.
//
// Output (one ROOT file, four ntuples, units: m, ns, GeV):
//   events    one row per GENIE event
//   primaries one row per GENIE final-state particle (injected or not)
//   tracks    one row per recorded track (muons, taus, charm/bottom hadrons,
//             all GENIE primaries, optionally everything above a KE)
//   samples   E(s) on a fixed path-length grid for sampled tracks (muons by
//             default) + one row (flag=1) at the track's end point
//   config    one row with the run settings
#ifndef ESPROP_USERACTIONS_HH
#define ESPROP_USERACTIONS_HH

#include "G4ThreeVector.hh"
#include "G4UserEventAction.hh"
#include "G4UserRunAction.hh"
#include "G4UserStackingAction.hh"
#include "G4UserSteppingAction.hh"
#include "G4UserTrackingAction.hh"
#include "G4VUserActionInitialization.hh"
#include "G4VUserEventInformation.hh"
#include "G4VUserPrimaryGeneratorAction.hh"
#include "G4VUserPrimaryParticleInformation.hh"
#include "G4VUserTrackInformation.hh"
#include "globals.hh"

#include <vector>

namespace nt {
enum { kConfig = 0, kEvents, kPrimaries, kTracks, kSamples };
}

bool IsHeavyFlavour(int pdg);  // hadron containing a c or b quark

// ---------------------------------------------------------------- user info
struct PrimaryInfo : public G4VUserPrimaryParticleInformation {
  explicit PrimaryInfo(int i) : index(i) {}
  void Print() const override {}
  int index;
};

struct EventInfo : public G4VUserEventInformation {
  void Print() const override {}
  size_t genieIndex = 0;
  std::vector<int> injected;  // per GENIE particle: 1 = handed to Geant4
};

struct TrackInfo : public G4VUserTrackInformation {
  int primaryIndex = -1;   // index of the GENIE particle this track descends from
  int primaryPDG = 0;
  int parentPDG = 0;
  int hfAncestorPDG = 0;   // nearest charm/bottom hadron or tau ancestor (0 = none)
  int generation = 0;      // 0 = GENIE primary
  bool record = false;
  bool sample = false;
  double nextSample = 0.;  // next grid point in track length (G4 units)
  int nSamples = 0;
  double t0 = 0.;
};

// ---------------------------------------------------------------- actions
class PrimaryGeneratorAction : public G4VUserPrimaryGeneratorAction {
 public:
  void GeneratePrimaries(G4Event*) override;
};

class RunAction : public G4UserRunAction {
 public:
  RunAction();
  void BeginOfRunAction(const G4Run*) override;
  void EndOfRunAction(const G4Run*) override;
};

class EventAction : public G4UserEventAction {
 public:
  void BeginOfEventAction(const G4Event*) override;
  void EndOfEventAction(const G4Event*) override;
  void CountMuon(int pdg) { (pdg > 0 ? nMuMinus : nMuPlus)++; }
  const G4ThreeVector& Vertex() const { return vtx; }
  int EventID() const { return evtID; }

 private:
  int nMuPlus = 0, nMuMinus = 0, evtID = -1;
  G4ThreeVector vtx;
};

class TrackingAction : public G4UserTrackingAction {
 public:
  explicit TrackingAction(EventAction* e) : fEvt(e) {}
  void PreUserTrackingAction(const G4Track*) override;
  void PostUserTrackingAction(const G4Track*) override;

 private:
  EventAction* fEvt;
};

class SteppingAction : public G4UserSteppingAction {
 public:
  explicit SteppingAction(EventAction* e) : fEvt(e) {}
  void UserSteppingAction(const G4Step*) override;

 private:
  EventAction* fEvt;
};

class StackingAction : public G4UserStackingAction {
 public:
  G4ClassificationOfNewTrack ClassifyNewTrack(const G4Track*) override;
};

class ActionInitialization : public G4VUserActionInitialization {
 public:
  void BuildForMaster() const override;
  void Build() const override;
};

#endif
