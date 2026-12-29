#include "UserActions.hh"

#include "Config.hh"
#include "GenieReader.hh"

#include "G4AnalysisManager.hh"
#include "G4Event.hh"
#include "G4EventManager.hh"
#include "G4ParticleDefinition.hh"
#include "G4ParticleTable.hh"
#include "G4PrimaryParticle.hh"
#include "G4PrimaryVertex.hh"
#include "G4Run.hh"
#include "G4RunManager.hh"
#include "G4Step.hh"
#include "G4SystemOfUnits.hh"
#include "G4Track.hh"
#include "G4TrackingManager.hh"
#include "G4VProcess.hh"
#include "G4Version.hh"

#include <algorithm>
#include <cmath>
#include <set>

// ==========================================================================
bool IsHeavyFlavour(int pdg) {
  const int a = std::abs(pdg);
  if (a < 100 || a >= 1000000000) return false;  // leptons, bosons, nuclei
  const int q1 = (a / 1000) % 10, q2 = (a / 100) % 10, q3 = (a / 10) % 10;
  auto hf = [](int q) { return q == 4 || q == 5; };
  return hf(q1) || hf(q2) || hf(q3);
}

namespace {
// Small helper so ntuple filling reads as one line per row.
struct Row {
  explicit Row(int id) : id(id), am(G4AnalysisManager::Instance()) {}
  Row& I(int v) { am->FillNtupleIColumn(id, col++, v); return *this; }
  Row& D(double v) { am->FillNtupleDColumn(id, col++, v); return *this; }
  Row& S(const G4String& v) { am->FillNtupleSColumn(id, col++, v); return *this; }
  void Add() { am->AddNtupleRow(id); }
  int id, col = 0;
  G4AnalysisManager* am;
};

inline bool IsNeutrino(int apdg) { return apdg == 12 || apdg == 14 || apdg == 16; }

void FillSample(int evt, const G4Track* trk, int flag, double s, const G4ThreeVector& x,
                double ke) {
  Row(nt::kSamples)
      .I(evt).I(trk->GetTrackID()).I(trk->GetDefinition()->GetPDGEncoding()).I(flag)
      .D(s / m).D(x.x() / m).D(x.y() / m).D(x.z() / m).D(ke / GeV)
      .Add();
}
}  // namespace

// ==========================================================================
// Primary generation: one GENIE event per Geant4 event (event ID -> entry).
void PrimaryGeneratorAction::GeneratePrimaries(G4Event* event) {
  const auto& C = Config::Get();
  const auto& R = GenieReader::Get();
  const size_t idx = event->GetEventID();
  if (idx >= R.Size()) {
    G4Exception("PrimaryGeneratorAction", "ES020", JustWarning,
                "Requested more events than were loaded; aborting event.");
    event->SetEventAborted();
    return;
  }
  const GenieEvent& ge = R.At(idx);

  G4ThreeVector pos = C.vertexOffset;
  G4double t = 0.;
  if (C.useFileVertex) {
    pos += G4ThreeVector(ge.vx, ge.vy, ge.vz);
    t = ge.vt;
  }
  auto* vtx = new G4PrimaryVertex(pos, t);
  auto* info = new EventInfo;
  info->genieIndex = idx;
  info->injected.assign(ge.parts.size(), 0);

  static G4ThreadLocal std::set<int>* warned = nullptr;
  if (!warned) warned = new std::set<int>;
  auto* table = G4ParticleTable::GetParticleTable();

  for (size_t i = 0; i < ge.parts.size(); ++i) {
    const auto& p = ge.parts[i];
    const int apdg = std::abs(p.pdg);
    // Skip neutrinos (NC outgoing nu) and nuclei / GENIE pseudo-particles
    // (nuclear remnant 2000000002 etc.): irrelevant for muon backgrounds.
    if (IsNeutrino(apdg) || apdg >= 1000000000) continue;
    G4ParticleDefinition* def = table->FindParticle(p.pdg);
    if (!def) {
      if (warned->insert(p.pdg).second)
        G4cout << "WARNING: PDG " << p.pdg << " unknown to Geant4; skipped." << G4endl;
      continue;
    }
    auto* pp = new G4PrimaryParticle(def, p.px * GeV, p.py * GeV, p.pz * GeV);
    pp->SetUserInformation(new PrimaryInfo(int(i)));
    vtx->SetPrimary(pp);
    info->injected[i] = 1;
  }
  event->AddPrimaryVertex(vtx);
  event->SetUserInformation(info);
}

