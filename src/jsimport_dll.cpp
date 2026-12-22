// ============================================================
//  Jedi Import (Fallen Order + Survivor) - DLL-Einstieg, Importer-Klasse und MAXScript
//
//  Die Exporte sind nicht extern "C"; die .def-Datei sorgt dafuer,
//  dass Max die undekorierten Namen findet (wie beim SWBF2 Import).
// ============================================================
#include "jsimport.h"

#include <iFnPub.h>

HINSTANCE hInstance = nullptr;

BOOL WINAPI DllMain(HINSTANCE hinstDLL, ULONG fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        hInstance = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
    }
    return TRUE;
}

class JSSceneImport : public SceneImport {
public:
    int ExtCount() override { return 3; }
    const MCHAR* Ext(int i) override {
        switch (i) {
        case 0: return _T("utoc");
        case 1: return _T("pak");
        case 2: return _T("exe");
        default: return _T("");
        }
    }
    const MCHAR* ShortDesc() override { return _T("Star Wars Jedi: Fallen Order / Survivor"); }
    const MCHAR* LongDesc() override {
        return _T("Jedi: Fallen Order or Survivor game (any .pak/.utoc or the game's .exe -> character window)");
    }
    const MCHAR* AuthorName() override { return _T("DennisH"); }
    const MCHAR* CopyrightMessage() override { return _T(""); }
    const MCHAR* OtherMessage1() override { return _T(""); }
    const MCHAR* OtherMessage2() override { return _T(""); }
    unsigned int Version() override { return JSIMPORT_VERSION; }
    void ShowAbout(HWND hWnd) override {
        MessageBox(hWnd, _T("Jedi Import ") JSIMPORT_VERSION_STR _T("\n\nCharacters and animations straight from\n")
                         _T("Star Wars Jedi: Fallen Order and Star Wars Jedi: Survivor.\n\n")
                         _T("Not affiliated with Lucasfilm, Disney, Respawn, EA or Autodesk."),
                   _T("Jedi Import"), MB_ICONINFORMATION);
    }
    int DoImport(const MCHAR* name, ImpInterface*, Interface*, BOOL suppressPrompts) override {
        return jsi::ImportiereEingang(name, suppressPrompts);
    }
};

class JSSceneImportClassDesc : public ClassDesc2 {
public:
    int IsPublic() override { return TRUE; }
    void* Create(BOOL) override { return new JSSceneImport(); }
    const MCHAR* ClassName() override { return _T("Jedi Import"); }
#if defined(MAX_RELEASE) && (MAX_RELEASE >= 24000)
    const MCHAR* NonLocalizedClassName() override { return _T("Jedi Import"); }
#endif
    SClass_ID SuperClassID() override { return SCENE_IMPORT_CLASS_ID; }
    Class_ID ClassID() override { return JSIMPORT_SCENE_CLASS_ID; }
    const MCHAR* Category() override { return _T("Import"); }
    const MCHAR* InternalName() override { return _T("JSSceneImport"); }
    HINSTANCE HInstance() override { return hInstance; }
};

static JSSceneImportClassDesc theSceneImportClassDesc;

// ------------------------------------------------------------
//  MAXScript: JediCpp
//
//    JediCpp.showDialog()                              das Figurenfenster
//    JediCpp.showAnimDialog()                          das Animationsfenster
//    JediCpp.version()                                 Fassung der .dlu
//    JediCpp.importCharacter <ordner> <teile> <flags>  Teile ";"-getrennt; flags 1 Texturen, 2 Normal-Maps,
//                                                      4 ohne Skin, -1 wie im Fenster (Tests)
//    JediCpp.applyAnimation <ordner> <pfad> <bool>     Clip auf die Figur (Tests)
//    JediCpp.loadAnimations <ordner> <pfade> <abstand> Clips hintereinander (Tests)
//
//  Ordner leer = gespeicherter/gefundener Ordner des aktiven Spiels (oben im
//  Figurenfenster gewaehlt); sonst bestimmt der Ordner das Spiel (Fallen Order
//  oder Survivor). Antwort ist der Bericht; "ERROR: ..." bei Fehlern.
// ------------------------------------------------------------
namespace {
std::vector<std::string> Liste(const MCHAR* s) {
    std::vector<std::string> o;
    const std::string t = jsi::Utf8(s ? s : _T(""));
    size_t p = 0;
    while (p <= t.size()) {
        size_t e = t.find(';', p);
        if (e == std::string::npos) e = t.size();
        if (e > p) o.push_back(t.substr(p, e - p));
        p = e + 1;
    }
    return o;
}
}

