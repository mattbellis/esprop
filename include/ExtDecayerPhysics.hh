// ExtDecayerPhysics.hh -- hand charm/bottom hadron and quarkonium decays to Pythia8.
//
// Why: Geant4's built-in decay tables for D+, D0, Ds+, Lambda_c+, J/psi, ...
// are single-channel placeholders (e.g. D+ -> K- pi+ pi+ with BR = 1), so
// with stock Geant4 there are NO semileptonic charm decays and no J/psi -> mu mu.
// GENIE (default config) leaves charm hadrons undecayed, so they arrive here.
//
// What: for every heavy-flavour hadron Geant4 knows, the internal decay table
// is removed and G4Decay is given a Pythia8-backed G4VExtDecayer. Geant4 still
// decides WHEN/WHERE the particle decays (lifetime vs. hadronic interaction in
// rock); Pythia8 only supplies the decay products. Pythia8 is allowed to
// further decay only daughters with c*tau0 < 1 um (rho, K*, eta, pi0, D*...);
// everything with a real flight path (pi, K, K0S, Lambda, D from B, tau) is
// returned to Geant4.
#ifndef ESPROP_EXTDECAYERPHYSICS_HH
#define ESPROP_EXTDECAYERPHYSICS_HH

#include "G4VPhysicsConstructor.hh"

class ExtDecayerPhysics : public G4VPhysicsConstructor {
 public:
  ExtDecayerPhysics() : G4VPhysicsConstructor("ExtDecayerPhysics") {}
  void ConstructParticle() override {}
  void ConstructProcess() override;
};

#endif