// ==========================================================================
RunAction::RunAction() {
  auto* am = G4AnalysisManager::Instance();
  am->SetDefaultFileType("root");
  if (G4Threading::IsMultithreadedApplication()) am->SetNtupleMerging(true);
  am->SetVerboseLevel(1);
  am->SetFirstNtupleId(0);

  auto cols = [am](std::initializer_list<const char*> names, char type) {
    for (auto* n : names) {
      if (type == 'I') am->CreateNtupleIColumn(n);
      else if (type == 'D') am->CreateNtupleDColumn(n);
      else am->CreateNtupleSColumn(n);
    }
  };

  am->CreateNtuple("config", "esprop run configuration (units: m, GeV, g/cm3)");
  cols({"inputFile", "inputFormat", "physicsList", "material", "geant4Version"}, 'S');
  cols({"density_gcm3", "rockRadius_m", "sampleStep_m", "muonMinKE_GeV", "emKillKE_GeV",
        "hadKillKE_GeV", "muonKillKE_GeV", "recordAllAboveKE_GeV", "maxEnergy_GeV"},
       'D');
  cols({"limitSteps", "useFileVertex", "muonToMuMu", "gammaToMuMu", "positronToMuMu",
        "muonNuclear", "pythia8Decays", "seed", "firstEntry", "nEvents"},
       'I');
  am->FinishNtuple();

  am->CreateNtuple("events", "one row per GENIE event");
  cols({"event", "genieEntry", "neuPDG"}, 'I');
  cols({"Enu_GeV"}, 'D');
  cols({"cc", "charm"}, 'I');
  cols({"vx_m", "vy_m", "vz_m", "vt_ns"}, 'D');
  cols({"nPrimaries", "nInjected", "nMuPlus", "nMuMinus"}, 'I');
  am->FinishNtuple();

  am->CreateNtuple("primaries", "GENIE final-state particles");
  cols({"event", "index", "pdg"}, 'I');
  cols({"E_GeV", "px_GeV", "py_GeV", "pz_GeV"}, 'D');
  cols({"injected"}, 'I');
  am->FinishNtuple();

  am->CreateNtuple("tracks", "recorded tracks (m, ns, GeV)");
  cols({"event", "trackID", "parentID", "pdg", "primaryIndex", "primaryPDG", "parentPDG",
        "hfAncestorPDG", "generation"},
       'I');
  cols({"creatorProcess", "endProcess"}, 'S');
  cols({"escaped"}, 'I');
  cols({"x0_m", "y0_m", "z0_m", "t0_ns", "KE0_GeV", "ux0", "uy0", "uz0", "x1_m", "y1_m",
        "z1_m", "t1_ns", "KE1_GeV", "KE1post_GeV", "trackLength_m", "dispOrigin_m",
        "dispVertex_m"},
       'D');
  cols({"nSamples"}, 'I');
  am->FinishNtuple();

  am->CreateNtuple("samples", "E(s) on a path-length grid; flag 0=grid 1=end");
  cols({"event", "trackID", "pdg", "flag"}, 'I');
  cols({"s_m", "x_m", "y_m", "z_m", "KE_GeV"}, 'D');
  am->FinishNtuple();
}

void RunAction::BeginOfRunAction(const G4Run* run) {
  const auto& C = Config::Get();
  auto* am = G4AnalysisManager::Instance();
  am->OpenFile(C.outputFile);
  // With MT ntuple merging only workers can fill; let worker 0 write the
  // config row (sequential mode: the single, master, instance does it).
  const bool mt = G4Threading::IsMultithreadedApplication();
  if (mt ? (IsMaster() || G4Threading::G4GetThreadId() != 0) : !IsMaster()) return;
  Row(nt::kConfig)
      .S(C.inputFile).S(C.inputFormat).S(C.physicsList).S(C.material).S(G4Version)
      .D(C.density > 0 ? C.density / (g / cm3) : (C.material == "StandardRock" ? 2.65 : -1.))
      .D(C.rockRadius / m).D(C.sampleStep / m).D(C.muonMinKE / GeV).D(C.emKillKE / GeV)
      .D(C.hadKillKE / GeV).D(C.muonKillKE / GeV).D(C.recordAllAboveKE > 0 ? C.recordAllAboveKE / GeV : -1.)
      .D(C.maxEnergy / GeV)
      .I(C.limitSteps).I(C.useFileVertex).I(C.muonToMuMu).I(C.gammaToMuMu)
      .I(C.positronToMuMu).I(C.muonNuclear).I(C.pythia8Decays).I(int(C.seed)).I(int(C.firstEntry))
      .I(run->GetNumberOfEventToBeProcessed())
      .Add();
}