class JSImportFP : public FPStaticInterface {
public:
    enum { fn_showDialog = 0, fn_version = 1, fn_importCharacter = 2, fn_applyAnimation = 3, fn_showAnimDialog = 4, fn_loadAnims = 5,
           fn_importBlueprint = 6 };

    // Figur wie im Spiel: Name aus dem Reiter "Characters" (z. B. "Merrin") oder Blueprint-Pfad
    // flags wie importCharacter, dazu 8 = Teile einzeln statt eines ganzen Meshes
    const MCHAR* importBlueprint(const MCHAR* ordner, const MCHAR* bp, int flags) {
        static MSTR antwort;
        js::Game* g = nullptr;
        const js::Katalog* k = nullptr;
        std::string fehler;
        if (!jsi::Spiel(ordner ? ordner : _T(""), g, k, fehler)) { antwort = MSTR(_T("ERROR: ")) + MSTR::FromUTF8(fehler.c_str()); return antwort.data(); }
        const std::string w = jsi::Utf8(bp ? bp : _T(""));
        std::vector<js::FigurTeil> teile;
        std::string name;
        std::string datei = w;
        for (const auto& fe : k->figuren)
            if (_stricmp(fe.name.c_str(), w.c_str()) == 0 || _stricmp(fe.file.c_str(), w.c_str()) == 0 ||
                _stricmp(js::Katalog::Blatt(fe.file).c_str(), ("BP_" + w).c_str()) == 0) {   // "Hero" = BP_Hero (heisst jetzt "Cal")
                teile = fe.teile; name = fe.name; datei = fe.file; break;
            }
        if (teile.empty()) {
            js::LoeseBlueprint(*g, w, teile, nullptr, true);
            name = js::Katalog::Blatt(w);
        }
        if (teile.empty()) { antwort = _T("ERROR: no such character / blueprint without meshes"); return antwort.data(); }
        jsi::ImportOptionen o;
        if (flags < 0) o.texturen = jsi::LiesEinstellung(L"Texturen") != L"0";
        else { o.texturen = (flags & 1) != 0; o.normalMaps = (flags & 2) != 0; o.skin = (flags & 4) == 0; }
        o.einMesh = flags < 0 || (flags & 8) == 0;
        o.blueprint = datei;
        std::wstring bericht;
        const bool ok = jsi::ImportiereFigur(*g, teile, name, o, bericht);
        antwort = MSTR(ok ? _T("") : _T("ERROR: ")) + MSTR(bericht.c_str());
        return antwort.data();
    }

    BOOL showDialog() { return jsi::OeffneFenster() >= 0 ? TRUE : FALSE; }
    BOOL showAnimDialog() { return jsi::OeffneAnimFenster() >= 0 ? TRUE : FALSE; }
    const MCHAR* version() { return JSIMPORT_VERSION_STR; }

    // flags: 1 = Texturen, 2 = Normal-Maps, 4 = ohne Skin; -1 = Einstellungen des Fensters
    const MCHAR* importCharacter(const MCHAR* ordner, const MCHAR* teile, int flags) {
        static MSTR antwort;
        js::Game* g = nullptr;
        const js::Katalog* k = nullptr;
        std::string fehler;
        if (!jsi::Spiel(ordner ? ordner : _T(""), g, k, fehler)) { antwort = MSTR(_T("ERROR: ")) + MSTR::FromUTF8(fehler.c_str()); return antwort.data(); }
        std::wstring bericht;
        jsi::ImportOptionen o;
        if (flags < 0) o.texturen = jsi::LiesEinstellung(L"Texturen") != L"0";
        else { o.texturen = (flags & 1) != 0; o.normalMaps = (flags & 2) != 0; o.skin = (flags & 4) == 0; }
        const bool ok = jsi::ImportiereFigur(*g, Liste(teile), o, bericht);
        antwort = MSTR(ok ? _T("") : _T("ERROR: ")) + MSTR(bericht.c_str());
        return antwort.data();
    }

    const MCHAR* applyAnimation(const MCHAR* ordner, const MCHAR* pfad, BOOL wurzel) {
        static MSTR antwort;
        js::Game* g = nullptr;
        const js::Katalog* k = nullptr;
        std::string fehler;
        if (!jsi::Spiel(ordner ? ordner : _T(""), g, k, fehler)) { antwort = MSTR(_T("ERROR: ")) + MSTR::FromUTF8(fehler.c_str()); return antwort.data(); }
        std::wstring bericht;
        const bool ok = jsi::WendeAnimationAn(*g, jsi::Utf8(pfad ? pfad : _T("")), wurzel != FALSE, std::string(), bericht);
        antwort = MSTR(ok ? _T("") : _T("ERROR: ")) + MSTR(bericht.c_str());
        return antwort.data();
    }

