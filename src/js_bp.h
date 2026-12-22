// js_bp.h - Figuren so zusammensetzen, wie das Spiel sie baut
//
// Ein Figuren-Blueprint (BP_Merrin, BP_Hero ...) hat:
//   * CharacterMesh0 (RsActorSkeletalMeshComponent): Grundmesh + DefaultCustomizationsAssets
//   * weitere SkeletalMeshComponents (face_GEN_VARIABLE ...), manche versteckt (IK-Hilfen,
//     Kamera-Rig, Umhang fuer Zwischensequenzen)
//   * RsCustomizationPiece-Datenassets: CustomizationRig = Mesh (Haare, Hemd, Hose ...)
//   * SCS_Node-Eintraege: an welchem Socket eine Komponente haengt (Waffe: r_hand_blasterAttachSocket)
// Kind-Blueprints erben vom Eltern-Blueprint (CDO-Vorlage) und ueberschreiben Komponenten.
#pragma once
#include "js_zen.h"

namespace js {

struct FigurTeil {
    std::string mesh;                         // /Game/... (Paketname)
    std::vector<std::string> materialien;     // Override je Materialslot ("" = keins)
    std::string quelle;                       // Komponente bzw. Customization-Asset
    // An einem Socket des Hauptmeshes (Waffe in der Hand); sonst leer = Leader-Pose ueber Knochennamen
    std::string slot;                         // Customization-Slot ("Head", "Hair" ...) bzw. "face"-Komponente -> "Head"
    std::string socket;
    float relRot[4] = { 0, 0, 0, 1 }, relPos[3] = { 0, 0, 0 }, relScale[3] = { 1, 1, 1 };
};

// bp: Paketname "/Game/..." oder Datei "SwGame/Content/...uasset".
// laden=false: nur Schnellaufloesung (threadsicher, fuer den Katalog)
bool LoeseBlueprint(Game& g, const std::string& bp, std::vector<FigurTeil>& teile, std::string* log = nullptr, bool laden = false);

// Ein RsCustomizationPiece lesen: Mesh (CustomizationRig), Slot (ohne "ECustomizationSlot::E...Slot"),
// Materialien der ersten Farbvariante
// slots: alle belegten Slots; altTags: AltMeshTags ("Customization.Hero.Shirt.DefaultB" - die Jacke
// waehlt damit die passende Hemd-/Hosenvariante darunter)
bool LiesCustomization(Game& g, const std::string& da, FigurTeil& teil, bool laden = false,
                       std::vector<std::string>* slots = nullptr, std::vector<std::string>* altTags = nullptr);

// UE FRotator (Pitch, Yaw, Roll in Grad) -> Quaternion x y z w
void RotatorZuQuat(const double pyr[3], float q[4]);

} // namespace js
