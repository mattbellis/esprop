#include "Config.hh"

#include "G4UIcmdWith3VectorAndUnit.hh"
#include "G4UIcmdWithABool.hh"
#include "G4UIcmdWithADoubleAndUnit.hh"
#include "G4UIcmdWithAString.hh"
#include "G4UIdirectory.hh"
#include "G4UImessenger.hh"
#include "G4UnitsTable.hh"

#include <memory>
#include <vector>

// --------------------------------------------------------------------------
class ConfigMessenger : public G4UImessenger {
 public:
  explicit ConfigMessenger(Config* c) : fC(c) {
    dirs.emplace_back(new G4UIdirectory("/es/"));
    dirs.back()->SetGuidance("EarthShine rock-propagation settings");
    dirs.emplace_back(new G4UIdirectory("/es/input/"));
    dirs.emplace_back(new G4UIdirectory("/es/geom/"));
    dirs.emplace_back(new G4UIdirectory("/es/record/"));
    dirs.emplace_back(new G4UIdirectory("/es/stack/"));

    vtxFromFile = Bool("/es/input/vertexFromFile",
                       "Use the GENIE vertex (vtxx..vtxt) instead of the origin.");
    vtxOffset = new G4UIcmdWith3VectorAndUnit("/es/input/vertexOffset", this);
    vtxOffset->SetGuidance("Offset added to every interaction vertex.");
    vtxOffset->SetDefaultUnit("m");
    Common(vtxOffset);

    material = new G4UIcmdWithAString("/es/geom/material", this);
    material->SetGuidance("StandardRock or a G4 NIST material name. PreInit only.");
    material->AvailableForStates(G4State_PreInit);
    material->SetToBeBroadcasted(false);
    density = Dbl("/es/geom/density", "Override material density. PreInit only.", "g/cm3",
                  "Volumic Mass", true);
    radius = Dbl("/es/geom/radius", "Radius of the rock sphere. PreInit only.", "km",
                 "Length", true);

    sampleStep = Dbl("/es/record/sampleStep", "Grid spacing of E(s) samples.", "m", "Length");
    limitSteps = Bool("/es/record/limitSteps",
                      "Cap the step length at sampleStep (PreInit only).", true);
    muonMinKE = Dbl("/es/record/muonMinKE", "Write muons born above this KE.", "GeV", "Energy");
    sampleAll = Bool("/es/record/sampleAllRecorded",
                     "Write E(s) samples for every recorded track, not just muons.");
    allAbove = Dbl("/es/record/allAboveKE",
                   "Write a track row for any particle born above this KE (<0: off).", "GeV",
                   "Energy");

    emKill = Dbl("/es/stack/emKillKE", "Do not track secondary e+-/gamma below this KE.", "GeV",
                 "Energy");
    hadKill = Dbl("/es/stack/hadKillKE",
                  "Do not track other non-muon secondaries below this KE.", "GeV", "Energy");
    muKill = Dbl("/es/stack/muonKillKE", "Do not track secondary muons below this KE.", "GeV",
                 "Energy");
  }

  ~ConfigMessenger() override {
    for (auto* c : cmds) delete c;
  }

  void SetNewValue(G4UIcommand* cmd, G4String v) override {
    if (cmd == vtxFromFile) fC->useFileVertex = G4UIcmdWithABool::GetNewBoolValue(v);
    else if (cmd == vtxOffset) fC->vertexOffset = vtxOffset->GetNew3VectorValue(v);
    else if (cmd == material) fC->material = v;
    else if (cmd == density) fC->density = density->GetNewDoubleValue(v);
    else if (cmd == radius) fC->rockRadius = radius->GetNewDoubleValue(v);
    else if (cmd == sampleStep) fC->sampleStep = sampleStep->GetNewDoubleValue(v);
    else if (cmd == limitSteps) fC->limitSteps = G4UIcmdWithABool::GetNewBoolValue(v);
    else if (cmd == muonMinKE) fC->muonMinKE = muonMinKE->GetNewDoubleValue(v);
    else if (cmd == sampleAll) fC->sampleAllRecorded = G4UIcmdWithABool::GetNewBoolValue(v);
    else if (cmd == allAbove) fC->recordAllAboveKE = allAbove->GetNewDoubleValue(v);
    else if (cmd == emKill) fC->emKillKE = emKill->GetNewDoubleValue(v);
    else if (cmd == hadKill) fC->hadKillKE = hadKill->GetNewDoubleValue(v);
    else if (cmd == muKill) fC->muonKillKE = muKill->GetNewDoubleValue(v);
  }

