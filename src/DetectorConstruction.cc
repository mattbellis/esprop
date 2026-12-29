#include "DetectorConstruction.hh"

#include "Config.hh"

#include "G4Element.hh"
#include "G4IonisParamMat.hh"
#include "G4LogicalVolume.hh"
#include "G4Material.hh"
#include "G4NistManager.hh"
#include "G4Orb.hh"
#include "G4PVPlacement.hh"
#include "G4UnitsTable.hh"
#include "G4UserLimits.hh"

G4Material* DetectorConstruction::BuildMaterial() {
  const auto& C = Config::Get();
  auto* nist = G4NistManager::Instance();

  if (C.material == "StandardRock") {
    // PDG "standard rock": Z=11, A=22, rho=2.650 g/cm3, I=136.4 eV.
    // (Defined as a pseudo-element so EM physics sees <Z/A> = 0.5 exactly.)
    const G4double rho = (C.density > 0) ? C.density : 2.65 * g / cm3;
    auto* el = new G4Element("StdRockElement", "Sr*", 11., 22. * g / mole);
    auto* mat = new G4Material("StandardRock", rho, 1);
    mat->AddElement(el, 1);
    mat->GetIonisation()->SetMeanExcitationEnergy(136.4 * eV);
    return mat;
  }

  G4Material* mat = nist->FindOrBuildMaterial(C.material);
  if (!mat)
    G4Exception("DetectorConstruction", "ES010", FatalException,
                ("Unknown material " + C.material).c_str());
  if (C.density > 0)
    mat = nist->BuildMaterialWithNewDensity(C.material + "_custom", C.material, C.density);
  return mat;
}

G4VPhysicalVolume* DetectorConstruction::Construct() {
  const auto& C = Config::Get();
  G4Material* rock = BuildMaterial();
  G4cout << *rock << G4endl;

  auto* solid = new G4Orb("Rock", C.rockRadius);
  auto* logic = new G4LogicalVolume(solid, rock, "Rock");

  // Step cap: with steps <= sampleStep each grid point is bracketed by a step no
  // longer than the grid spacing, so linear interpolation of E(s) is good to one
  // cell even when the step ends in a large stochastic loss.
  if (C.limitSteps) logic->SetUserLimits(new G4UserLimits(C.sampleStep));

  return new G4PVPlacement(nullptr, {}, logic, "Rock", nullptr, false, 0, true);
}
