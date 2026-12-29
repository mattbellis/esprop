// esprop -- propagate GENIE neutrino-interaction final states through rock.
//
//   esprop -i events.gst.root [-f gst|hepmc3] [-o out.root] [-n N] [-s first]
//          [-t threads] [-p FTFP_BERT] [--seed S] [--pre pre.mac] [--post post.mac]
//          [--no-mumu] [--no-gmumu] [--no-pythia8]
//
// --pre  macro runs in PreInit (geometry, step limit, /physics_lists/em/...)
// --post macro runs after /run/initialize (e.g. /es/stack/..., /tracking/verbose)
#include "Config.hh"
#include "DetectorConstruction.hh"
#include "GenieReader.hh"
#include "UserActions.hh"
#ifdef ES_WITH_PYTHIA8
#include "ExtDecayerPhysics.hh"
#endif

#include "G4EmParameters.hh"
#include "G4HadronicParameters.hh"
#include "G4PhysListFactory.hh"
#include "G4RunManagerFactory.hh"
#include "G4StepLimiterPhysics.hh"
#include "G4UImanager.hh"
#include "G4VModularPhysicsList.hh"
#include "Randomize.hh"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace {
void Usage() {
  G4cerr << "usage: esprop -i INPUT [-f gst|hepmc3] [-o OUT.root] [-n N] [-s FIRST]\n"
            "              [-t THREADS] [-p PHYSLIST] [--seed S] [--tree NAME]\n"
            "              [--pre MACRO] [--post MACRO] [--no-mumu] [--no-gmumu]\n"
            "              [--no-pythia8]\n";
  std::exit(1);
}
}  // namespace

int main(int argc, char** argv) {
  auto& C = Config::Get();
  G4String preMacro, postMacro;

  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) Usage();
      return argv[++i];
    };
    if (a == "-i") C.inputFile = next();
    else if (a == "-f") C.inputFormat = next();
    else if (a == "-o") C.outputFile = next();
    else if (a == "-n") C.nEntries = std::stol(next());
    else if (a == "-s") C.firstEntry = std::stol(next());
    else if (a == "-t") C.nThreads = std::stoi(next());
    else if (a == "-p") C.physicsList = next();
    else if (a == "--seed") C.seed = std::stol(next());
    else if (a == "--tree") C.treeName = next();
    else if (a == "--pre") preMacro = next();
    else if (a == "--post") postMacro = next();
    else if (a == "--no-mumu") C.muonToMuMu = false;
    else if (a == "--no-gmumu") C.gammaToMuMu = false;
    else if (a == "--no-pythia8") C.pythia8Decays = false;
    else Usage();
  }
  if (C.inputFile.empty()) Usage();

  // ---- run manager ------------------------------------------------------
  auto* rm = G4RunManagerFactory::CreateRunManager(
      C.nThreads > 1 ? G4RunManagerType::MT : G4RunManagerType::Serial);
  if (C.nThreads > 1) rm->SetNumberOfThreads(C.nThreads);
  G4Random::setTheSeed(C.seed);

  // ---- physics ----------------------------------------------------------
  // Default model/table ceilings are 100 TeV; GENIE final states at the top
  // of the 1-100 TeV range can exceed that, so raise them before the list is
  // built.
  G4HadronicParameters::Instance()->SetMaxEnergy(C.maxEnergy);
  G4PhysListFactory factory;
  G4VModularPhysicsList* phys = factory.GetReferencePhysList(C.physicsList);
  if (!phys) {
    G4cerr << "Unknown physics list " << C.physicsList << G4endl;
    return 1;
  }
  phys->RegisterPhysics(new G4StepLimiterPhysics);
#ifdef ES_WITH_PYTHIA8
  if (C.pythia8Decays) phys->RegisterPhysics(new ExtDecayerPhysics);
#else
  C.pythia8Decays = false;
#endif
  if (!C.pythia8Decays)
    G4cout << "\n*** WARNING: charm/bottom hadrons use Geant4's built-in decay tables,\n"
              "*** which have NO semileptonic modes. D -> mu X will be missing.\n"
           << G4endl;
  rm->SetUserInitialization(phys);
  G4EmParameters::Instance()->SetMaxEnergy(C.maxEnergy);

  rm->SetUserInitialization(new DetectorConstruction);
  rm->SetUserInitialization(new ActionInitialization);

  // Extra EM processes that make opposite-sign muon pairs. These are OFF by
  // default in every reference list (G4EmExtraPhysics, PreInit commands).
  auto* ui = G4UImanager::GetUIpointer();
  auto b = [](bool v) { return G4String(v ? "true" : "false"); };
  ui->ApplyCommand("/physics_lists/em/MuonNuclear " + b(C.muonNuclear));
  ui->ApplyCommand("/physics_lists/em/MuonToMuons " + b(C.muonToMuMu));
  ui->ApplyCommand("/physics_lists/em/GammaToMuons " + b(C.gammaToMuMu));
  ui->ApplyCommand("/physics_lists/em/PositronToMuons " + b(C.positronToMuMu));

  if (!preMacro.empty()) ui->ApplyCommand("/control/execute " + preMacro);

  // ---- input (master thread, before workers start) -----------------------
  GenieReader::Get().Load(C.inputFile, C.inputFormat, C.treeName, C.firstEntry, C.nEntries);
  const long nEvents = (long)GenieReader::Get().Size();
  if (nEvents == 0) {
    G4cerr << "No events to process." << G4endl;
    return 1;
  }

  rm->Initialize();
  if (!postMacro.empty()) ui->ApplyCommand("/control/execute " + postMacro);
  C.Print();
  ui->ApplyCommand("/run/printProgress " + std::to_string(std::max(1L, nEvents / 20)));

  rm->BeamOn((G4int)nEvents);
  delete rm;
  return 0;
}
