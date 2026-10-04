// js_katalog.h - Verzeichnis aller SkeletalMeshes und AnimSequences mit ihrem Skelett
// Aufbau einmal (parallel, ~20 s), danach aus der Cache-Datei.
#pragma once
#include "js_bp.h"
#include <functional>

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

} // namespace js