void RunAction::EndOfRunAction(const G4Run*) {
  auto* am = G4AnalysisManager::Instance();
  am->Write();
  am->CloseFile();
}

// ==========================================================================
void EventAction::BeginOfEventAction(const G4Event* ev) {
  nMuPlus = nMuMinus = 0;
  evtID = ev->GetEventID();
  vtx = ev->GetPrimaryVertex() ? ev->GetPrimaryVertex()->GetPosition() : G4ThreeVector();
}

void EventAction::EndOfEventAction(const G4Event* ev) {
  auto* info = dynamic_cast<EventInfo*>(ev->GetUserInformation());
  if (!info) return;
  const GenieEvent& ge = GenieReader::Get().At(info->genieIndex);
  const auto* pv = ev->GetPrimaryVertex();
  const double vt = pv ? pv->GetT0() : 0.;
  int nInj = 0;
  for (int f : info->injected) nInj += f;

  Row(nt::kEvents)
      .I(evtID).I(int(ge.entry)).I(ge.neuPDG).D(ge.Enu).I(ge.cc).I(ge.charm)
      .D(vtx.x() / m).D(vtx.y() / m).D(vtx.z() / m).D(vt / ns)
      .I(int(ge.parts.size())).I(nInj).I(nMuPlus).I(nMuMinus)
      .Add();

  for (size_t i = 0; i < ge.parts.size(); ++i) {
    const auto& p = ge.parts[i];
    Row(nt::kPrimaries)
        .I(evtID).I(int(i)).I(p.pdg).D(p.E).D(p.px).D(p.py).D(p.pz).I(info->injected[i])
        .Add();
  }
}

// ==========================================================================
void TrackingAction::PreUserTrackingAction(const G4Track* trk) {
  const auto& C = Config::Get();
  auto* info = static_cast<TrackInfo*>(trk->GetUserInformation());
  const int pdg = trk->GetDefinition()->GetPDGEncoding();
  if (!info) {  // GENIE primary (secondaries get theirs from the parent)
    info = new TrackInfo;
    const auto* pp = trk->GetDynamicParticle()->GetPrimaryParticle();
    const auto* pi = pp ? dynamic_cast<PrimaryInfo*>(pp->GetUserInformation()) : nullptr;
    info->primaryIndex = pi ? pi->index : -1;
    info->primaryPDG = pdg;
    const_cast<G4Track*>(trk)->SetUserInformation(info);
  }
  const int apdg = std::abs(pdg);
  const double ke = trk->GetKineticEnergy();
  const bool isMuon = (apdg == 13 && ke >= C.muonMinKE);
  info->record = trk->GetParentID() == 0 || isMuon || apdg == 15 || IsHeavyFlavour(pdg) ||
                 (C.recordAllAboveKE > 0 && ke >= C.recordAllAboveKE);
  info->sample = info->record && (isMuon || C.sampleAllRecorded);
  info->nextSample = 0.;
  info->nSamples = 0;
  info->t0 = trk->GetGlobalTime();
}

