// ============================================================
//  Jedi Survivor Import - Plugin-Kopf
//
//  Figuren und Animationen aus Star Wars Jedi: Survivor direkt aus
//  den Spielcontainern (SwGame\Content\Paks\*.utoc/.ucas) nach
//  3ds Max: Skelett, Meshes (mehrere Teile zu einer Figur), Skin,
//  Materialien, Animationen.
//
//  Der Leser (js_*.h) ist derselbe, den jsdump.exe benutzt.
// ============================================================
#pragma once

#include "js_katalog.h"
#include "js_figur.h"
#include "js_anim.h"

#include <max.h>
#include <iparamb2.h>
#include <impexp.h>
#include <istdplug.h>

#include <string>
#include <vector>

#define JSIMPORT_VERSION      10
#define JSIMPORT_VERSION_STR  _T("0.1.0")

// Einmalig gezogen, nie wieder aendern.
#define JSIMPORT_SCENE_CLASS_ID  Class_ID(0x5d3a91c7, 0x13e84b2f)
#define JSIMPORT_FP_ID           Interface_ID(0x2f6c0d84, 0x7a51e39b)

namespace jsi {

// Ablage: %LOCALAPPDATA%\JSImport (Einstellungen, Protokoll, Katalog, Texturen)
std::wstring Ablage();
std::wstring LiesEinstellung(const std::wstring& schluessel);
void SchreibeEinstellung(const std::wstring& schluessel, const std::wstring& wert);

void LogNeu(const char* titel);
void Log(const char* format, ...);

std::wstring Breit(const std::string& s);
std::string Utf8(const std::wstring& w);

// Spiel laden (Container + Katalog), einmal je Ordner.
bool IstSpielordner(const std::wstring& o);
std::wstring SucheSpiel();
bool Spiel(const std::wstring& ordner, js::Game*& game, const js::Katalog*& katalog, std::string& fehler);

struct ImportOptionen {
    bool texturen = true;
    bool normalMaps = true;
    bool skin = true;
    std::string blueprint;   // Herkunft der Figur (fuer "Own clips" im Animationsfenster)
    bool einMesh = false;    // alle Teile einer Figur zu einem Mesh vereinen (Reiter Characters)
    float versatzX = 0.0f;   // cm (UE-Raum), damit mehrere Figuren nebeneinander stehen
};

// Mehrere SkeletalMeshes als eine Figur importieren (Pfade "SwGame/Content/...uasset").
bool ImportiereFigur(js::Game& g, const std::vector<std::string>& teile, const ImportOptionen& o, std::wstring& bericht);
// Wie das Spiel sie zusammensetzt (Blueprint): Teile mit ersetzten Materialien, name = Figurenname
bool ImportiereFigur(js::Game& g, const std::vector<js::FigurTeil>& teile, const std::string& name, const ImportOptionen& o,
                     std::wstring& bericht);

// Eine importierte Figur in der Szene (alle Knoten tragen dieselbe js_id).
struct SzenenFigur {
    std::string id, name;
    std::vector<std::string> skelette;
    std::vector<std::string> eigen;   // js::EigeneSchluessel - leer bei Figuren aelterer Fassungen
    size_t knochen = 0;
};
std::vector<SzenenFigur> FigurenInSzene();

struct Sequenz {
    std::string name;
    int start = 0, ende = 0;
};

bool WendeAnimationAn(js::Game& g, const std::string& animPfad, bool wurzelBewegung, const std::string& id, std::wstring& bericht);
bool WendeFolgeAn(js::Game& g, const std::vector<std::string>& pfade, int abstand, bool notiz, bool wurzelBewegung,
                  const std::string& id, std::vector<Sequenz>& plan, std::wstring& bericht);
bool LiesSequenzen(std::vector<Sequenz>& aus);
void ZeigeBereich(int startBild, int endeBild);

uint32_t ThemeFarbe(int welche);

int OeffneFenster();
int OeffneAnimFenster(HWND eltern = nullptr);

// Selbsttest: Ist JSIMPORT_TESTFOTO=<datei ohne Endung> gesetzt, zeichnen sich die Fenster nach
// 4 s ueber PrintWindow selbst in <datei>_<name>.png und schliessen sich (nur das Fenster selbst,
// nichts vom Bildschirm dahinter).
constexpr UINT_PTR kTestFotoTimer = 0x4A53;
void TestFotoStarten(HWND h);
bool TestFotoMachen(HWND h, const wchar_t* name);

int ImportiereEingang(const MCHAR* pfad, BOOL ohneRueckfragen);

} // namespace jsi
