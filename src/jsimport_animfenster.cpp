// ============================================================
//  Jedi Import - das Animationsfenster (modal)
//
//  Es laedt das Spiel der gewaehlten Figur (js_spiel: Fallen Order oder
//  Survivor), ohne Figur das oben im Figurenfenster gewaehlte.
//
//  Aufbau wie beim SWBF2/TFU2 Import: oben Figur, Auswahl und Suche,
//  dann die Clipliste mit Kopfzeile (virtuell, LBS_NODATA),
//  Statuszeile, Sequenzen der Zeitleiste und unten Abstand, Notizspur,
//  Wurzelbewegung, "Load all to timeline", "Load", "Close".
//
//  Show:
//    Own clips      nur die Clips der Figur selbst: ihr Characters/<Name>-Ordner und
//                   ihre Zwischensequenz-Clips ("Hero_rig_..." fuer Cal), js::EigeneClips.
//                   Hat eine Figur keine eigenen (Toa), die Ordner ihrer Koerperteile.
//    Same skeleton  alle Clips, deren Skelett eines der Figurenteile ist (auch die
//                   anderer Figuren mit demselben Skelett, z.B. Cere-Clips bei Cal)
//    All            ohne Filter
//    Favorites      nur die Favoriten (Stern). Voreingetragen: Cals Laufzyklen mit und
//                   ohne Lichtschwert; "Favorite" setzt/entfernt den Stern am gewaehlten Clip.
//  Dazu die Schalter "Face" und "Cutscenes": Gesichts- und Zwischensequenz-Clips
//  (bei Cal ~5100 + ~2000 von 11285) sind sonst ausgeblendet.
// ============================================================
#include "jsimport.h"
#include "jsimport_res.h"
#include "js_ui.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

extern HINSTANCE hInstance;