void TrackingAction::PostUserTrackingAction(const G4Track* trk) {
  auto* info = static_cast<TrackInfo*>(trk->GetUserInformation());
  const int pdg = trk->GetDefinition()->GetPDGEncoding();
  const int apdg = std::abs(pdg);

  // Hand ancestry to the secondaries before they are stacked.
  const int hf = (IsHeavyFlavour(pdg) || apdg == 15) ? pdg : info->hfAncestorPDG;
  if (auto* secs = fpTrackingManager->GimmeSecondaries()) {
    for (auto* sec : *secs) {
      if (sec->GetUserInformation()) continue;
      auto* si = new TrackInfo;
      si->primaryIndex = info->primaryIndex;
      si->primaryPDG = info->primaryPDG;
      si->parentPDG = pdg;
      si->hfAncestorPDG = hf;
      si->generation = info->generation + 1;
      sec->SetUserInformation(si);
    }
  }
  if (!info->record) return;

  const G4Step* last = trk->GetStep();
  const G4VProcess* endP = last ? last->GetPostStepPoint()->GetProcessDefinedStep() : nullptr;
  const bool escaped = (trk->GetNextVolume() == nullptr);
  const double kePost = trk->GetKineticEnergy();
  // For tracks that end in an interaction the post-step KE is 0 by convention;
  // report the energy the particle had entering that last step instead.
  const double keEnd =
      (kePost > 0 || !last) ? kePost : last->GetPreStepPoint()->GetKineticEnergy();
  const G4ThreeVector x0 = trk->GetVertexPosition(), x1 = trk->GetPosition();
  const G4ThreeVector u0 = trk->GetVertexMomentumDirection();
  const int evt = fEvt->EventID();

  if (info->sample) {
    FillSample(evt, trk, 1, trk->GetTrackLength(), x1, keEnd);
  }
  if (apdg == 13) fEvt->CountMuon(pdg);

  Row(nt::kTracks)
      .I(evt).I(trk->GetTrackID()).I(trk->GetParentID()).I(pdg).I(info->primaryIndex)
      .I(info->primaryPDG).I(info->parentPDG).I(info->hfAncestorPDG).I(info->generation)
      .S(trk->GetCreatorProcess() ? trk->GetCreatorProcess()->GetProcessName() : "primary")
      .S(escaped ? G4String("OutOfWorld") : (endP ? endP->GetProcessName() : G4String("none")))
      .I(escaped)
      .D(x0.x() / m).D(x0.y() / m).D(x0.z() / m).D(info->t0 / ns)
      .D(trk->GetVertexKineticEnergy() / GeV).D(u0.x()).D(u0.y()).D(u0.z())
      .D(x1.x() / m).D(x1.y() / m).D(x1.z() / m).D(trk->GetGlobalTime() / ns)
      .D(keEnd / GeV).D(kePost / GeV).D(trk->GetTrackLength() / m)
      .D((x1 - x0).mag() / m).D((x1 - fEvt->Vertex()).mag() / m)
      .I(info->nSamples)
      .Add();
}

// ==========================================================================
// E(s) sampling. Grid points s_k = k * sampleStep along the track's own path
// length. Within a step, position and KE are interpolated linearly between
// the pre- and post-step points. A discrete loss happens at the post-step
// point, so the interpolation smears it over at most one step (<= one grid
// cell when limitSteps is on).
void SteppingAction::UserSteppingAction(const G4Step* step) {
  const G4Track* trk = step->GetTrack();
  auto* info = static_cast<TrackInfo*>(trk->GetUserInformation());
  if (!info || !info->sample) return;
  const double dS = Config::Get().sampleStep;
  if (dS <= 0) return;

  const auto* pre = step->GetPreStepPoint();
  const auto* post = step->GetPostStepPoint();
  const double L = step->GetStepLength();
  const double s1 = trk->GetTrackLength();  // already includes this step
  const double s0 = s1 - L;
  const double E0 = pre->GetKineticEnergy(), E1 = post->GetKineticEnergy();
  const G4ThreeVector x0 = pre->GetPosition(), x1 = post->GetPosition();
  const int evt = fEvt->EventID();

  while (info->nextSample <= s1) {
    const double f = (L > 0) ? std::clamp((info->nextSample - s0) / L, 0., 1.) : 0.;
    FillSample(evt, trk, 0, info->nextSample, x0 + f * (x1 - x0), E0 + f * (E1 - E0));
    info->nSamples++;
    info->nextSample += dS;
  }
}

// ==========================================================================
// Speed: a 10 TeV muon deposits ~10 TeV in EM showers over a few km. We only
// care about muons, so low-energy secondaries are never tracked. Primaries,
// taus and heavy-flavour hadrons are always tracked.
G4ClassificationOfNewTrack StackingAction::ClassifyNewTrack(const G4Track* trk) {
  if (trk->GetParentID() == 0) return fUrgent;
  const auto& C = Config::Get();
  const int pdg = trk->GetDefinition()->GetPDGEncoding();
  const int apdg = std::abs(pdg);
  const double ke = trk->GetKineticEnergy();
  if (IsNeutrino(apdg)) return fKill;
  if (apdg == 13) return (ke < C.muonKillKE) ? fKill : fUrgent;
  if (apdg == 15 || IsHeavyFlavour(pdg)) return fUrgent;
  if (apdg == 11 || apdg == 22) return (ke < C.emKillKE) ? fKill : fUrgent;
  return (ke < C.hadKillKE) ? fKill : fUrgent;
}

// ==========================================================================
void ActionInitialization::BuildForMaster() const { SetUserAction(new RunAction); }

void ActionInitialization::Build() const {
  SetUserAction(new PrimaryGeneratorAction);
  SetUserAction(new RunAction);
  auto* evt = new EventAction;
  SetUserAction(evt);
  SetUserAction(new TrackingAction(evt));
  SetUserAction(new SteppingAction(evt));
  SetUserAction(new StackingAction);
}
