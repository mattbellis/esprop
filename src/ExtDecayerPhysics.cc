#include "ExtDecayerPhysics.hh"

#include "UserActions.hh"  // IsHeavyFlavour

#include "G4Decay.hh"
#include "G4DecayProducts.hh"
#include "G4DecayTable.hh"
#include "G4DynamicParticle.hh"
#include "G4ParticleDefinition.hh"
#include "G4ParticleTable.hh"
#include "G4ProcessManager.hh"
#include "G4SystemOfUnits.hh"
#include "G4Track.hh"
#include "G4VExtDecayer.hh"
#include "Randomize.hh"

#include "Pythia8/Pythia.h"

#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <set>

namespace {

constexpr double kTau0MaxMM = 1e-3;  // Pythia decays daughters with c*tau0 below this

// Pythia draws from the Geant4 per-thread engine, so runs are reproducible
// from the Geant4 seed alone.
class G4RndmForPythia : public Pythia8::RndmEngine {
 public:
  double flat() override { return G4UniformRand(); }
};

class Pythia8Decayer : public G4VExtDecayer {
 public:
  Pythia8Decayer() : G4VExtDecayer("Pythia8Decayer") {
    const char* env = std::getenv("PYTHIA8DATA");
    fPy = std::make_unique<Pythia8::Pythia>(env ? env : ESPROP_PYTHIA8_XMLDOC, false);
    for (const char* s : {"Print:quiet = on", "ProcessLevel:all = off",
                          "HadronLevel:Decay = on", "ParticleDecays:limitTau0 = off",
                          "Check:event = off"})
      fPy->readString(s);
    fPy->setRndmEnginePtr(std::make_shared<G4RndmForPythia>());
    if (!fPy->init())
      G4Exception("Pythia8Decayer", "ES030", FatalException, "Pythia8 init failed");
    // Only short-lived states may be decayed inside Pythia.
    for (auto it = fPy->particleData.begin(); it != fPy->particleData.end(); ++it)
      if (it->second->tau0() > kTau0MaxMM) it->second->setMayDecay(false);
  }

  bool Knows(int pdg) const { return fPy->particleData.isParticle(pdg); }

  G4DecayProducts* ImportDecayProducts(const G4Track& trk) override {
    const auto* def = trk.GetDefinition();
    const int pdg = def->GetPDGEncoding();
    auto& ev = fPy->event;
    ev.reset();
    const G4ThreeVector p = trk.GetMomentum() / GeV;
    ev.append(pdg, 1, 0, 0, p.x(), p.y(), p.z(), trk.GetTotalEnergy() / GeV,
              def->GetPDGMass() / GeV);

    // The decaying particle itself is long-lived (c*tau0 > 1 um), so enable it
    // for this call only.
    const bool had = fPy->particleData.mayDecay(pdg);
    fPy->particleData.mayDecay(pdg, true);
    const bool ok = fPy->next();
    fPy->particleData.mayDecay(pdg, had);
    if (!ok || ev[1].isFinal()) {
      G4Exception("Pythia8Decayer", "ES031", JustWarning,
                  ("Pythia8 failed to decay PDG " + std::to_string(pdg)).c_str());
      return nullptr;
    }

    auto* products = new G4DecayProducts(*trk.GetDynamicParticle());
    auto* table = G4ParticleTable::GetParticleTable();
    for (int i = 2; i < ev.size(); ++i) {
      if (!ev[i].isFinal()) continue;
      const auto* d = table->FindParticle(ev[i].id());
      if (!d) {
        if (fWarned.insert(ev[i].id()).second)
          G4cout << "Pythia8Decayer: daughter PDG " << ev[i].id()
                 << " unknown to Geant4, dropped" << G4endl;
        continue;
      }
      products->PushProducts(new G4DynamicParticle(
          d, G4ThreeVector(ev[i].px(), ev[i].py(), ev[i].pz()) * GeV));
    }
    return products;
  }

 private:
  std::unique_ptr<Pythia8::Pythia> fPy;
  std::set<int> fWarned;
};

}  // namespace

void ExtDecayerPhysics::ConstructProcess() {
  // Particle definitions (and their decay tables) are shared by all threads:
  // strip the heavy-flavour tables exactly once (the master builds physics
  // before any worker starts).
  static std::once_flag stripOnce;
  static std::set<const G4ParticleDefinition*> handled;
  auto probe = std::make_unique<Pythia8Decayer>();
  std::call_once(stripOnce, [&] {
    auto it = GetParticleIterator();
    it->reset();
    G4cout << "ExtDecayerPhysics: Pythia8 decays for";
    while ((*it)()) {
      auto* pd = it->value();
      const int pdg = pd->GetPDGEncoding();
      if (!IsHeavyFlavour(pdg) || pd->GetPDGStable() || !probe->Knows(pdg)) continue;
      pd->SetDecayTable(nullptr);
      handled.insert(pd);
      G4cout << " " << pd->GetParticleName();
    }
    G4cout << G4endl;
  });

  // Process objects are per thread. G4Decay owns its external decayer, so give
  // each distinct G4Decay instance its own Pythia8Decayer.
  std::map<G4Decay*, bool> seen;
  auto it = GetParticleIterator();
  it->reset();
  while ((*it)()) {
    auto* pd = it->value();
    if (!handled.count(pd) || !pd->GetProcessManager()) continue;
    auto* plist = pd->GetProcessManager()->GetProcessList();
    for (size_t i = 0; i < plist->size(); ++i) {
      auto* dec = dynamic_cast<G4Decay*>((*plist)[i]);
      if (!dec || seen[dec]) continue;
      seen[dec] = true;
      dec->SetExtDecayer(probe ? probe.release() : new Pythia8Decayer);
    }
  }
}
