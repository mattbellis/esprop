// DetectorConstruction.hh -- a single sphere of rock that is also the world.
#ifndef ESPROP_DETECTORCONSTRUCTION_HH
#define ESPROP_DETECTORCONSTRUCTION_HH

#include "G4VUserDetectorConstruction.hh"

class G4Material;

class DetectorConstruction : public G4VUserDetectorConstruction {
 public:
  G4VPhysicalVolume* Construct() override;

 private:
  G4Material* BuildMaterial();
};

#endif
