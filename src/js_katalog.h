// js_katalog.h - Verzeichnis aller SkeletalMeshes und AnimSequences mit ihrem Skelett
// Aufbau einmal (parallel, ~20 s), danach aus der Cache-Datei.
#pragma once
#include "js_bp.h"
#include <functional>
#include <set>

namespace js {

enum Kategorie { K_Cal = 0, K_Figuren = 1, K_Gegenstaende = 2, K_Welt = 3, K_Alle = 4, K_Anzahl = 5 };

struct MeshEintrag {
    std::string file;       // SwGame/Content/...uasset
    std::string name;       // Dateiname ohne Endung
    std::string gruppe;     // Ordner relativ zu Content
    std::string skeleton;   // /Game/...Skeleton
    int kategorie = K_Welt;
};

struct AnimEintrag {
    std::string file, name, gruppe, skeleton;
    int frames = 0;
    float laenge = 0;
    bool additiv = false;
};

// Eine Figur, wie das Spiel sie aus einem Blueprint zusammensetzt
struct FigurEintrag {
    std::string file, name, gruppe;   // name ohne "BP_"
    std::vector<FigurTeil> teile;
    int kategorie = K_Figuren;
    // Gehoert in den Reiter "Characters": eine echte Figur (keine Einzelwaffe/Requisite) und
    // vollstaendig - Kopf, Haare und Koerper sind da (PruefeTeile)
    bool ganz = false;
};

class Katalog {
public:
    std::vector<FigurEintrag> figuren;
    std::vector<MeshEintrag> meshes;
    std::vector<AnimEintrag> anims;
    // cacheDatei leer = ohne Cache; fortschritt(fertig, gesamt) kommt aus Arbeitsthreads
    bool Baue(Game& g, const std::wstring& cacheDatei, std::string& err,
              const std::function<void(size_t, size_t)>& fortschritt = {});
    static std::string Gruppe(const std::string& file);
    static std::string Blatt(const std::string& file);
};

// ---- Eigene Clips einer Figur ----
// Figurenordner eines Pfads: "/Game/Characters/Hero/Rig/..." -> "characters/hero/",
// ".../Characters/Heads/Male/Maurice/Rig/..." -> "characters/heads/male/maurice/"; leer ausserhalb von Characters/.
std::string FigurOrdner(const std::string& pfad);
// Akteur einer Zwischensequenz: "Hero_rig_090_011000_COR_..." -> "hero", "bode_infiltration" -> "bode"
std::string ClipAkteur(const std::string& clipName);
// Was einer Figur gehoert: ihr Ordner und eng verwandte ("o:characters/hero/"), Namensschluessel
// ("k:hero") fuer Zwischensequenz-Clips; "wo:"/"wk:" = Ordner fremder Teile, nur als Rueckfall
std::vector<std::string> EigeneSchluessel(const std::string& blueprint, const std::vector<std::string>& meshes, const std::string& name);
// Gesichtsclips (Mundbewegungen, Mimik: Gesichtsskelett oder .../SG_GameplayFacialAnims/, .../Face/)
bool IstGesichtsClip(const AnimEintrag& a);
// Clips aus Zwischensequenzen (/Cinematics/)
bool IstZwischensequenz(const AnimEintrag& a);
struct EigeneClips {
    std::set<std::string> ordner, schluessel, skelette;   // alles klein
    // weit: auch die Ordner fremder Teile (fuer Figuren ohne eigene Clips)
    EigeneClips(const std::vector<std::string>& eigen, const std::vector<std::string>& skelette, bool weit = false);
    bool Passt(const AnimEintrag& a) const;
};

} // namespace js