 private:
  void Common(G4UIcommand* c, bool preInitOnly = false) {
    if (preInitOnly) c->AvailableForStates(G4State_PreInit);
    else c->AvailableForStates(G4State_PreInit, G4State_Idle);
    c->SetToBeBroadcasted(false);  // Config is shared; only the master writes it
    cmds.push_back(c);
  }
  G4UIcmdWithABool* Bool(const char* path, const char* guide, bool preInitOnly = false) {
    auto* c = new G4UIcmdWithABool(path, this);
    c->SetGuidance(guide);
    c->SetParameterName("flag", true);
    c->SetDefaultValue(true);
    Common(c, preInitOnly);
    return c;
  }
  G4UIcmdWithADoubleAndUnit* Dbl(const char* path, const char* guide, const char* unit,
                                 const char* cat, bool preInitOnly = false) {
    auto* c = new G4UIcmdWithADoubleAndUnit(path, this);
    c->SetGuidance(guide);
    c->SetParameterName("value", false);
    c->SetUnitCategory(cat);
    c->SetDefaultUnit(unit);
    Common(c, preInitOnly);
    return c;
  }

  Config* fC;
  std::vector<std::unique_ptr<G4UIdirectory>> dirs;
  std::vector<G4UIcommand*> cmds;
  G4UIcmdWithABool *vtxFromFile, *limitSteps, *sampleAll;
  G4UIcmdWith3VectorAndUnit* vtxOffset;
  G4UIcmdWithAString* material;
  G4UIcmdWithADoubleAndUnit *density, *radius, *sampleStep, *muonMinKE, *allAbove, *emKill,
      *hadKill, *muKill;
};

// --------------------------------------------------------------------------
Config& Config::Get() {
  static Config instance;
  return instance;
}

Config::Config() { fMessenger = new ConfigMessenger(this); }
Config::~Config() { delete fMessenger; }

void Config::Print() const {
  G4cout << "\n================ esprop configuration ================\n"
         << " input            : " << inputFile << " [" << inputFormat << "]"
         << " first=" << firstEntry << " n=" << nEntries << "\n"
         << " vertex           : " << (useFileVertex ? "from file" : "origin")
         << " + offset " << G4BestUnit(vertexOffset, "Length") << "\n"
         << " material         : " << material
         << (density > 0 ? " (density override)" : "") << "\n"
         << " rock radius      : " << G4BestUnit(rockRadius, "Length") << "\n"
         << " sample step      : " << G4BestUnit(sampleStep, "Length")
         << (limitSteps ? " (step-limited)" : " (interpolated only)") << "\n"
         << " muon record KE > : " << G4BestUnit(muonMinKE, "Energy") << "\n"
         << " kill e/gamma <   : " << G4BestUnit(emKillKE, "Energy") << "\n"
         << " kill hadrons <   : " << G4BestUnit(hadKillKE, "Energy") << "\n"
         << " kill muons <     : " << G4BestUnit(muonKillKE, "Energy") << "\n"
         << " physics          : " << physicsList << "  mu->mumu=" << muonToMuMu
         << " g->mumu=" << gammaToMuMu << " e+->mumu=" << positronToMuMu
         << " muNuclear=" << muonNuclear << " pythia8Decays=" << pythia8Decays << "\n"
         << " output           : " << outputFile << "  threads=" << nThreads
         << "  seed=" << seed << "\n"
         << "======================================================\n"
         << G4endl;
}