namespace jsi {

namespace {

const wchar_t* const kZeige[] = { L"Own clips", L"Same skeleton", L"All", L"Favorites" };
constexpr int kFavoriten = 3;

// Voreingetragene Favoriten fuer Cal. "basis|ueberlagerung" = Clip mit Schwerthaltung darueber.
// Gemischt wird wie in AB_Hero (js_misch.h): nur Oberkoerper bzw. Schwertarm mit den Knochenmasken
// des Spiels, die Beine bleiben der Laufzyklus. Gehen = hero_COMBAT_Walk, Laufen =
// hero_NAV_BASECombat, Sprint = hero_NAV_Sprint_F (Pruefung: jsdump addtest).
// Die Laufzyklen loopen nahtlos (Koerper < 1 Grad zwischen erstem und letztem Bild). Fuer den
// Doppelstab hat das Spiel keine Lauf-Ueberlagerung, nur Angriffe.
// "JKA ...": passend zu den Animationen der JKA-Humanoid-GLA, [BOTH_...] = Ziel dort.
struct Vorgabe { const char* datei; const wchar_t* titel; };
const Vorgabe kVorgaben[] = {
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Flat/Strafe_Navigation/Walk/hero_Walk_F.uasset",
      L"Walk forward" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Flat/Strafe_Navigation/Walk/hero_Walk_B.uasset",
      L"Walk backward" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Flat/Strafe_Navigation/Run/hero_NAV_Run_F.uasset",
      L"Run forward" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Flat/Strafe_Navigation/Run/hero_NAV_Run_B.uasset",
      L"Run backward" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Flat/Strafe_Navigation/Sprint/hero_NAV_Sprint_F.uasset",
      L"Sprint" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Walk/hero_COMBAT_Walk_F.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatWalk_Saber_ADD.uasset",
      L"Walk forward (lightsaber)" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Walk/hero_COMBAT_Walk_B.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatWalk_Saber_ADD.uasset",
      L"Walk backward (lightsaber)" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_BASECombat_F.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatRun_Saber_ADD.uasset",
      L"Run forward (lightsaber)" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_BASECombat_B.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatRun_Saber_ADD.uasset",
      L"Run backward (lightsaber)" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Flat/Strafe_Navigation/Sprint/hero_NAV_Sprint_F.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatSprint_Saber_ADD.uasset",
      L"Sprint (lightsaber)" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Walk/hero_COMBAT_Walk_F.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatWalk_Twin_ADD.uasset",
      L"Walk forward (dual lightsabers)" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Walk/hero_COMBAT_Walk_B.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatWalk_Twin_ADD.uasset",
      L"Walk backward (dual lightsabers)" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_BASECombat_F.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatRun_Twin_ADD.uasset",
      L"Run forward (dual lightsabers)" },
    { "SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_BASECombat_B.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatRun_Twin_ADD.uasset",
      L"Run backward (dual lightsabers)" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Flat/Strafe_Navigation/Sprint/hero_NAV_Sprint_F.uasset|SwGame/Content/Characters/Hero/Animation/zTarget/BaseStrafe/Base/hero_NAV_CombatSprint_Twin_ADD.uasset",
      L"Sprint (dual lightsabers)" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/PhaseDash/hero_NAV_PhaseDash_FwdAir_4m_R.uasset",
      L"JKA Force dash in the air, right foot  [BOTH_DASH_F]" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/PhaseDash/hero_NAV_PhaseDash_FwdAir_4m_L.uasset",
      L"JKA Force dash in the air, left foot  [BOTH_DASH_F]" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/PhaseDash/hero_NAV_PhaseDash_FwdAir_8m.uasset",
      L"JKA Force dash in the air, long" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/PhaseDash/hero_NAV_PhaseDash_FwdAir_Exit_R.uasset",
      L"JKA Force dash landing, right foot" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/PhaseDash/hero_NAV_PhaseDash_FwdAir_Exit_L.uasset",
      L"JKA Force dash landing, left foot" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/Hero_ATT_DashAttack_Saber_Air2Air.uasset",
      L"JKA Force dash attack, air to air" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/Hero_ATT_DashAttack_Saber_Air2Gnd.uasset",
      L"JKA Force dash attack, air to ground" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/Hero_ATT_DashAttack_Saber_U.uasset",
      L"JKA Force dash attack, upward" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/Wallrun_Rootmotion/hero_WallRun_Enter_R.uasset",
      L"JKA Wall run right, start" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/hero_NAV_Wallrun_R.uasset",
      L"JKA Wall run right  [BOTH_WALL_RUN_RIGHT]" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/Wallrun_Rootmotion/hero_Wall_JumpOFF_R.uasset",
      L"JKA Wall run right, jump off  [BOTH_WALL_RUN_RIGHT_FLIP]" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/Wallrun_Rootmotion/Hero_NAV_WallRunToWallGround_R.uasset",
      L"JKA Wall run right, stop  [BOTH_WALL_RUN_RIGHT_STOP]" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/Wallrun_Rootmotion/hero_WallRun_Enter_L.uasset",
      L"JKA Wall run left, start" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/hero_NAV_Wallrun_L.uasset",
      L"JKA Wall run left  [BOTH_WALL_RUN_LEFT]" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/Wallrun_Rootmotion/hero_Wall_JumpOFF_L.uasset",
      L"JKA Wall run left, jump off  [BOTH_WALL_RUN_LEFT_FLIP]" },
    { "SwGame/Content/Characters/Hero/Animation/WallScurry/Wallrun_Rootmotion/Hero_NAV_WallRunToWallGround_L.uasset",
      L"JKA Wall run left, stop  [BOTH_WALL_RUN_LEFT_STOP]" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Jump/ForceFlip/hero_ForceFlip_Right.uasset",
      L"JKA Flip right  [BOTH_WALL_FLIP_RIGHT]" },
    { "SwGame/Content/Characters/Hero/Animation/Navigation/Jump/ForceFlip/hero_ForceFlip_Left.uasset",
      L"JKA Flip left  [BOTH_WALL_FLIP_LEFT]" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Base/hero_ATT_Saber_01.uasset",
      L"JKA Single: attack combo 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Base/hero_ATT_Saber_02.uasset",
      L"JKA Single: attack combo 2" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Base/hero_ATT_Saber_03.uasset",
      L"JKA Single: attack combo 3" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Base/hero_ATT_Saber_01_L.uasset",
      L"JKA Single: attack left" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Base/hero_ATT_Saber_01_R.uasset",
      L"JKA Single: attack right" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Base/hero_ATT_Saber_01_B.uasset",
      L"JKA Single: attack back" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Base/hero_ATT_FocusSpin.uasset",
      L"JKA Single: spin attack" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/hero_ATT_Sprint.uasset",
      L"JKA Single: running attack" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Air/hero_ATT_Air_Saber_01.uasset",
      L"JKA Single: air attack 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Air/hero_ATT_Air_Saber_02.uasset",
      L"JKA Single: air attack 2" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Air/hero_ATT_Air_Saber_01_Land.uasset",
      L"JKA Single: air attack 1, landing" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/hero_ATT_ParryAttack_01.uasset",
      L"JKA Single: counter attack 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/hero_ATT_ParryAttack_02_Stab.uasset",
      L"JKA Single: counter attack, stab" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/hero_ATT_ParryAttack_03_DownStroke.uasset",
      L"JKA Single: counter attack, down stroke" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Special/hero_ATT_ParryAttack_04_UpStroke.uasset",
      L"JKA Single: counter attack, up stroke" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/hero_ATT_Twin_01.uasset",
      L"JKA Dual: attack combo 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/hero_ATT_Twin_02.uasset",
      L"JKA Dual: attack combo 2" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/hero_ATT_Twin_03.uasset",
      L"JKA Dual: attack combo 3" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/hero_ATT_Twin_04.uasset",
      L"JKA Dual: attack combo 4" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Hero_ATT_Twin_02_Alt.uasset",
      L"JKA Dual: attack combo 2 (alt)" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Hero_ATT_Twin_03_Alt.uasset",
      L"JKA Dual: attack combo 3 (alt)" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Hero_ATT_Twin_OverheadSpecial.uasset",
      L"JKA Dual: overhead special" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Hero_ATT_Twin_Sprint.uasset",
      L"JKA Dual: running attack" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Air/Hero_ATT_Twin_Air_01.uasset",
      L"JKA Dual: air attack 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Air/Hero_ATT_Twin_Air_02.uasset",
      L"JKA Dual: air attack 2" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Air/Hero_Twin_DFA.uasset",
      L"JKA Dual: jump attack down" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Special/hero_ATT_Twin_ParryAttack_01.uasset",
      L"JKA Dual: counter attack 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Twin/Special/hero_ATT_Twin_ParryAttack_02.uasset",
      L"JKA Dual: counter attack 2" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Base/hero_ATT_Staff_01.uasset",
      L"JKA Staff: attack combo 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Base/hero_ATT_Staff_02.uasset",
      L"JKA Staff: attack combo 2" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Base/hero_ATT_Staff_03.uasset",
      L"JKA Staff: attack combo 3" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Base/hero_ATT_Staff_04.uasset",
      L"JKA Staff: attack combo 4" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Base/hero_ATT_Staff_H01.uasset",
      L"JKA Staff: horizontal attack 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Base/hero_ATT_Staff_V01.uasset",
      L"JKA Staff: vertical attack 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Special/hero_ATT_Staff_Sprint.uasset",
      L"JKA Staff: running attack" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Special/hero_ATT_Staff_LauncherSpecial.uasset",
      L"JKA Staff: launcher" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Air/hero_ATT_Air_Staff_01.uasset",
      L"JKA Staff: air attack 1" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Air/hero_ATT_Air_Staff_02.uasset",
      L"JKA Staff: air attack 2" },
    { "SwGame/Content/Characters/Hero/Animation/Combat/Attacks/Staff/Air/Hero_Staff_DFA.uasset",
      L"JKA Staff: jump attack down" },
};

std::wstring VorgabeTitel(const std::string& datei) {
    for (const Vorgabe& v : kVorgaben) if (_stricmp(v.datei, datei.c_str()) == 0) return v.titel;
    return std::wstring();
}

struct Fenster {
    HWND h = nullptr;
    jsui::Palette pal;
    HFONT fontNormal = nullptr, fontFett = nullptr;
    int zeilenHoehe = 16;
    js::Game* game = nullptr;
    const js::Katalog* katalog = nullptr;
    int spiel = 0;   // geladenes Spiel (1 Fallen Order, 2 Survivor), 0 = keins
    std::vector<SzenenFigur> figuren;
    int figurWahl = -1;
    int zeige = 0;
    std::vector<size_t> sichtbar;
    std::vector<Sequenz> sequenzen;
    bool notiz = true;
    bool gesicht = false;    // Gesichtsclips zeigen
    bool szenen = false;     // Zwischensequenz-Clips zeigen
    std::vector<std::string> favoriten;      // Dateipfade in der Reihenfolge des Eintragens
    std::set<std::string> favoritKlein;      // dieselben, klein
    std::vector<js::AnimEintrag> virtuell;   // "basis|ueberlagerung" - Index ab anims.size()
    bool wurzel = true;
    std::wstring status;
    bool statusFehler = false;
};

Fenster* Zustand(HWND h) { return reinterpret_cast<Fenster*>(GetWindowLongPtrW(h, GWLP_USERDATA)); }

void Status(Fenster& f, const std::wstring& t, bool fehler = false) {
    f.status = t;
    f.statusFehler = fehler;
    InvalidateRect(GetDlgItem(f.h, IDC_A_STATUS), nullptr, FALSE);
    UpdateWindow(GetDlgItem(f.h, IDC_A_STATUS));
}

std::vector<std::string> Suchwoerter(HWND h) {
    wchar_t puffer[512] = {};
    GetDlgItemTextW(h, IDC_A_SUCHE, puffer, 512);
    const std::string s = js::Lower(Utf8(puffer));
    std::vector<std::string> woerter;
    std::string wort;
    for (char c : s) {
        if (c == ' ' || c == '\t') { if (!wort.empty()) { woerter.push_back(wort); wort.clear(); } }
        else wort += c;
    }
    if (!wort.empty()) woerter.push_back(wort);
    return woerter;
}

// Je Spiel eine Liste: "Favoriten" (Survivor) bzw. "FavoritenFO" (Fallen Order).
std::wstring FavoritenSchluessel(int spiel) { return spiel == 1 ? L"FavoritenFO" : L"Favoriten"; }

// Einstellung "Favoriten": Pfade mit ";" getrennt. Fehlt sie, gelten die Vorgaben; "-" = bewusst leer.
// Fallen Order hat dieselben Pfade fuer Cal, aber nicht alle Clips (38 der 72): nur die, deren
// Teile es im Katalog gibt.
void LadeFavoriten(Fenster& f) {
    f.favoriten.clear();
    f.favoritKlein.clear();
    const std::string s = Utf8(LiesEinstellung(FavoritenSchluessel(f.spiel)));
    if (s.empty()) {
        std::set<std::string> da;
        if (f.katalog != nullptr) for (const js::AnimEintrag& a : f.katalog->anims) da.insert(js::Lower(a.file));
        for (const Vorgabe& v : kVorgaben) {
            const std::string d = v.datei;
            const size_t trenn = d.find('|');
            const bool vorhanden = da.count(js::Lower(d.substr(0, trenn))) != 0 &&
                                   (trenn == std::string::npos || da.count(js::Lower(d.substr(trenn + 1))) != 0);
            if (vorhanden) f.favoriten.push_back(d);
        }
    } else {
        size_t p = 0;
        while (p < s.size()) {
            size_t e = s.find(';', p);
            if (e == std::string::npos) e = s.size();
            if (e > p && s.substr(p, e - p) != "-") f.favoriten.push_back(s.substr(p, e - p));
            p = e + 1;
        }
    }
    for (const std::string& d : f.favoriten) f.favoritKlein.insert(js::Lower(d));
}

void SpeichereFavoriten(const Fenster& f) {
    std::string s;
    for (const std::string& d : f.favoriten) s += (s.empty() ? "" : ";") + d;
    SchreibeEinstellung(FavoritenSchluessel(f.spiel), s.empty() ? std::wstring(L"-") : Breit(s));
}

bool IstFavorit(const Fenster& f, const js::AnimEintrag& a) { return f.favoritKlein.count(js::Lower(a.file)) != 0; }

// Listeneintrag i: Katalogclip oder virtueller Clip (mit Ueberlagerung)
const js::AnimEintrag& ClipBei(const Fenster& f, size_t i) {
    const size_t n = f.katalog->anims.size();
    return i < n ? f.katalog->anims[i] : f.virtuell[i - n];
}

const SzenenFigur* GewaehlteFigur(const Fenster& f) {
    return (f.figurWahl >= 0 && static_cast<size_t>(f.figurWahl) < f.figuren.size()) ? &f.figuren[static_cast<size_t>(f.figurWahl)] : nullptr;
}

// Spiel der gewaehlten Figur laden (ohne Figur: das aktive Spiel). Liefert false, wenn keins da ist.
bool LadeSpiel(Fenster& f) {
    const SzenenFigur* sf = GewaehlteFigur(f);
    const int nr = sf != nullptr ? sf->spiel : AktivesSpiel();
    if (nr == f.spiel && f.katalog != nullptr) return true;
    std::string fehler;
    HCURSOR alt = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    const bool ok = SpielNr(nr, f.game, f.katalog, fehler);
    SetCursor(alt);
    if (!ok) {
        f.game = nullptr;
        f.katalog = nullptr;
        f.spiel = 0;
        f.sichtbar.clear();
        SendDlgItemMessageW(f.h, IDC_A_LISTE, LB_SETCOUNT, 0, 0);
        Status(f, std::wstring(L"No folder for ") + SpielName(nr) +
                      L" yet - open the character window (Import Jedi character), switch to " + SpielKurz(nr) + L" and pick the game folder.",
               true);
        return false;
    }
    f.spiel = nr;
    LadeFavoriten(f);
    return true;
}

// ------------------------------------------------------------
//  Liste fuellen
// ------------------------------------------------------------
void Fuelle(Fenster& f) {
    HWND lb = GetDlgItem(f.h, IDC_A_LISTE);
    f.sichtbar.clear();
    std::wstring hinweis;
    if (f.katalog != nullptr) {
        const std::vector<std::string> woerter = Suchwoerter(f.h);
        const SzenenFigur* sf = GewaehlteFigur(f);
        int zeige = f.zeige;
        if (zeige != 2 && zeige != kFavoriten && sf == nullptr) {
            zeige = 2;
            hinweis = L"No Jedi character in the scene - showing all clips. Import a character first.";
        }
        const std::vector<std::string> keine;
        js::EigeneClips eigene(sf ? sf->eigen : keine, sf ? sf->skelette : keine);
        const auto& anims = f.katalog->anims;
        size_t ausgeblendet = 0;
        if (zeige == 0 && sf != nullptr) {
            if (sf->eigen.empty()) {
                // Figur aus einer aelteren Fassung: ohne Schluessel geht nur das Skelett
                zeige = 1;
                hinweis = L"Character imported with an older version - showing clips of the same skeleton.";
            } else if (std::none_of(anims.begin(), anims.end(), [&](const js::AnimEintrag& a) { return eigene.Passt(a); })) {
                eigene = js::EigeneClips(sf->eigen, sf->skelette, true);
                hinweis = L"No clips of its own - showing the clips of its body parts.";
            }
        }
        // Favoriten in ihrer eigenen Reihenfolge, ohne Face/Cutscene-Filter (bewusst gewaehlt);
        // mit Figur nur die, die zu ihr passen (eigene Clips oder dasselbe Skelett)
        std::vector<size_t> reihe;
        f.virtuell.clear();
        if (zeige == kFavoriten) {
            for (const std::string& d : f.favoriten) {
                const size_t trenn = d.find('|');
                const std::string basis = d.substr(0, trenn);
                for (size_t i = 0; i < anims.size(); ++i)
                    if (_stricmp(anims[i].file.c_str(), basis.c_str()) == 0) {
                        if (sf != nullptr && !eigene.Passt(anims[i]) && !eigene.skelette.count(js::Lower(anims[i].skeleton))) break;
                        if (trenn == std::string::npos) { reihe.push_back(i); break; }
                        js::AnimEintrag v = anims[i];
                        v.file = d;
                        v.name += " + " + js::Katalog::Blatt(d.substr(trenn + 1));
                        reihe.push_back(anims.size() + f.virtuell.size());
                        f.virtuell.push_back(v);
                        break;
                    }
            }
        } else {
            reihe.resize(anims.size());
            for (size_t i = 0; i < anims.size(); ++i) reihe[i] = i;
        }
        for (size_t i : reihe) {
            const js::AnimEintrag& a = ClipBei(f, i);
            if (zeige == 0 && !eigene.Passt(a)) continue;
            if (zeige == 1 && !eigene.skelette.count(js::Lower(a.skeleton))) continue;
            if (zeige != kFavoriten && ((!f.gesicht && js::IstGesichtsClip(a)) || (!f.szenen && js::IstZwischensequenz(a)))) { ++ausgeblendet; continue; }
            const std::string k = js::Lower(a.file + " " + Utf8(VorgabeTitel(a.file)));
            bool alle = true;
            for (const std::string& w : woerter) if (k.find(w) == std::string::npos) { alle = false; break; }
            if (alle) f.sichtbar.push_back(i);
        }
        if (ausgeblendet > 0) {
            const std::wstring w = std::to_wstring(ausgeblendet) + L" face/cutscene clips hidden";
            hinweis = hinweis.empty() ? w : hinweis + L"  ·  " + w;
        }
    }
    SendMessageW(lb, WM_SETREDRAW, FALSE, 0);
    SendMessageW(lb, LB_SETCOUNT, static_cast<WPARAM>(f.sichtbar.size()), 0);
    SendMessageW(lb, LB_SETCURSEL, static_cast<WPARAM>(-1), 0);
    SendMessageW(lb, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lb, nullptr, TRUE);
    InvalidateRect(GetDlgItem(f.h, IDC_A_KOPF), nullptr, FALSE);
    if (f.katalog != nullptr) {
        std::wstring t = std::to_wstring(f.sichtbar.size()) + L" clips";
        if (const SzenenFigur* sf = GewaehlteFigur(f)) t += L" for " + Breit(sf->name);
        if (!hinweis.empty()) t += L"  ·  " + hinweis;
        Status(f, t);
    }
}

void FuelleFiguren(Fenster& f) {
    std::string vorher;
    if (const SzenenFigur* sf = GewaehlteFigur(f)) vorher = sf->id;
    f.figuren = FigurenInSzene();
    HWND c = GetDlgItem(f.h, IDC_A_FIGUR);
    SendMessageW(c, CB_RESETCONTENT, 0, 0);
    f.figurWahl = -1;
    if (f.figuren.empty()) {
        SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(no Jedi character in the scene)"));
        SendMessageW(c, CB_SETCURSEL, 0, 0);
        return;
    }
    for (size_t i = 0; i < f.figuren.size(); ++i) {
        const std::wstring t = Breit(f.figuren[i].name) + L"  (" + std::to_wstring(f.figuren[i].knochen) + L" bones, " +
                               SpielKurz(f.figuren[i].spiel) + L")";
        SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t.c_str()));
        if (!vorher.empty() && f.figuren[i].id == vorher) f.figurWahl = static_cast<int>(i);
    }
    if (f.figurWahl < 0) f.figurWahl = 0;
    SendMessageW(c, CB_SETCURSEL, static_cast<WPARAM>(f.figurWahl), 0);
}