    const MCHAR* loadAnimations(const MCHAR* ordner, const MCHAR* pfade, int abstand) {
        static MSTR antwort;
        js::Game* g = nullptr;
        const js::Katalog* k = nullptr;
        std::string fehler;
        if (!jsi::Spiel(ordner ? ordner : _T(""), g, k, fehler)) { antwort = MSTR(_T("ERROR: ")) + MSTR::FromUTF8(fehler.c_str()); return antwort.data(); }
        std::vector<jsi::Sequenz> plan;
        std::wstring bericht;
        const bool ok = jsi::WendeFolgeAn(*g, Liste(pfade), abstand, true, true, std::string(), plan, bericht);
        antwort = MSTR(ok ? _T("") : _T("ERROR: ")) + MSTR(bericht.c_str());
        return antwort.data();
    }

    DECLARE_DESCRIPTOR(JSImportFP)
    BEGIN_FUNCTION_MAP
        FN_0(fn_showDialog, TYPE_BOOL, showDialog)
        FN_0(fn_version, TYPE_STRING, version)
        FN_3(fn_importCharacter, TYPE_STRING, importCharacter, TYPE_STRING, TYPE_STRING, TYPE_INT)
        FN_3(fn_applyAnimation, TYPE_STRING, applyAnimation, TYPE_STRING, TYPE_STRING, TYPE_BOOL)
        FN_0(fn_showAnimDialog, TYPE_BOOL, showAnimDialog)
        FN_3(fn_loadAnims, TYPE_STRING, loadAnimations, TYPE_STRING, TYPE_STRING, TYPE_INT)
        FN_3(fn_importBlueprint, TYPE_STRING, importBlueprint, TYPE_STRING, TYPE_STRING, TYPE_INT)
    END_FUNCTION_MAP
};

static JSImportFP theJSImportFP(
    JSIMPORT_FP_ID, _T("JediCpp"), 0, &theSceneImportClassDesc, FP_CORE,
    JSImportFP::fn_showDialog, _T("showDialog"), 0, TYPE_BOOL, 0, 0,
    JSImportFP::fn_version, _T("version"), 0, TYPE_STRING, 0, 0,
    JSImportFP::fn_importCharacter, _T("importCharacter"), 0, TYPE_STRING, 0, 3,
        _T("gameFolder"), 0, TYPE_STRING,
        _T("parts"), 0, TYPE_STRING,
        _T("flags"), 0, TYPE_INT,
    JSImportFP::fn_applyAnimation, _T("applyAnimation"), 0, TYPE_STRING, 0, 3,
        _T("gameFolder"), 0, TYPE_STRING,
        _T("animation"), 0, TYPE_STRING,
        _T("rootMotion"), 0, TYPE_BOOL,
    JSImportFP::fn_showAnimDialog, _T("showAnimDialog"), 0, TYPE_BOOL, 0, 0,
    JSImportFP::fn_loadAnims, _T("loadAnimations"), 0, TYPE_STRING, 0, 3,
        _T("gameFolder"), 0, TYPE_STRING,
        _T("animations"), 0, TYPE_STRING,
        _T("gap"), 0, TYPE_INT,
    JSImportFP::fn_importBlueprint, _T("importBlueprint"), 0, TYPE_STRING, 0, 3,
        _T("gameFolder"), 0, TYPE_STRING,
        _T("character"), 0, TYPE_STRING,
        _T("flags"), 0, TYPE_INT,
    p_end);

__declspec(dllexport) const TCHAR* LibDescription() {
    return _T("Jedi Import ") JSIMPORT_VERSION_STR _T(" - Star Wars Jedi: Fallen Order + Survivor Importer");
}
__declspec(dllexport) int LibNumberClasses() { return 1; }
__declspec(dllexport) ClassDesc* LibClassDesc(int i) { return (i == 0) ? &theSceneImportClassDesc : nullptr; }
__declspec(dllexport) ULONG LibVersion() { return VERSION_3DSMAX; }

// Fehlt die Anmeldung des Kerninterfaces, wird sie nachgeholt (Lehre aus dem SWBF2 Import).
__declspec(dllexport) int LibInitialize() {
    static bool erledigt = false;
    if (erledigt) return TRUE;
    erledigt = true;
    if (GetCOREInterface(JSIMPORT_FP_ID) == nullptr) RegisterCOREInterface(&theJSImportFP);
    return TRUE;
}
__declspec(dllexport) int CanAutoDefer() { return FALSE; }