void FuelleSequenzen(Fenster& f) {
    HWND c = GetDlgItem(f.h, IDC_A_SEQUENZ);
    SendMessageW(c, CB_RESETCONTENT, 0, 0);
    if (f.sequenzen.empty()) {
        SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(no sequences - use \"Load all to timeline\")"));
        SendMessageW(c, CB_SETCURSEL, 0, 0);
        EnableWindow(c, FALSE);
        return;
    }
    int ende = 0;
    for (const Sequenz& s : f.sequenzen) ende = std::max(ende, s.ende);
    const std::wstring alle = L"Whole timeline  (0 - " + std::to_wstring(ende) + L")";
    SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(alle.c_str()));
    for (size_t i = 0; i < f.sequenzen.size(); ++i) {
        const Sequenz& s = f.sequenzen[i];
        const std::wstring t = std::to_wstring(i + 1) + L"   " + Breit(s.name) + L"  (" + std::to_wstring(s.start) + L" - " +
                               std::to_wstring(s.ende) + L")";
        SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t.c_str()));
    }
    SendMessageW(c, CB_SETCURSEL, 0, 0);
    EnableWindow(c, TRUE);
}

void ZeigeSequenz(Fenster& f) {
    if (f.sequenzen.empty()) return;
    const LRESULT i = SendDlgItemMessageW(f.h, IDC_A_SEQUENZ, CB_GETCURSEL, 0, 0);
    if (i == CB_ERR) return;
    if (i == 0) {
        int ende = 0;
        for (const Sequenz& s : f.sequenzen) ende = std::max(ende, s.ende);
        ZeigeBereich(0, ende);
        return;
    }
    const Sequenz& s = f.sequenzen[static_cast<size_t>(i - 1)];
    ZeigeBereich(s.start, s.ende);
    Status(f, L"Sequence " + std::to_wstring(i) + L": " + Breit(s.name) + L"  (" + std::to_wstring(s.start) + L" - " +
                  std::to_wstring(s.ende) + L")");
}

// ------------------------------------------------------------
//  Laden
// ------------------------------------------------------------
std::string FigurId(const Fenster& f) {
    const SzenenFigur* sf = GewaehlteFigur(f);
    return sf ? sf->id : std::string();
}

void Laden(Fenster& f) {
    if (f.katalog == nullptr || f.game == nullptr) return;
    const LRESULT sel = SendDlgItemMessageW(f.h, IDC_A_LISTE, LB_GETCURSEL, 0, 0);
    if (sel == LB_ERR || static_cast<size_t>(sel) >= f.sichtbar.size()) { Status(f, L"Select a clip first."); return; }
    const js::AnimEintrag& a = ClipBei(f, f.sichtbar[static_cast<size_t>(sel)]);
    std::wstring bericht;
    HCURSOR alt = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    const bool ok = WendeAnimationAn(*f.game, a.file, f.wurzel, FigurId(f), bericht);
    SetCursor(alt);
    Status(f, bericht, !ok);
    if (ok) {
        f.sequenzen.clear();
        FuelleSequenzen(f);
    }
}

void AlleLaden(Fenster& f) {
    if (f.katalog == nullptr || f.game == nullptr) return;
    if (f.sichtbar.empty()) { Status(f, L"No clips in the list."); return; }
    BOOL ok = FALSE;
    int abstand = static_cast<int>(GetDlgItemInt(f.h, IDC_A_ABSTAND, &ok, FALSE));
    if (!ok || abstand < 0) abstand = 10;
    abstand = std::min(abstand, 1000);
    if (f.sichtbar.size() > 50) {
        const SzenenFigur* sf = GewaehlteFigur(f);
        wchar_t frage[400];
        swprintf(frage, 400, L"Load %zu clips one after another onto %ls (gap %d frames)?\n\nThe timeline starts at frame 0 with the bind pose.",
                 f.sichtbar.size(), sf ? Breit(sf->name).c_str() : L"the skeleton", abstand);
        if (MessageBoxW(f.h, frage, L"Jedi Animations", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    }
    std::vector<std::string> pfade;
    for (size_t i : f.sichtbar) pfade.push_back(ClipBei(f, i).file);
    SchreibeEinstellung(L"Abstand", std::to_wstring(abstand));
    Status(f, L"Setting keys for " + std::to_wstring(pfade.size()) + L" clips… (Esc cancels)");
    HCURSOR alt = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    std::wstring bericht;
    std::vector<Sequenz> plan;
    const bool gut = WendeFolgeAn(*f.game, pfade, abstand, f.notiz, f.wurzel, FigurId(f), plan, bericht);
    SetCursor(alt);
    Status(f, bericht, !gut);
    if (gut) {
        f.sequenzen = plan;
        FuelleSequenzen(f);
    }
}

// ------------------------------------------------------------
//  Zeichnen
// ------------------------------------------------------------
struct Spalten { int name, bilder, ordner, ende; };

Spalten SpaltenFuer(const RECT& r, int rand) {
    const int b = static_cast<int>(r.right - r.left) - 2 * rand;
    Spalten s{};
    s.name = r.left + rand;
    s.ordner = r.left + rand + b * 52 / 100;
    s.bilder = s.ordner - b * 10 / 100;
    s.ende = r.right - rand;
    return s;
}

void Text(HDC dc, const std::wstring& t, int links, int rechts, const RECT& r, UINT ausrichtung) {
    RECT z = { links, r.top, rechts, r.bottom };
    DrawTextW(dc, t.c_str(), -1, &z, ausrichtung | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

void ZeichneKopf(const Fenster& f, const DRAWITEMSTRUCT& d) {
    HDC dc = d.hDC;
    const RECT r = d.rcItem;
    FillRect(dc, &r, f.pal.pinselGrund);
    const int rand = std::max(4, f.zeilenHoehe / 3);
    const Spalten s = SpaltenFuer(r, rand);
    HGDIOBJ alt = SelectObject(dc, f.fontFett != nullptr ? f.fontFett : f.fontNormal);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, f.pal.dim);
    Text(dc, L"Name", s.name, s.bilder - rand, r, DT_LEFT);
    Text(dc, L"Frames", s.bilder, s.ordner - 2 * rand, r, DT_RIGHT);
    Text(dc, L"Folder", s.ordner, s.ende, r, DT_LEFT);
    SelectObject(dc, alt);
}

void ZeichneZeile(const Fenster& f, const DRAWITEMSTRUCT& d) {
    HDC dc = d.hDC;
    const RECT r = d.rcItem;
    const bool sel = (d.itemState & ODS_SELECTED) != 0;
    HBRUSH hg = CreateSolidBrush(sel ? f.pal.auswahl : f.pal.feld);
    FillRect(dc, &r, hg);
    DeleteObject(hg);
    if (f.katalog == nullptr || d.itemID == static_cast<UINT>(-1) || d.itemID >= f.sichtbar.size()) return;
    const js::AnimEintrag& a = ClipBei(f, f.sichtbar[d.itemID]);
    const int rand = std::max(4, f.zeilenHoehe / 3);
    const Spalten s = SpaltenFuer(r, rand);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ alt = SelectObject(dc, f.fontNormal);
    SetTextColor(dc, sel ? f.pal.auswahlText : f.pal.feldText);
    std::wstring name = Breit(a.name) + (a.additiv ? L"  (additive)" : L"");
    const std::wstring titel = VorgabeTitel(a.file);
    if (!titel.empty()) name = titel + L"   \u00b7   " + name;
    if (IstFavorit(f, a)) name = L"\u2605 " + name;
    Text(dc, name, s.name, s.bilder - rand, r, DT_LEFT);
    SetTextColor(dc, sel ? f.pal.auswahlDim : f.pal.feldDim);
    Text(dc, a.frames > 0 ? std::to_wstring(a.frames) : std::wstring(L"-"), s.bilder, s.ordner - 2 * rand, r, DT_RIGHT);
    Text(dc, Breit(a.gruppe), s.ordner, s.ende, r, DT_LEFT);
    SelectObject(dc, alt);
    if (!sel) jsui::Trennlinie(f.pal, dc, r, rand);
}

INT_PTR Verarbeite(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Fenster* f = Zustand(h);
    switch (msg) {
    case WM_INITDIALOG: {
        f = reinterpret_cast<Fenster*>(lp);
        f->h = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(f));
        f->pal.Baue(&ThemeFarbe);
        f->fontNormal = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0));
        LOGFONTW lf{};
        if (f->fontNormal != nullptr && GetObjectW(f->fontNormal, sizeof(lf), &lf) == sizeof(lf)) {
            lf.lfWeight = FW_SEMIBOLD;
            f->fontFett = CreateFontIndirectW(&lf);
        }
        f->zeilenHoehe = jsui::ZeilenHoehe(h);
        jsui::DunkleTitelleiste(h, f->pal.dunkel);
        if (f->pal.dunkel) {
            SetWindowTheme(GetDlgItem(h, IDC_A_LISTE), L"DarkMode_Explorer", nullptr);
            for (int id : { IDC_A_FIGUR, IDC_A_ZEIGE, IDC_A_SEQUENZ }) SetWindowTheme(GetDlgItem(h, id), L"DarkMode_CFD", nullptr);
        }
        SendDlgItemMessageW(h, IDC_A_LISTE, LB_SETITEMHEIGHT, 0, f->zeilenHoehe + 6);
        SetWindowTextW(h, (std::wstring(L"Jedi Animations ") + JSIMPORT_VERSION_STR).c_str());
        const std::wstring abstand = LiesEinstellung(L"Abstand");
        SetDlgItemInt(h, IDC_A_ABSTAND, abstand.empty() ? 10 : static_cast<UINT>(_wtoi(abstand.c_str())), FALSE);
        f->notiz = LiesEinstellung(L"Notizspur") != L"0";
        f->wurzel = LiesEinstellung(L"Wurzelbewegung") != L"0";
        f->gesicht = LiesEinstellung(L"Gesichtsclips") == L"1";
        f->szenen = LiesEinstellung(L"Zwischensequenzen") == L"1";
        f->zeige = std::clamp(_wtoi(LiesEinstellung(L"Zeige").c_str()), 0, kFavoriten);
        {
            // Selbsttest: Anzeige vorgeben, ohne die Einstellung zu aendern
            wchar_t z[8] = {};
            if (GetEnvironmentVariableW(L"JSIMPORT_TESTZEIGE", z, 8) > 0) f->zeige = std::clamp(_wtoi(z), 0, kFavoriten);
        }
        SetDlgItemTextW(h, IDC_A_FAVORIT, L"\u2605 Favorite");
        for (const wchar_t* t : kZeige) SendDlgItemMessageW(h, IDC_A_ZEIGE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t));
        SendDlgItemMessageW(h, IDC_A_ZEIGE, CB_SETCURSEL, static_cast<WPARAM>(f->zeige), 0);
        SendDlgItemMessageW(h, IDC_A_SUCHE, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"e.g.  idle  or  saber"));
        LiesSequenzen(f->sequenzen);
        FuelleSequenzen(*f);
        FuelleFiguren(*f);
        if (LadeSpiel(*f)) Fuelle(*f);
        TestFotoStarten(h);
        return TRUE;
    }
    case WM_TIMER:
        if (f != nullptr && wp == kTestFotoTimer) {
            SendDlgItemMessageW(h, IDC_A_LISTE, LB_SETCURSEL, 0, 0);
            UpdateWindow(h);
            TestFotoMachen(h, L"animationen");
            EndDialog(h, 1);
        }
        return TRUE;
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* m = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
        const int zh = (f != nullptr) ? f->zeilenHoehe : jsui::ZeilenHoehe(h);
        m->itemHeight = static_cast<UINT>(m->CtlType == ODT_COMBOBOX ? zh + 4 : zh + 6);
        return TRUE;
    }
    case WM_DRAWITEM: {
        if (f == nullptr) break;
        const DRAWITEMSTRUCT* d = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
        switch (d->CtlID) {
        case IDC_A_LISTE: ZeichneZeile(*f, *d); return TRUE;
        case IDC_A_KOPF: ZeichneKopf(*f, *d); return TRUE;
        case IDC_A_STATUS: jsui::ZeichneStatus(f->pal, f->fontNormal, *d, f->status, f->statusFehler); return TRUE;
        case IDC_A_FIGUR:
        case IDC_A_ZEIGE:
        case IDC_A_SEQUENZ: jsui::ZeichneAuswahlfeld(f->pal, f->fontNormal, *d); return TRUE;
        case IDC_A_NOTIZ: jsui::ZeichneKnopf(f->pal, f->fontNormal, *d, f->notiz); return TRUE;
        case IDC_A_WURZEL: jsui::ZeichneKnopf(f->pal, f->fontNormal, *d, f->wurzel); return TRUE;
        case IDC_A_GESICHT: jsui::ZeichneKnopf(f->pal, f->fontNormal, *d, f->gesicht); return TRUE;
        case IDC_A_FAVORIT: jsui::ZeichneKnopf(f->pal, f->fontNormal, *d, false); return TRUE;
        case IDC_A_SZENEN: jsui::ZeichneKnopf(f->pal, f->fontNormal, *d, f->szenen); return TRUE;
        case IDC_A_LADEN: jsui::ZeichneKnopf(f->pal, f->fontNormal, *d, true); return TRUE;
        default: jsui::ZeichneKnopf(f->pal, f->fontNormal, *d, false); return TRUE;
        }
    }
    case WM_COMMAND: {
        if (f == nullptr) break;
        const int code = HIWORD(wp);
        switch (LOWORD(wp)) {
        case IDC_A_SUCHE:
            if (code == EN_CHANGE) Fuelle(*f);
            return TRUE;
        case IDC_A_FIGUR:
            if (code == CBN_DROPDOWN) FuelleFiguren(*f);
            if (code == CBN_SELCHANGE) {
                f->figurWahl = static_cast<int>(SendDlgItemMessageW(h, IDC_A_FIGUR, CB_GETCURSEL, 0, 0));
                if (f->figurWahl >= static_cast<int>(f->figuren.size())) f->figurWahl = -1;
                if (LadeSpiel(*f)) Fuelle(*f);   // die Figur kann aus dem anderen Spiel stammen
            }
            return TRUE;
        case IDC_A_ZEIGE:
            if (code == CBN_SELCHANGE) {
                f->zeige = static_cast<int>(SendDlgItemMessageW(h, IDC_A_ZEIGE, CB_GETCURSEL, 0, 0));
                SchreibeEinstellung(L"Zeige", std::to_wstring(f->zeige));
                Fuelle(*f);
            }
            return TRUE;
        case IDC_A_SEQUENZ:
            if (code == CBN_SELCHANGE) ZeigeSequenz(*f);
            return TRUE;
        case IDC_A_NOTIZ:
            f->notiz = !f->notiz;
            SchreibeEinstellung(L"Notizspur", f->notiz ? L"1" : L"0");
            InvalidateRect(GetDlgItem(h, IDC_A_NOTIZ), nullptr, TRUE);
            return TRUE;
        case IDC_A_WURZEL:
            f->wurzel = !f->wurzel;
            SchreibeEinstellung(L"Wurzelbewegung", f->wurzel ? L"1" : L"0");
            InvalidateRect(GetDlgItem(h, IDC_A_WURZEL), nullptr, TRUE);
            return TRUE;
        case IDC_A_FAVORIT: {
            // Stern am gewaehlten Clip setzen oder entfernen
            const LRESULT sel = SendDlgItemMessageW(h, IDC_A_LISTE, LB_GETCURSEL, 0, 0);
            if (f->katalog == nullptr || sel == LB_ERR || static_cast<size_t>(sel) >= f->sichtbar.size()) { Status(*f, L"Select a clip first."); return TRUE; }
            const js::AnimEintrag& a = ClipBei(*f, f->sichtbar[static_cast<size_t>(sel)]);
            const bool war = IstFavorit(*f, a);
            if (war) {
                f->favoriten.erase(std::remove_if(f->favoriten.begin(), f->favoriten.end(),
                                                  [&](const std::string& d) { return _stricmp(d.c_str(), a.file.c_str()) == 0; }), f->favoriten.end());
                f->favoritKlein.erase(js::Lower(a.file));
            } else {
                f->favoriten.push_back(a.file);
                f->favoritKlein.insert(js::Lower(a.file));
            }
            SpeichereFavoriten(*f);
            if (f->zeige == kFavoriten) Fuelle(*f);
            else InvalidateRect(GetDlgItem(h, IDC_A_LISTE), nullptr, FALSE);
            Status(*f, Breit(a.name) + (war ? L" removed from favorites." : L" added to favorites."));
            return TRUE;
        }
        case IDC_A_GESICHT:
            f->gesicht = !f->gesicht;
            SchreibeEinstellung(L"Gesichtsclips", f->gesicht ? L"1" : L"0");
            InvalidateRect(GetDlgItem(h, IDC_A_GESICHT), nullptr, TRUE);
            Fuelle(*f);
            return TRUE;
        case IDC_A_SZENEN:
            f->szenen = !f->szenen;
            SchreibeEinstellung(L"Zwischensequenzen", f->szenen ? L"1" : L"0");
            InvalidateRect(GetDlgItem(h, IDC_A_SZENEN), nullptr, TRUE);
            Fuelle(*f);
            return TRUE;
        case IDC_A_LISTE:
            if (code == LBN_DBLCLK) Laden(*f);
            return TRUE;
        case IDC_A_LADEN: Laden(*f); return TRUE;
        case IDC_A_ALLE: AlleLaden(*f); return TRUE;
        case IDOK: Laden(*f); return TRUE;
        case IDCANCEL: EndDialog(h, 1); return TRUE;
        default: break;
        }
        break;
    }
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        if (f != nullptr && f->pal.pinselGrund != nullptr) {
            SetTextColor(reinterpret_cast<HDC>(wp), f->pal.text);
            SetBkColor(reinterpret_cast<HDC>(wp), f->pal.grund);
            return reinterpret_cast<INT_PTR>(f->pal.pinselGrund);
        }
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        if (f != nullptr && f->pal.pinselFeld != nullptr) {
            SetTextColor(reinterpret_cast<HDC>(wp), f->pal.feldText);
            SetBkColor(reinterpret_cast<HDC>(wp), f->pal.feld);
            return reinterpret_cast<INT_PTR>(f->pal.pinselFeld);
        }
        break;
    case WM_PAINT: {
        if (f == nullptr) break;
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        for (int id : { IDC_A_SUCHE, IDC_A_ABSTAND, IDC_A_LISTE }) jsui::Kante(h, dc, id, f->pal.linie);
        EndPaint(h, &ps);
        return TRUE;
    }
    case WM_DESTROY:
        if (f != nullptr) {
            if (f->fontFett != nullptr) DeleteObject(f->fontFett);
            f->pal.Frei();
        }
        break;
    default:
        break;
    }
    return FALSE;
}

INT_PTR CALLBACK DlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    try {
        return Verarbeite(h, msg, wp, lp);
    } catch (const std::exception& x) {
        if (Fenster* f = Zustand(h)) Status(*f, L"Internal error: " + Breit(x.what()), true);
    } catch (...) {
        if (Fenster* f = Zustand(h)) Status(*f, L"Internal error.", true);
    }
    return FALSE;
}

} // namespace

int OeffneAnimFenster(HWND eltern) {
    Fenster f;
    const INT_PTR r = DialogBoxParamW(hInstance, MAKEINTRESOURCEW(IDD_ANIMATIONEN),
                                      eltern != nullptr ? eltern : GetCOREInterface()->GetMAXHWnd(), &DlgProc, reinterpret_cast<LPARAM>(&f));
    return r == -1 ? -1 : 1;
}

} // namespace jsi
