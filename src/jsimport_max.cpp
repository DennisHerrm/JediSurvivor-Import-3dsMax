// ============================================================
//  Jedi Import (Fallen Order + Survivor) - der Max-Teil: Skelett, Meshes, Skin,
//  Materialien, Animation.
//
//  Raum: UE rechnet linkshaendig, Z oben, in cm, mit Spaltenvektoren
//  (v' = M v). Nach Max (rechtshaendig, Z oben, Zeilenvektoren) geht
//  es mit der Spiegelung S = diag(1,-1,1): M_max = S M S, dann
//  transponiert; Verschiebungen mal Massstab. Weil S S = 1 ist, gilt
//  das fuer Welt- UND lokale Lagen gleich, auch fuer Animationskeys.
//  UE-Vorderseiten laufen im Uhrzeigersinn; gespiegelt ist das Max' Gegen-
//  uhrzeigersinn - die Indexreihenfolge bleibt.
//
//  Die Figuren blicken im Spiel nach +Y (UE), in Max also nach -Y:
//  in die Vorderansicht. Keine weitere Drehung noetig.
//
//  Einzelheiten aus SWBF2/TFU2 Import uebernommen (Auto-Align aus,
//  Einhaengen vor dem Setzen der Weltlage, Skin erst nach
//  EvalWorldState fuellen, Keys ueber SetValue(CTRL_ABSOLUTE) im
//  Animationsmodus).
// ============================================================
#include "jsimport.h"
#include "js_tex.h"
#include "js_misch.h"

#include <MeshNormalSpec.h>
#include <iskin.h>
#include <stdmat.h>
#include <bitmap.h>
#include <modstack.h>
#include <notetrck.h>
#include <maxscript/maxscript.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

#ifndef BONE_OBJ_CLASSID
#define BONE_OBJ_CLASSID Class_ID(BONE_OBJ_CLASS_ID, 0)
#endif

extern HINSTANCE hInstance;

namespace jsi {

std::wstring Breit(const std::string& s) { return js::Widen(s); }
std::string Utf8(const std::wstring& w) { return js::Narrow(w); }

// ------------------------------------------------------------
//  Ablage, Einstellungen, Protokoll
// ------------------------------------------------------------
std::wstring Ablage() {
    wchar_t puffer[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", puffer, MAX_PATH);
    std::wstring o = (n > 0 && n < MAX_PATH) ? std::wstring(puffer) : std::wstring(L".");
    o += L"\\JSImport";
    CreateDirectoryW(o.c_str(), nullptr);
    return o;
}

namespace {

std::map<std::wstring, std::wstring> LiesEinstellungen() {
    std::map<std::wstring, std::wstring> m;
    FILE* f = _wfopen((Ablage() + L"\\einstellungen.txt").c_str(), L"rb");
    if (f == nullptr) return m;
    std::string inhalt;
    char puffer[4096];
    size_t n;
    while ((n = std::fread(puffer, 1, sizeof puffer, f)) > 0) inhalt.append(puffer, n);
    std::fclose(f);
    size_t p = 0;
    while (p < inhalt.size()) {
        size_t e = inhalt.find('\n', p);
        if (e == std::string::npos) e = inhalt.size();
        std::string z = inhalt.substr(p, e - p);
        p = e + 1;
        while (!z.empty() && (z.back() == '\r' || z.back() == ' ')) z.pop_back();
        const size_t g = z.find('=');
        if (g == std::string::npos || z.empty() || z[0] == '#') continue;
        m[Breit(z.substr(0, g))] = Breit(z.substr(g + 1));
    }
    return m;
}

FILE* g_log = nullptr;

} // namespace

std::wstring LiesEinstellung(const std::wstring& schluessel) {
    const auto m = LiesEinstellungen();
    const auto it = m.find(schluessel);
    return it == m.end() ? std::wstring() : it->second;
}

void SchreibeEinstellung(const std::wstring& schluessel, const std::wstring& wert) {
    auto m = LiesEinstellungen();
    m[schluessel] = wert;
    FILE* f = _wfopen((Ablage() + L"\\einstellungen.txt").c_str(), L"wb");
    if (f == nullptr) return;
    std::fputs("# Jedi Import (Fallen Order + Survivor) - Einstellungen\r\n", f);
    for (const auto& kv : m) {
        const std::string z = Utf8(kv.first) + "=" + Utf8(kv.second) + "\r\n";
        std::fwrite(z.data(), 1, z.size(), f);
    }
    std::fclose(f);
}

void LogNeu(const char* titel) {
    if (g_log != nullptr) std::fclose(g_log);
    g_log = _wfopen((Ablage() + L"\\import.log").c_str(), L"wb");
    if (g_log != nullptr) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        std::fprintf(g_log, "Jedi Import %ls  %04d-%02d-%02d %02d:%02d:%02d  Max %d\r\n%s\r\n", JSIMPORT_VERSION_STR, st.wYear,
                     st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, MAX_RELEASE, titel);
        std::fflush(g_log);
    }
}

void Log(const char* format, ...) {
    if (g_log == nullptr) return;
    char puffer[2048];
    va_list a;
    va_start(a, format);
    std::vsnprintf(puffer, sizeof puffer, format, a);
    va_end(a);
    std::fputs(puffer, g_log);
    std::fputs("\r\n", g_log);
    std::fflush(g_log);
    // Verlauf ueber mehrere Importe (import.log gilt nur fuer den letzten)
    if (FILE* v = _wfopen((Ablage() + L"\\verlauf.log").c_str(), L"ab")) {
        std::fputs(puffer, v);
        std::fputs("\r\n", v);
        std::fclose(v);
    }
}

// ------------------------------------------------------------
//  Spielordner und Spiel (Fallen Order = 1, Survivor = 2)
//
//  Wie beim TFU Import: oben im Fenster umschalten, je Spiel ein
//  gemerkter Ordner ("SpielordnerFO" / "Spielordner" wie bisher),
//  ein eigener Katalog-Cache und ein eigener Texturordner (beide
//  Spiele nennen ihre Dateien /Game/...). Beide duerfen zugleich
//  offen sein.
// ------------------------------------------------------------
int SpielVonOrdner(const std::wstring& o) { return js::SpielImOrdner(o); }

bool IstSpielordner(const std::wstring& o, int spiel) {
    const int s = SpielVonOrdner(o);
    return s != 0 && (spiel == 0 || s == spiel);
}

std::wstring SpielordnerSchluessel(int spiel) { return spiel == 1 ? L"SpielordnerFO" : L"Spielordner"; }

int AktivesSpiel() { return LiesEinstellung(L"Spiel") == L"1" ? 1 : 2; }

void SetzeAktivesSpiel(int spiel) { SchreibeEinstellung(L"Spiel", spiel == 1 ? L"1" : L"2"); }

const wchar_t* SpielName(int spiel) { return spiel == 1 ? L"Star Wars Jedi: Fallen Order" : L"Star Wars Jedi: Survivor"; }

const wchar_t* SpielKurz(int spiel) { return spiel == 1 ? L"Fallen Order" : L"Survivor"; }

std::wstring TexturAblage(int spiel) {
    const std::wstring o = Ablage() + (spiel == 1 ? L"\\textures_fo" : L"\\textures");
    CreateDirectoryW(o.c_str(), nullptr);
    return o;
}

namespace {
std::wstring Registrywert(HKEY wurzel, const wchar_t* schluessel, const wchar_t* name) {
    wchar_t puffer[MAX_PATH] = {};
    DWORD groesse = sizeof puffer;
    if (RegGetValueW(wurzel, schluessel, name, RRF_RT_REG_SZ, nullptr, puffer, &groesse) != ERROR_SUCCESS) return std::wstring();
    std::wstring s = puffer;
    while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    return s;
}
}

std::wstring SucheSpiel(int spiel) {
    const bool fo = spiel == 1;
    // EA App: HKLM\SOFTWARE\Respawn\Jedi Survivor bzw. \Jedi Fallen Order, Wert "Install Dir"
    const std::wstring reg = fo ? L"Jedi Fallen Order" : L"Jedi Survivor";
    for (const std::wstring k : { L"SOFTWARE\\Respawn\\" + reg, L"SOFTWARE\\WOW6432Node\\Respawn\\" + reg }) {
        const std::wstring o = Registrywert(HKEY_LOCAL_MACHINE, k.c_str(), L"Install Dir");
        if (IstSpielordner(o, spiel)) return o;
    }
    const std::vector<std::wstring> feste = fo
        ? std::vector<std::wstring>{ L"C:\\Program Files\\EA Games\\Jedi Fallen Order",
                                     L"C:\\Program Files (x86)\\Origin Games\\Jedi Fallen Order",
                                     L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Jedi Fallen Order",
                                     L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Star Wars Jedi Fallen Order",
                                     L"C:\\Program Files\\Epic Games\\JediFallenOrder" }
        : std::vector<std::wstring>{ L"C:\\Program Files\\EA Games\\Jedi Survivor",
                                     L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Jedi Survivor",
                                     L"C:\\Program Files\\Epic Games\\JediSurvivor" };
    for (const std::wstring& o : feste)
        if (IstSpielordner(o, spiel)) return o;
    // Steam-Bibliotheken
    const std::wstring steam = Registrywert(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (!steam.empty()) {
        FILE* vdf = _wfopen((steam + L"\\steamapps\\libraryfolders.vdf").c_str(), L"rb");
        if (vdf != nullptr) {
            std::string t;
            char b[4096];
            size_t n;
            while ((n = std::fread(b, 1, sizeof b, vdf)) > 0) t.append(b, n);
            std::fclose(vdf);
            size_t p = 0;
            while ((p = t.find("\"path\"", p)) != std::string::npos) {
                const size_t a = t.find('"', p + 6), e = (a == std::string::npos) ? a : t.find('"', a + 1);
                if (a == std::string::npos || e == std::string::npos) break;
                std::string pfad = t.substr(a + 1, e - a - 1), sauber;
                for (size_t i = 0; i < pfad.size(); ++i) {
                    if (pfad[i] == '\\' && i + 1 < pfad.size() && pfad[i + 1] == '\\') ++i;
                    sauber += pfad[i];
                }
                for (const wchar_t* name : fo ? std::vector<const wchar_t*>{ L"Jedi Fallen Order", L"Star Wars Jedi Fallen Order" }
                                              : std::vector<const wchar_t*>{ L"Jedi Survivor" }) {
                    const std::wstring kand = Breit(sauber) + L"\\steamapps\\common\\" + name;
                    if (IstSpielordner(kand, spiel)) return kand;
                }
                p = e + 1;
            }
        }
    }
    return std::wstring();
}

bool Spiel(const std::wstring& ordner, js::Game*& game, const js::Katalog*& katalog, std::string& fehler) {
    // Je Spiel ein Satz (Fallen Order und Survivor duerfen beide offen sein).
    struct Geladen {
        std::unique_ptr<js::Game> g;
        std::unique_ptr<js::Katalog> k;
        std::wstring ordner;
    };
    static Geladen satz[2];
    std::wstring o = ordner;
    if (o.empty()) o = LiesEinstellung(SpielordnerSchluessel(AktivesSpiel()));
    if (o.empty()) o = SucheSpiel(AktivesSpiel());
    for (Geladen& s : satz) {
        if (s.g && _wcsicmp(o.c_str(), s.ordner.c_str()) == 0) {
            game = s.g.get();
            katalog = s.k.get();
            return true;
        }
    }
    const int nr = SpielVonOrdner(o);
    if (nr == 0) {
        fehler = "not a game folder of Jedi: Fallen Order or Jedi: Survivor (SwGame\\Content\\Paks with the game's packs missing)";
        return false;
    }
    auto ng = std::make_unique<js::Game>();
    auto nk = std::make_unique<js::Katalog>();
    if (!ng->Open(o, fehler)) return false;
    if (!nk->Baue(*ng, Ablage() + (nr == 1 ? L"\\katalog_fo.txt" : L"\\katalog.txt"), fehler)) return false;
    Geladen& s = satz[nr == 1 ? 0 : 1];
    s.g = std::move(ng);
    s.k = std::move(nk);
    s.ordner = o;
    SchreibeEinstellung(SpielordnerSchluessel(nr), o);
    game = s.g.get();
    katalog = s.k.get();
    return true;
}

bool SpielNr(int spiel, js::Game*& game, const js::Katalog*& katalog, std::string& fehler) {
    std::wstring o = LiesEinstellung(SpielordnerSchluessel(spiel));
    if (!IstSpielordner(o, spiel)) o = SucheSpiel(spiel);
    if (o.empty()) {
        fehler = spiel == 1 ? "no folder for Jedi: Fallen Order yet" : "no folder for Jedi: Survivor yet";
        return false;
    }
    return Spiel(o, game, katalog, fehler);
}

namespace {

// ------------------------------------------------------------
//  Zahlen und Matrizen
// ------------------------------------------------------------
// Massstab je cm: 1 m = 39,37 Einheiten (wie SWBF2/TFU2 Import); anders mit
// EinheitenJeMeter=... in einstellungen.txt, 0 = Systemeinheit.
float Massstab() {
    double jeMeter = 39.37007874015748;
    const std::wstring w = LiesEinstellung(L"EinheitenJeMeter");
    if (!w.empty()) {
        const std::string s = Utf8(w);
        double v = 0.0;
        const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
        if (r.ec == std::errc() && v >= 0.0 && v < 1e6) jeMeter = v;
    }
    if (jeMeter <= 0.0) {
#if defined(MAX_RELEASE) && (MAX_RELEASE >= 24000)
        const double m = GetSystemUnitScale(UNITS_METERS);
#else
        const double m = GetMasterScale(UNITS_METERS);
#endif
        jeMeter = m > 0.0 ? 1.0 / m : 1.0;
    }
    return static_cast<float>(jeMeter / 100.0);
}

// UE-Matrix (Spaltenvektoren, cm) -> Max (Zeilenvektoren, gespiegelt, Einheiten)
Matrix3 ZuMax(const js::M34& g, float mass) {
    static const double s[3] = { 1.0, -1.0, 1.0 };
    Matrix3 r;
    r.IdentityMatrix();
    for (int c = 0; c < 3; ++c)
        r.SetRow(c, Point3(static_cast<float>(s[0] * g.m[0 * 4 + c] * s[c]), static_cast<float>(s[1] * g.m[1 * 4 + c] * s[c]),
                           static_cast<float>(s[2] * g.m[2 * 4 + c] * s[c])));
    r.SetRow(3, Point3(static_cast<float>(g.m[3] * mass), static_cast<float>(-g.m[7] * mass), static_cast<float>(g.m[11] * mass)));
    return r;
}

std::string ZahlText(float v) {
    char b[32];
    const auto r = std::to_chars(b, b + sizeof b, v);
    return std::string(b, r.ptr);
}

std::string Dez(double v, int stellen) {
    char b[64];
    const auto r = std::to_chars(b, b + sizeof b, v, std::chars_format::fixed, stellen);
    return std::string(b, r.ptr);
}

std::string MatrixText(const Matrix3& m) {
    std::string s;
    for (int z = 0; z < 4; ++z) {
        const Point3 p = m.GetRow(z);
        s += ZahlText(p.x) + " " + ZahlText(p.y) + " " + ZahlText(p.z) + (z < 3 ? " " : "");
    }
    return s;
}

bool MatrixAusText(const std::string& s, Matrix3& m) {
    float v[12];
    const char* p = s.data();
    const char* e = s.data() + s.size();
    for (int i = 0; i < 12; ++i) {
        while (p < e && *p == ' ') ++p;
        const auto r = std::from_chars(p, e, v[i]);
        if (r.ec != std::errc()) return false;
        p = r.ptr;
    }
    m.IdentityMatrix();
    for (int z = 0; z < 4; ++z) m.SetRow(z, Point3(v[z * 3], v[z * 3 + 1], v[z * 3 + 2]));
    return true;
}

MSTR M(const std::string& s) { return MSTR::FromUTF8(s.c_str()); }

std::string NodeProp(INode* n, const MCHAR* key) {
    MSTR v;
    if (n == nullptr || !n->GetUserPropString(MSTR(key), v)) return std::string();
    return Utf8(std::wstring(v.data()));
}

struct AnimationAus {
    BOOL vorher;
    AnimationAus() : vorher(Animating()) { SuspendAnimate(); AnimateOff(); }
    ~AnimationAus() { ResumeAnimate(); if (vorher) AnimateOn(); }
};

std::string NeueId() {
    static unsigned zaehler = 0;
    char b[48];
    std::snprintf(b, sizeof b, "%llx-%u", static_cast<unsigned long long>(std::chrono::system_clock::now().time_since_epoch().count()), ++zaehler);
    return b;
}

std::string Verbinde(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) s += (i ? ";" : "") + v[i];
    return s;
}

std::vector<std::string> Trenne(const std::string& s) {
    std::vector<std::string> o;
    size_t p = 0;
    while (p <= s.size()) {
        size_t e = s.find(';', p);
        if (e == std::string::npos) e = s.size();
        if (e > p) o.push_back(s.substr(p, e - p));
        p = e + 1;
    }
    return o;
}

// ------------------------------------------------------------
//  Skelett
// ------------------------------------------------------------
std::vector<INode*> BaueSkelett(Interface* ip, const js::Figur& f, float mass, const std::string& id, const std::string& figurName,
                                 const std::string& eigen, int spiel) {
    const size_t n = f.skel.bones.size();
    std::vector<INode*> knoten(n, nullptr);
    std::vector<Matrix3> welt(n);
    for (size_t i = 0; i < n; ++i) welt[i] = ZuMax(f.global[i], mass);
    const std::string skelette = Verbinde(f.skelette);
    AnimationAus keineKeys;
    for (size_t i = 0; i < n; ++i) {
        Object* obj = static_cast<Object*>(ip->CreateInstance(GEOMOBJECT_CLASS_ID, BONE_OBJ_CLASSID));
        const bool istBone = obj != nullptr;
        if (obj == nullptr) obj = static_cast<Object*>(ip->CreateInstance(HELPER_CLASS_ID, Class_ID(POINTHELP_CLASS_ID, 0)));
        if (obj == nullptr) continue;
        INode* node = ip->CreateObjectNode(obj);
        if (node == nullptr) continue;
        MSTR name = M(f.skel.bones[i].name);
        node->SetName(name.data());
        node->ShowBone(1);
        node->SetBoneNodeOnOff(TRUE, 0);
        node->SetBoneAutoAlign(FALSE);
        node->SetBoneFreezeLen(TRUE);
        node->SetRenderable(FALSE);
        if (istBone) {
            Object* bo = node->GetObjectRef();
            if (bo != nullptr) bo = bo->FindBaseObject();
            IParamBlock2* pb = bo ? bo->GetParamBlockByID(0) : nullptr;
            if (pb != nullptr) { pb->SetValue(0, 0, 0.0f); pb->SetValue(1, 0, 0.0f); }
        }
        knoten[i] = node;
    }
    for (size_t i = 0; i < n; ++i) {
        const int e = f.skel.bones[i].parent;
        if (knoten[i] != nullptr && e >= 0 && knoten[static_cast<size_t>(e)] != nullptr) knoten[static_cast<size_t>(e)]->AttachChild(knoten[i], 0);
    }
    // Eltern stehen vor ihren Kindern (UE-Reihenfolge, beim Zusammenfuehren erhalten).
    for (size_t i = 0; i < n; ++i) {
        INode* node = knoten[i];
        if (node == nullptr) continue;
        node->SetNodeTM(0, welt[i]);
        const int e = f.skel.bones[i].parent;
        Matrix3 lokal = welt[i];
        if (e >= 0) lokal = welt[i] * Inverse(welt[static_cast<size_t>(e)]);
        node->SetUserPropString(MSTR(_T("js_rest")), M(MatrixText(lokal)));
        node->SetUserPropString(MSTR(_T("js_bone")), M(f.skel.bones[i].name));
        node->SetUserPropString(MSTR(_T("js_id")), M(id));
        node->SetUserPropString(MSTR(_T("js_figur")), M(figurName));
        node->SetUserPropString(MSTR(_T("js_skel")), M(skelette));
        node->SetUserPropString(MSTR(_T("js_eigen")), M(eigen));
        node->SetUserPropInt(MSTR(_T("js_spiel")), spiel);   // 1 Fallen Order, 2 Survivor (fehlt = Survivor)
    }
    return knoten;
}

// ------------------------------------------------------------
//  Mesh
// ------------------------------------------------------------
INode* BaueMesh(Interface* ip, const js::SkelMesh& m, const std::string& name, float mass) {
    const int nv = static_cast<int>(m.numVerts);
    size_t ntri = 0;
    for (const auto& s : m.sections) ntri += s.numTris;
    const int nf = static_cast<int>(ntri);
    if (nv == 0 || nf == 0) return nullptr;
    TriObject* tri = CreateNewTriObject();
    if (tri == nullptr) return nullptr;
    Mesh& mesh = tri->GetMesh();
    mesh.setNumVerts(nv);
    for (int v = 0; v < nv; ++v) {
        const float* q = &m.pos[static_cast<size_t>(v) * 3];
        mesh.setVert(v, q[0] * mass, -q[1] * mass, q[2] * mass);
    }
    mesh.setNumFaces(nf);
    std::vector<int> ecken(static_cast<size_t>(nf) * 3);
    int f = 0;
    for (const auto& s : m.sections) {
        for (uint32_t t = 0; t < s.numTris; ++t, ++f) {
            const size_t b = static_cast<size_t>(s.baseIndex) + static_cast<size_t>(t) * 3;
            // UE fuehrt Vorderseiten im Uhrzeigersinn (linkshaendig, gemessen: 99,96 % der Dreiecke
            // gegen die Vertexnormale). Die Spiegelung macht daraus genau Max' Gegenuhrzeigersinn -
            // die Reihenfolge bleibt also.
            const int a = static_cast<int>(m.indices[b]), c = static_cast<int>(m.indices[b + 1]), d = static_cast<int>(m.indices[b + 2]);
            ecken[static_cast<size_t>(f) * 3] = a;
            ecken[static_cast<size_t>(f) * 3 + 1] = c;
            ecken[static_cast<size_t>(f) * 3 + 2] = d;
            mesh.faces[f].setVerts(a, c, d);
            mesh.faces[f].setEdgeVisFlags(1, 1, 1);
            mesh.faces[f].setSmGroup(1);
            mesh.faces[f].setMatID(static_cast<MtlID>(s.material));
        }
    }
    // UV-Kanaele: UE V laeuft nach unten, Max nach oben
    for (uint32_t k = 0; k < m.numUV && k < 8; ++k) {
        const int ch = static_cast<int>(k) + 1;
        mesh.setMapSupport(ch, TRUE);
        mesh.setNumMapVerts(ch, nv);
        for (int v = 0; v < nv; ++v) {
            const float* uv = &m.uv[(static_cast<size_t>(v) * m.numUV + k) * 2];
            mesh.setMapVert(ch, v, UVVert(uv[0], 1.0f - uv[1], 0.0f));
        }
        mesh.setNumMapFaces(ch, nf);
        TVFace* tf = mesh.mapFaces(ch);
        for (int i = 0; i < nf; ++i) tf[i].setTVerts(ecken[static_cast<size_t>(i) * 3], ecken[static_cast<size_t>(i) * 3 + 1], ecken[static_cast<size_t>(i) * 3 + 2]);
    }
    if (m.color.size() == m.numVerts) {
        mesh.setMapSupport(0, TRUE);
        mesh.setNumMapVerts(0, nv);
        for (int v = 0; v < nv; ++v) {
            const uint32_t c = m.color[static_cast<size_t>(v)];   // FColor: B G R A
            mesh.setMapVert(0, v, Point3(((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f));
        }
        mesh.setNumMapFaces(0, nf);
        TVFace* tf = mesh.mapFaces(0);
        for (int i = 0; i < nf; ++i) tf[i].setTVerts(ecken[static_cast<size_t>(i) * 3], ecken[static_cast<size_t>(i) * 3 + 1], ecken[static_cast<size_t>(i) * 3 + 2]);
    }
    mesh.InvalidateTopologyCache();
    mesh.InvalidateGeomCache();
    mesh.buildNormals();
    // Normalen der Datei als explizite Normalen (UV-Naehte trennen Vertices)
    if (m.nrm.size() == static_cast<size_t>(nv) * 3) {
        mesh.SpecifyNormals();
        MeshNormalSpec* ns = mesh.GetSpecifiedNormals();
        if (ns != nullptr) {
            ns->ClearAndFree();
            ns->SetParent(&mesh);
            ns->SetNumNormals(nv);
            for (int v = 0; v < nv; ++v) {
                const float* q = &m.nrm[static_cast<size_t>(v) * 3];
                Point3 n(q[0], -q[1], q[2]);
                const float l = Length(n);
                ns->Normal(v) = (l > 1e-8f) ? n / l : Point3(0, 0, 1);
                ns->SetNormalExplicit(v, true);
            }
            ns->SetNumFaces(nf);
            for (int i = 0; i < nf; ++i) {
                MeshNormalFace& nfc = ns->Face(i);
                nfc.SpecifyAll(true);
                for (int k = 0; k < 3; ++k) nfc.SetNormalID(k, ecken[static_cast<size_t>(i) * 3 + static_cast<size_t>(k)]);
            }
            ns->SetFlag(MESH_NORMAL_MODIFIER_SUPPORT, true);
        }
    }
    INode* node = ip->CreateObjectNode(tri);
    if (node == nullptr) return nullptr;
    MSTR mn = M(name);
    node->SetName(mn.data());
    Matrix3 eins;
    eins.IdentityMatrix();
    node->SetNodeTM(0, eins);
    return node;
}

// ------------------------------------------------------------
//  Skin (bis 8 Einfluesse je Vertex)
// ------------------------------------------------------------
bool BaueSkin(Interface* ip, INode* node, const js::SkelMesh& m, const std::vector<INode*>& knoten, size_t& gewichtet) {
    std::set<int> benutzt;
    for (size_t i = 0; i < m.infBone.size(); ++i)
        if (m.infWeight[i] > 0 && m.infBone[i] < knoten.size() && knoten[m.infBone[i]] != nullptr) benutzt.insert(m.infBone[i]);
    if (benutzt.empty()) return false;
    Modifier* mod = static_cast<Modifier*>(ip->CreateInstance(OSM_CLASS_ID, SKIN_CLASSID));
    ISkinImportData* imp = mod ? static_cast<ISkinImportData*>(mod->GetInterface(I_SKINIMPORTDATA)) : nullptr;
    if (mod == nullptr || imp == nullptr) return false;
    Interface7* ip7 = GetCOREInterface7();
    if (ip7 == nullptr || ip7->AddModifier(*node, *mod) != Interface7::kRES_SUCCESS) return false;
    const auto t0 = std::chrono::steady_clock::now();
    auto ms = [&t0]() { return static_cast<long long>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()); };
    // Erst auswerten, DANN die Knochen anmelden: so legt Skin seine Daten an, ohne fuer jeden
    // Knochen Huellen und Startgewichte zu rechnen (die wir ohnehin ueberschreiben). Andersherum
    // dauerte das beim Gesicht von Cal (450 Knochen) 260 s, beim Koerper 7 s.
    node->EvalWorldState(ip->GetTime());
    const long long tEval = ms();
    for (int b : benutzt) imp->AddBoneEx(knoten[static_cast<size_t>(b)], FALSE);
    const long long tBones = ms();
    // Den LETZTEN Vertex zuerst: dann legt Skin (bonesdef, AddWeights) seine Vertexliste in
    // einem Zug an. Vorwaerts haengt es jeden Vertex einzeln an und ordnet dabei jedes Mal neu -
    // quadratisch, beim Koerper (77 757 Vertices) 69 s.
    for (uint32_t z = 0; z < m.numVerts; ++z) {
        const uint32_t v = (z == 0) ? m.numVerts - 1 : z - 1;
        Tab<INode*> bones;
        Tab<float> w;
        for (uint32_t k = 0; k < m.maxInf; ++k) {
            const size_t i = static_cast<size_t>(v) * m.maxInf + k;
            const uint16_t b = m.infBone[i];
            float g = m.infWeight[i] / 255.0f;
            if (g <= 0.0f || b >= knoten.size() || knoten[b] == nullptr) continue;
            INode* bn = knoten[b];
            bones.Append(1, &bn);
            w.Append(1, &g);
        }
        if (bones.Count() > 0 && imp->AddWeights(node, static_cast<int>(v), bones, w)) ++gewichtet;
    }
    const long long tGew = ms();
    node->EvalWorldState(ip->GetTime());
    Log("  Skin: erste Auswertung %lld ms, %zu Knochen angemeldet %lld ms, Gewichte %lld ms, zweite Auswertung %lld ms",
        tEval, benutzt.size(), tBones - tEval, tGew - tBones, ms() - tGew);
    return true;
}

// ------------------------------------------------------------
//  Materialien
// ------------------------------------------------------------
const Class_ID kNormalBump(0x243e22c6, 0x63f6a014);

BitmapTex* Bitmap(const std::wstring& datei, bool linear) {
    BitmapTex* bt = NewDefaultBitmapTex();
    if (bt == nullptr) return nullptr;
    bt->SetMapName(datei.c_str());
    const size_t p = datei.find_last_of(L"\\/");
    bt->SetName(MSTR(datei.substr(p == std::wstring::npos ? 0 : p + 1).c_str()));
    if (linear) {
        BitmapInfo bi;
        bi.SetName(datei.c_str());
        bi.SetCustomGamma(1.0f);
        bi.SetCustomFlag(BMM_CUSTOM_GAMMA);
        bt->SetBitmapInfo(bi);
    }
    return bt;
}

Mtl* BaueMaterial(Interface* ip, const std::string& name, const js::TexturSatz& ts) {
    StdMat2* m = NewDefaultStdMat();
    if (m == nullptr) return nullptr;
    MSTR mn = M(name);
    m->SetName(mn);
    if (ts.unsichtbar) {
        // Durchsichtige Ueberlagerung ohne eigene Farbe (Augenschatten, Traenenfilm): im Spiel kaum
        // sichtbar, in Max sonst eine weisse Schale ueber dem Auge.
        m->SetOpacity(0.0f, 0);
        return m;
    }
    if (ts.hatFarbWert && ts.farbe.empty())
        m->SetDiffuse(Color(ts.farbWert[0] / 255.0f, ts.farbWert[1] / 255.0f, ts.farbWert[2] / 255.0f), 0);
    if (!ts.opazitaet.empty()) {
        if (BitmapTex* ot = Bitmap(ts.opazitaet, true)) {
            const int k = static_cast<int>(m->StdIDToChannel(ID_OP));
            m->SetSubTexmap(k, ot);
            m->EnableMap(k, TRUE);
            m->SetTwoSided(TRUE);
        }
    }
    if (!ts.farbe.empty()) {
        if (BitmapTex* bt = Bitmap(ts.farbe, false)) {
            // Undurchsichtige Materialien nutzen den Alphakanal der Farbtextur im Spiel fuer anderes
            // (Masken). Das Standardmaterial mischt sonst dort, wo Alpha klein ist, seine graue
            // Grundfarbe ein - der FO-Inquisitor wurde dadurch weiss.
            if (!ts.alpha) bt->SetAlphaSource(ALPHA_NONE);
            const int k = static_cast<int>(m->StdIDToChannel(ID_DI));
            m->SetSubTexmap(k, bt);
            m->EnableMap(k, TRUE);
            m->SetMtlFlag(MTL_TEX_DISPLAY_ENABLED, TRUE);
            ip->ActivateTexture(bt, m);
        }
        if (ts.alpha && ts.opazitaet.empty()) {
            if (BitmapTex* ot = Bitmap(ts.farbe, false)) {
                ot->SetAlphaAsMono(TRUE);
                const int k = static_cast<int>(m->StdIDToChannel(ID_OP));
                m->SetSubTexmap(k, ot);
                m->EnableMap(k, TRUE);
                m->SetTwoSided(TRUE);
            }
        }
    }
    if (!ts.normal.empty()) {
        BitmapTex* nb = Bitmap(ts.normal, true);
        Texmap* gn = static_cast<Texmap*>(ip->CreateInstance(TEXMAP_CLASS_ID, kNormalBump));
        IParamBlock2* pb = gn ? gn->GetParamBlockByID(0) : nullptr;
        if (nb != nullptr && pb != nullptr) {
            pb->SetValue(2 /*normal_map*/, 0, static_cast<Texmap*>(nb));
            const int k = static_cast<int>(m->StdIDToChannel(ID_BU));
            m->SetSubTexmap(k, gn);
            m->EnableMap(k, TRUE);
            m->SetTexmapAmt(k, 1.0f, 0);
        }
    }
    return m;
}

// ------------------------------------------------------------
//  Szene durchsuchen
// ------------------------------------------------------------
void Sammle(INode* n, std::vector<INode*>& aus) {
    if (n == nullptr) return;
    aus.push_back(n);
    for (int i = 0; i < n->NumberOfChildren(); ++i) Sammle(n->GetChildNode(i), aus);
}

std::vector<INode*> AlleKnoten(Interface* ip) {
    std::vector<INode*> alle;
    INode* root = ip->GetRootNode();
    for (int i = 0; i < root->NumberOfChildren(); ++i) Sammle(root->GetChildNode(i), alle);
    return alle;
}

std::string ZielId(Interface* ip) {
    for (int i = 0; i < ip->GetSelNodeCount(); ++i) {
        const std::string id = NodeProp(ip->GetSelNode(i), _T("js_id"));
        if (!id.empty()) return id;
    }
    INode* beste = nullptr;
    for (INode* n : AlleKnoten(ip)) {
        if (NodeProp(n, _T("js_bone")).empty() || NodeProp(n, _T("js_id")).empty()) continue;
        if (beste == nullptr || n->GetHandle() > beste->GetHandle()) beste = n;
    }
    return beste ? NodeProp(beste, _T("js_id")) : std::string();
}

std::vector<INode*> KnochenMitId(Interface* ip, const std::string& id) {
    std::vector<INode*> aus;
    if (id.empty()) return aus;
    for (INode* n : AlleKnoten(ip))
        if (!NodeProp(n, _T("js_bone")).empty() && NodeProp(n, _T("js_id")) == id) aus.push_back(n);
    return aus;
}

std::string KurzName(const std::string& pfad) {
    const size_t p = pfad.find_last_of("/.");
    return p == std::string::npos ? pfad : pfad.substr(p + 1);
}

} // namespace

// ------------------------------------------------------------
//  Figur importieren
// ------------------------------------------------------------
bool ImportiereFigur(js::Game& g, const std::vector<std::string>& pfade, const ImportOptionen& o, std::wstring& bericht) {
    std::vector<js::FigurTeil> t;
    for (const std::string& p : pfade) t.push_back({ p, {}, std::string() });
    return ImportiereFigur(g, t, std::string(), o, bericht);
}

bool ImportiereFigur(js::Game& g, const std::vector<js::FigurTeil>& teileIn, const std::string& name, const ImportOptionen& o, std::wstring& bericht) {
    Interface* ip = GetCOREInterface();
    {
        std::string titel = "Figur " + name + ":";
        for (const auto& t : teileIn) titel += " " + t.mesh;
        LogNeu(titel.c_str());
    }
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<js::SkelMesh> teile;
    std::string fehler, tlog;
    js::LadeTeile(g, teileIn, teile, tlog, fehler);
    Log("%s", tlog.c_str());
    if (teile.empty()) { bericht = Breit(fehler.empty() ? std::string("nothing to import") : fehler); return false; }
    js::Figur f;
    std::string flog;
    auto uhr = [&t0]() { return Dez(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), 2); };
    Log("[%s s] Teile gelesen", uhr().c_str());
    js::BaueFigur(teile, f, flog);
    Log("%s", flog.c_str());
    const float mass = Massstab();
    const std::string figurName = name.empty() ? f.teile.front().name : name;
    if (o.versatzX != 0.0f) {
        // Ganze Figur verschieben: Bindepose der Knochen und alle Vertices
        for (js::M34& gm : f.global) gm.m[3] += o.versatzX;
        for (size_t i = 0; i < f.skel.bones.size(); ++i) if (f.skel.bones[i].parent < 0) f.skel.bones[i].pos[0] += o.versatzX;
        for (js::SkelMesh& m : f.teile) for (uint32_t v = 0; v < m.numVerts; ++v) m.pos[static_cast<size_t>(v) * 3] += o.versatzX;
    }
    if (o.einMesh && f.teile.size() > 1) {
        // Ganzes Modell: Kopf, Haare, Koerper, Waffen als ein Mesh mit einem Skin
        js::SkelMesh ganz = js::VereineTeile(f.teile, figurName);
        ganz.skel = f.skel;
        Log("%zu Teile zu einem Mesh vereint (%u Vertices, %zu Materialien)", f.teile.size(), ganz.numVerts, ganz.materials.size());
        f.teile.clear();
        f.teile.push_back(std::move(ganz));
    }

    theHold.Suspend();
    ip->DisableSceneRedraw();
    const std::string id = NeueId();
    std::vector<std::string> teilPfade;
    for (const auto& t : teileIn) teilPfade.push_back(t.mesh);
    const std::string eigen = Verbinde(js::EigeneSchluessel(o.blueprint, teilPfade, name));
    std::vector<INode*> knoten = BaueSkelett(ip, f, mass, id, figurName, eigen, g.Spiel());
    Log("[%s s] Skelett", uhr().c_str());
    size_t bones = 0;
    for (INode* n : knoten) if (n) ++bones;

    std::vector<INode*> meshKnoten(f.teile.size(), nullptr);
    size_t verts = 0, tris = 0, geskinnt = 0, gewichtet = 0;
    for (size_t i = 0; i < f.teile.size(); ++i) {
        const js::SkelMesh& m = f.teile[i];
        meshKnoten[i] = BaueMesh(ip, m, m.name, mass);
        Log("[%s s] Mesh %s", uhr().c_str(), m.name.c_str());
        if (meshKnoten[i] == nullptr) continue;
        verts += m.numVerts;
        for (const auto& s : m.sections) tris += s.numTris;   // ohne verworfene abgeschaltete Sektionen
        meshKnoten[i]->SetUserPropString(MSTR(_T("js_id")), M(id));
        meshKnoten[i]->SetUserPropString(MSTR(_T("js_mesh")), M(m.packageName));
        meshKnoten[i]->SetUserPropInt(MSTR(_T("js_spiel")), g.Spiel());
        if (o.skin && BaueSkin(ip, meshKnoten[i], m, knoten, gewichtet)) ++geskinnt;
        Log("[%s s] Skin %s", uhr().c_str(), m.name.c_str());
    }

    // Materialien: je Teil ein Multi/Sub mit einem Standardmaterial je Slot
    size_t materialien = 0, texturen = 0;
    const std::wstring cache = TexturAblage(g.Spiel());   // je Spiel eigener Ordner (beide heissen /Game/...)
    std::map<std::string, Mtl*> fertig;
    int slot = 0;
    for (size_t i = 0; i < f.teile.size(); ++i) {
        if (meshKnoten[i] == nullptr) continue;
        const js::SkelMesh& m = f.teile[i];
        MultiMtl* multi = NewDefaultMultiMtl();
        if (multi == nullptr) continue;
        multi->SetName(M(m.name));
        multi->SetNumSubMtls(static_cast<int>(std::max<size_t>(1, m.materials.size())));
        for (size_t k = 0; k < m.materials.size(); ++k) {
            const std::string& mp = m.materials[k];
            auto it = fertig.find(mp);
            if (it == fertig.end()) {
                js::TexturSatz ts;
                if (o.texturen && !mp.empty() && mp != "None") {
                    std::string te;
                    std::vector<std::string> prot;
                    js::LoeseMaterial(g, mp, cache, ts, &prot);
                    for (const std::string& z : prot) Log("  %s", z.c_str());
                    texturen += (ts.farbe.empty() ? 0 : 1) + (ts.normal.empty() ? 0 : 1) + (ts.opazitaet.empty() ? 0 : 1);
                }
                Log("[%s s] Texturen %s", uhr().c_str(), mp.c_str());
                if (!o.normalMaps) ts.normal.clear();
                Mtl* mtl = BaueMaterial(ip, KurzName(mp.empty() ? m.slotNames[k] : mp), ts);
                Log("[%s s] Material", uhr().c_str());
                if (mtl != nullptr) ++materialien;
                it = fertig.emplace(mp, mtl).first;
            }
            MSTR sn = M(m.slotNames[k]);
            if (it->second != nullptr) multi->SetSubMtlAndName(static_cast<int>(k), it->second, sn);
        }
        meshKnoten[i]->SetMtl(multi);
        if (slot < 24) ip->PutMtlToMtlEditor(multi, slot++);
    }

    ip->ClearNodeSelection(FALSE);
    for (INode* n : meshKnoten) if (n) ip->SelectNode(n, 0);
    ip->EnableSceneRedraw();
    theHold.Resume();
    ip->RedrawViews(ip->GetTime());
    Log("[%s s] Neuzeichnen", uhr().c_str());

    const double sek = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    Log("Fertig: %zu Knochen, %zu Meshes (%zu Vertices, %zu Dreiecke), %zu mit Skin (%zu Vertices gewichtet), %zu Materialien, %zu Texturen, %s s",
        bones, f.teile.size(), verts, tris, geskinnt, gewichtet, materialien, texturen, Dez(sek, 1).c_str());
    char b[600];
    std::snprintf(b, sizeof b, "%s: %zu part(s), %zu bones, %zu vertices, %zu triangles, %zu skinned, %zu materials, %zu textures (%s s)%s%s",
                  figurName.c_str(), f.teile.size(), bones, verts, tris, geskinnt, materialien, texturen, Dez(sek, 1).c_str(),
                  fehler.empty() ? "" : " - skipped: ", fehler.c_str());
    bericht = Breit(b);
    return bones > 0 || verts > 0;
}

// ------------------------------------------------------------
//  Animation
// ------------------------------------------------------------
namespace {

bool FrischeController(Interface* ip, INode* n, Control*& rot, Control*& pos, Control*& scl) {
    Control* tmc = n->GetTMController();
    if (tmc == nullptr) return false;
    Control* r = static_cast<Control*>(ip->CreateInstance(CTRL_ROTATION_CLASS_ID, Class_ID(LININTERP_ROTATION_CLASS_ID, 0)));
    Control* q = static_cast<Control*>(ip->CreateInstance(CTRL_POSITION_CLASS_ID, Class_ID(LININTERP_POSITION_CLASS_ID, 0)));
    Control* s = static_cast<Control*>(ip->CreateInstance(CTRL_SCALE_CLASS_ID, Class_ID(LININTERP_SCALE_CLASS_ID, 0)));
    if (r != nullptr) tmc->SetRotationController(r);
    if (q != nullptr) tmc->SetPositionController(q);
    if (s != nullptr) tmc->SetScaleController(s);
    rot = tmc->GetRotationController();
    pos = tmc->GetPositionController();
    scl = tmc->GetScaleController();
    return rot != nullptr && pos != nullptr;
}

struct Bein {
    INode* n = nullptr;
    Matrix3 ruhe;
    bool istWurzel = false;
};

struct ZielSkelett {
    std::vector<Bein> knochen;
    std::unordered_map<std::string, size_t> nachName;
    std::string figur;
    std::vector<std::string> skelette;
};

bool HoleSkelett(Interface* ip, const std::string& idWunsch, ZielSkelett& z) {
    const std::string id = idWunsch.empty() ? ZielId(ip) : idWunsch;
    for (INode* n : KnochenMitId(ip, id)) {
        Bein b;
        if (!MatrixAusText(NodeProp(n, _T("js_rest")), b.ruhe)) continue;
        b.n = n;
        b.istWurzel = n->GetParentNode() == nullptr || n->GetParentNode()->IsRootNode();
        z.nachName[js::Lower(NodeProp(n, _T("js_bone")))] = z.knochen.size();
        z.knochen.push_back(b);
        if (z.figur.empty()) { z.figur = NodeProp(n, _T("js_figur")); z.skelette = Trenne(NodeProp(n, _T("js_skel"))); }
    }
    return !z.knochen.empty();
}

// Spur je Knochen (Index in z.knochen), nullptr = keine
std::vector<const js::AnimTrack*> SpurenJeKnochen(const js::AnimClip& c, const ZielSkelett& z, size_t& passend) {
    std::vector<const js::AnimTrack*> aus(z.knochen.size(), nullptr);
    passend = 0;
    for (const js::AnimTrack& s : c.tracks) {
        if (s.bone.empty()) continue;
        const auto it = z.nachName.find(js::Lower(s.bone));
        if (it == z.nachName.end()) continue;
        ++passend;
        // Wurzel des Clip-Skeletts, die in der Figur einen Eltern hat (Gesichtsclips: spineC
        // liegt im Gesichtsraum, in der Figur tief in der Koerperkette) - Ruhelage behalten.
        if (s.wurzel && !z.knochen[it->second].istWurzel) continue;
        aus[it->second] = &s;
    }
    return aus;
}

bool PasstClip(const js::AnimClip& c, const ZielSkelett& z, size_t passend) {
    // Clip fuer ein Skelett der Figur passt immer - auch wenn er Spuren fuer Teile hat, die hier fehlen
    // (Dagans additive Clips: 900 Spuren samt Gesicht, 248 davon in der Figur).
    if (passend > 0)
        for (const std::string& s : z.skelette) if (js::Lower(s) == js::Lower(c.skeletonPath)) return true;
    size_t mitName = 0;
    for (const js::AnimTrack& s : c.tracks) if (!s.bone.empty()) ++mitName;
    return passend > 0 && passend * 2 >= mitName;
}

// Lokale Lage (Max) bei Frame k
Matrix3 LokalBei(const Bein& b, const js::AnimTrack* s, int k, bool wurzelBewegung, float mass) {
    if (s == nullptr || (b.istWurzel && !wurzelBewegung)) return b.ruhe;
    const js::M34 l = js::M34::From(&s->rot[static_cast<size_t>(k) * 4], &s->pos[static_cast<size_t>(k) * 3], &s->scl[static_cast<size_t>(k) * 3]);
    Matrix3 m = ZuMax(l, mass);
    if (s->retarget == js::RT_Animation || b.istWurzel) return m;
    // Knochenlaengen der Figur statt der des Clips, Formeln wie FAnimationRuntime::RetargetBoneTransform
    const Point3 figur = b.ruhe.GetRow(3);
    if (s->retarget == js::RT_Skeleton) { m.SetRow(3, figur); return m; }
    const Matrix3 bezug = ZuMax(js::M34::From(s->bezug.rot, s->bezug.pos, s->bezug.scale), mass);
    const Point3 t = m.GetRow(3), q = bezug.GetRow(3);
    if (s->retarget == js::RT_AnimationScaled) {
        const float lq = Length(q);
        m.SetRow(3, lq > 1e-4f ? t * (Length(figur) / lq) : t);
        return m;
    }
    if (s->retarget == js::RT_AnimationRelative) {
        // UE: q = Clip * Skelett^-1 * Figur; Max rechnet mit Zeilenvektoren, also umgekehrte Reihenfolge
        Matrix3 rf = b.ruhe, rq = bezug;
        rf.SetRow(3, Point3(0, 0, 0));
        rq.SetRow(3, Point3(0, 0, 0));
        m.SetRow(3, Point3(0, 0, 0));
        m = rf * Inverse(rq) * m;
    }
    m.SetRow(3, t + figur - q);
    return m;
}

// Keys setzen mit fortlaufendem Quaternion-Vorzeichen; Skalierung nur, wo sie von 1 abweicht.
struct KeySetzer {
    Control* rot = nullptr;
    Control* pos = nullptr;
    Control* scl = nullptr;
    bool mitSkala = false;
    Quat vorher;
    bool erster = true;
    size_t keys = 0, flips = 0;
    void Setze(TimeValue t, const Matrix3& l) {
        Point3 ax[3] = { l.GetRow(0), l.GetRow(1), l.GetRow(2) };
        Point3 sk(Length(ax[0]), Length(ax[1]), Length(ax[2]));
        Matrix3 r;
        r.IdentityMatrix();
        for (int i = 0; i < 3; ++i) r.SetRow(i, (&sk.x)[i] > 1e-8f ? ax[i] / (&sk.x)[i] : ax[i]);
        Quat q(r);
        if (!erster && (q.x * vorher.x + q.y * vorher.y + q.z * vorher.z + q.w * vorher.w) < 0.0f) {
            q = Quat(-q.x, -q.y, -q.z, -q.w);
            ++flips;
        }
        erster = false;
        vorher = q;
        Point3 p = l.GetRow(3);
        rot->SetValue(t, &q, 1, CTRL_ABSOLUTE);
        pos->SetValue(t, &p, 1, CTRL_ABSOLUTE);
        if (mitSkala && scl != nullptr) {
            ScaleValue sv(sk);
            scl->SetValue(t, &sv, 1, CTRL_ABSOLUTE);
        }
        ++keys;
    }
};

bool HatSkala(const js::AnimTrack* s) {
    if (s == nullptr) return false;
    for (float v : s->scl) if (std::fabs(v - 1.0f) > 1e-3f) return true;
    return false;
}

#if defined(MAX_RELEASE) && (MAX_RELEASE >= 24000)
bool FuehreSkript(const std::wstring& skript) {
    return ExecuteMAXScriptScript(skript.c_str(), MAXScript::ScriptSource::NonEmbedded, TRUE) != FALSE;
}
#else
bool FuehreSkript(const std::wstring& skript) {
    return ExecuteMAXScriptScript(skript.c_str(), TRUE) != FALSE;
}
#endif

std::wstring SkriptText(const std::string& s) {
    std::wstring w;
    for (wchar_t c : Breit(s)) {
        if (c == L'\\' || c == L'"') w += L'\\';
        w += c;
    }
    return w;
}

void LoescheNotizspuren(INode* w) {
    while (w != nullptr && w->NumNoteTracks() > 0) w->DeleteNoteTrack(w->GetNoteTrack(0), TRUE);
}

DWORD WINAPI KeinFortschritt(LPVOID) { return 0; }

// Skelett-Cache fuer Clips (Namensaufloesung), je Skelettpfad
const js::RefSkeleton* SkelettFuer(js::Game& g, const std::string& pfad) {
    // je Spiel: beide nennen ihre Skelette /Game/Characters/...
    static std::map<std::string, std::unique_ptr<js::RefSkeleton>> cache;
    const std::string schluessel = std::to_string(g.Spiel()) + "|" + pfad;
    auto it = cache.find(schluessel);
    if (it != cache.end()) return it->second.get();
    auto sk = std::make_unique<js::RefSkeleton>();
    std::string e;
    if (!js::ReadSkeleton(g, pfad, *sk, e)) sk.reset();
    return cache.emplace(schluessel, std::move(sk)).first->second.get();
}

bool LiesEinzelClip(js::Game& g, const std::string& pfad, js::AnimClip& c, std::string& fehler) {
    js::Package pk;
    if (!g.LoadPackage(pfad, pk, fehler)) return false;
    const int e = pk.FindExport("AnimSequence");
    if (e < 0) { fehler = "no AnimSequence"; return false; }
    js::AnimClip info;
    js::ReadAnimInfo(g, pk, e, info);
    const js::RefSkeleton* sk = SkelettFuer(g, info.skeletonPath);
    if (!js::ReadAnimSequence(g, pfad, c, fehler, sk)) return false;
    // additive Clips sind nur eine Differenz: auf ihre eigene Bezugspose legen
    return c.additive.empty() || (sk != nullptr && js::LoeseAdditiv(g, c, *sk, fehler));
}

bool LiesClipRoh(js::Game& g, const std::string& pfad, js::AnimClip& c, std::string& fehler);

bool LiesClip(js::Game& g, const std::string& pfad, js::AnimClip& c, std::string& fehler) {
    if (!LiesClipRoh(g, pfad, c, fehler)) return false;
    if (const js::RefSkeleton* sk = SkelettFuer(g, c.skeletonPath)) js::MerkeRetarget(c, *sk);
    return true;
}

// "basis.uasset|ueberlagerung.uasset": Clip mit Schwerthaltung darueber, gemischt wie im Spiel (js_misch.h)
bool LiesClipRoh(js::Game& g, const std::string& pfad, js::AnimClip& c, std::string& fehler) {
    const size_t trenn = pfad.find('|');
    if (trenn == std::string::npos) return LiesEinzelClip(g, pfad, c, fehler);
    if (!LiesEinzelClip(g, pfad.substr(0, trenn), c, fehler)) return false;
    const js::RefSkeleton* sk = SkelettFuer(g, c.skeletonPath);
    if (sk == nullptr) { fehler = "skeleton not readable"; return false; }
    return js::MischeUeberlagerung(g, c, pfad.substr(trenn + 1), *sk, fehler);
}

// Anzeigename: "hero_NAV_Run_F + hero_NAV_CombatRun_Saber_ADD"
std::string ClipName(const std::string& pfad) {
    const size_t trenn = pfad.find('|');
    if (trenn == std::string::npos) return js::Katalog::Blatt(pfad);
    return js::Katalog::Blatt(pfad.substr(0, trenn)) + " + " + js::Katalog::Blatt(pfad.substr(trenn + 1));
}

} // namespace

std::vector<SzenenFigur> FigurenInSzene() {
    std::vector<SzenenFigur> aus;
    Interface* ip = GetCOREInterface();
    if (ip == nullptr) return aus;
    std::map<std::string, size_t> nachId;
    std::map<std::string, ULONG> neueste;
    for (INode* n : AlleKnoten(ip)) {
        if (NodeProp(n, _T("js_bone")).empty()) continue;
        const std::string id = NodeProp(n, _T("js_id"));
        if (id.empty()) continue;
        auto it = nachId.find(id);
        if (it == nachId.end()) {
            SzenenFigur f;
            f.id = id;
            f.name = NodeProp(n, _T("js_figur"));
            f.skelette = Trenne(NodeProp(n, _T("js_skel")));
            f.eigen = Trenne(NodeProp(n, _T("js_eigen")));
            // Spiel der Figur; aeltere Importe ohne js_spiel stammen aus Survivor.
            f.spiel = NodeProp(n, _T("js_spiel")) == "1" ? 1 : 2;
            it = nachId.emplace(id, aus.size()).first;
            aus.push_back(f);
        }
        aus[it->second].knochen++;
        neueste[id] = std::max(neueste[id], n->GetHandle());
    }
    const std::string gewaehlt = ZielId(ip);
    std::sort(aus.begin(), aus.end(), [&](const SzenenFigur& a, const SzenenFigur& b) {
        if ((a.id == gewaehlt) != (b.id == gewaehlt)) return a.id == gewaehlt;
        return neueste[a.id] > neueste[b.id];
    });
    return aus;
}

bool WendeAnimationAn(js::Game& g, const std::string& animPfad, bool wurzelBewegung, const std::string& id, std::wstring& bericht) {
    Interface* ip = GetCOREInterface();
    LogNeu(("Animation " + animPfad).c_str());
    ZielSkelett z;
    if (!HoleSkelett(ip, id, z)) { bericht = L"No Jedi character (Fallen Order / Survivor) in the scene - import one first."; return false; }
    std::string fehler;
    js::AnimClip c;
    if (!LiesClip(g, animPfad, c, fehler)) {
        Log("FEHLER %s", fehler.c_str());
        bericht = Breit(ClipName(animPfad) + ": " + fehler);
        return false;
    }
    size_t passend = 0;
    const std::vector<const js::AnimTrack*> spuren = SpurenJeKnochen(c, z, passend);
    Log("Clip: %s s, %d Bilder @ %s Hz, %zu Spuren, davon %zu im Skelett (%zu Knochen) der Figur %s, additiv auf '%s'", Dez(c.length, 3).c_str(),
        c.numFrames, Dez(c.rate, 1).c_str(), c.tracks.size(), passend, z.knochen.size(), z.figur.c_str(), c.aufgeloest.c_str());
    if (!PasstClip(c, z, passend)) {
        char b[256];
        std::snprintf(b, sizeof b, "This animation does not fit the character: only %zu of %zu tracks match its skeleton. Nothing changed.",
                      passend, c.tracks.size());
        bericht = Breit(b);
        Log("%s", b);
        return false;
    }
    const int fps = std::max(1, static_cast<int>(std::lround(c.rate)));
    if (GetFrameRate() != fps) SetFrameRate(fps);
    const int tpf = GetTicksPerFrame();
    const float mass = Massstab();
    size_t keys = 0, mitKeys = 0, flips = 0;
    theHold.Suspend();
    ip->DisableSceneRedraw();
    LoescheNotizspuren(ip->GetRootNode());
    SuspendAnimate();
    for (size_t i = 0; i < z.knochen.size(); ++i) {
        const Bein& b = z.knochen[i];
        KeySetzer ks;
        if (!FrischeController(ip, b.n, ks.rot, ks.pos, ks.scl)) continue;
        ks.Setze(0, b.ruhe);                   // Grundwert (ohne Animationsmodus: kein Key)
        ks.keys = 0;
        const js::AnimTrack* s = spuren[i];
        if (s == nullptr) continue;
        ++mitKeys;
        ks.mitSkala = HatSkala(s);
        AnimateOn();
        for (int k = 0; k < c.numFrames; ++k) ks.Setze(static_cast<TimeValue>(k) * tpf, LokalBei(b, s, k, wurzelBewegung, mass));
        AnimateOff();
        keys += ks.keys;
        flips += ks.flips;
    }
    ResumeAnimate();
    ip->SetAnimRange(Interval(0, std::max(1, c.numFrames - 1) * tpf));
    ip->SetTime(0);
    ip->EnableSceneRedraw();
    theHold.Resume();
    ip->RedrawViews(ip->GetTime());
    const std::string name = ClipName(animPfad);
    Log("Fertig: %zu Knochen mit Keys, %zu Keys, %zu Vorzeichenwechsel, Bereich 0..%d", mitKeys, keys, flips, c.numFrames - 1);
    char b[400];
    std::snprintf(b, sizeof b, "%s: %d frames (%s s), %zu of %zu tracks on %s, %zu keys%s", name.c_str(), c.numFrames,
                  Dez(c.length, 2).c_str(), passend, c.tracks.size(), z.figur.c_str(), keys, c.aufgeloest.empty() ? "" : (" (additive, on " + c.aufgeloest + ")").c_str());
    bericht = Breit(b);
    return true;
}

bool WendeFolgeAn(js::Game& g, const std::vector<std::string>& pfade, int abstand, bool notiz, bool wurzelBewegung,
                  const std::string& id, std::vector<Sequenz>& plan, std::wstring& bericht) {
    const auto t0 = std::chrono::steady_clock::now();
    Interface* ip = GetCOREInterface();
    LogNeu(("Folge mit " + std::to_string(pfade.size()) + " Clips").c_str());
    plan.clear();
    ZielSkelett z;
    if (!HoleSkelett(ip, id, z)) { bericht = L"No Jedi character (Fallen Order / Survivor) in the scene - import one first."; return false; }
    abstand = std::max(0, std::min(abstand, 1000));

    std::vector<js::AnimClip> clips;
    std::vector<std::string> namen;
    size_t unpassend = 0, kaputt = 0;
    for (const std::string& pfad : pfade) {
        std::string fehler;
        js::AnimClip c;
        if (!LiesClip(g, pfad, c, fehler)) { ++kaputt; Log("nicht lesbar %s: %s", pfad.c_str(), fehler.c_str()); continue; }
        size_t passend = 0;
        SpurenJeKnochen(c, z, passend);
        if (!PasstClip(c, z, passend)) { ++unpassend; continue; }
        namen.push_back(ClipName(pfad));
        clips.push_back(std::move(c));
    }
    if (clips.empty()) {
        bericht = L"None of the " + std::to_wstring(pfade.size()) + L" clips fits this character - nothing changed.";
        return false;
    }
    // Zeitplan in Bildern (30 fps; Clips mit anderer Rate werden umgerechnet)
    if (GetFrameRate() != 30) SetFrameRate(30);
    const TimeValue tpf = GetTicksPerFrame();
    int at = abstand;
    for (size_t i = 0; i < clips.size(); ++i) {
        Sequenz sq;
        sq.name = namen[i];
        sq.start = at;
        const int bilder = static_cast<int>(std::lround((clips[i].numFrames - 1) * 30.0 / std::max(1.0f, clips[i].rate)));
        sq.ende = at + std::max(1, bilder);
        plan.push_back(sq);
        at = sq.ende + abstand;
    }
    std::vector<std::vector<const js::AnimTrack*>> spuren;
    for (const js::AnimClip& c : clips) { size_t p = 0; spuren.push_back(SpurenJeKnochen(c, z, p)); }

    const float mass = Massstab();
    size_t keys = 0, flips = 0;
    bool abgebrochen = false;
    theHold.Suspend();
    ip->DisableSceneRedraw();
    ip->ProgressStart(_T("Jedi Import: loading animations into the timeline"), TRUE, KeinFortschritt, nullptr);
    SuspendAnimate();
    for (size_t i = 0; i < z.knochen.size() && !abgebrochen; ++i) {
        const Bein& b = z.knochen[i];
        KeySetzer ks;
        if (!FrischeController(ip, b.n, ks.rot, ks.pos, ks.scl)) continue;
        for (size_t c = 0; c < clips.size(); ++c) if (HatSkala(spuren[c][i])) ks.mitSkala = true;
        ks.Setze(0, b.ruhe);
        ks.keys = 0;
        AnimateOn();
        ks.Setze(0, b.ruhe);                                  // Bild 0: Bindepose
        for (size_t c = 0; c < clips.size(); ++c) {
            const TimeValue a = plan[c].start * tpf, e = plan[c].ende * tpf;
            const js::AnimTrack* s = spuren[c][i];
            if (s == nullptr) {
                ks.Setze(a, b.ruhe);
                ks.Setze(e, b.ruhe);
                continue;
            }
            const js::AnimClip& cl = clips[c];
            for (int k = 0; k < cl.numFrames; ++k) {
                TimeValue t = a + static_cast<TimeValue>(std::lround(k * (double)TIME_TICKSPERSEC / std::max(1.0f, cl.rate)));
                if (t > e) t = e;
                ks.Setze(t, LokalBei(b, s, k, wurzelBewegung, mass));
            }
        }
        AnimateOff();
        keys += ks.keys;
        flips += ks.flips;
        ip->ProgressUpdate(static_cast<int>(100.0 * static_cast<double>(i + 1) / static_cast<double>(z.knochen.size())), FALSE);
        if (ip->GetCancel()) abgebrochen = true;
    }
    ResumeAnimate();
    ip->ProgressEnd();
    if (abgebrochen) ip->SetCancel(FALSE);

    size_t notizKeys = 0;
    INode* w = ip->GetRootNode();
    LoescheNotizspuren(w);
    if (notiz && w != nullptr) {
        DefNoteTrack* nt = static_cast<DefNoteTrack*>(NewDefaultNoteTrack());
        if (nt != nullptr) {
            for (const Sequenz& sq : plan) {
                const MSTR text = M(sq.name);
                NoteKey* k0 = new NoteKey(sq.start * tpf, text, 0);
                NoteKey* k1 = new NoteKey(sq.ende * tpf, text, 0);
                nt->keys.Append(1, &k0);
                nt->keys.Append(1, &k1);
            }
            w->AddNoteTrack(nt);
            notizKeys = static_cast<size_t>(nt->keys.Count());
        }
    }
    // Custom Attributes NeoDexSequenceData (Definition wie WhiteoutDex/SWBF2/TFU2)
    bool caOk = false;
    if (notiz) {
        std::wstring namenL, startL, endeL, nlL, rarL, spL, extL, grL;
        for (size_t i = 0; i < plan.size(); ++i) {
            const wchar_t* k = i ? L"," : L"";
            namenL += k + (L"\"" + SkriptText(plan[i].name) + L"\"");
            startL += k + std::to_wstring(plan[i].start);
            endeL += k + std::to_wstring(plan[i].ende);
            nlL += k + std::wstring(L"false");
            rarL += k + std::wstring(L"0.0");
            spL += k + std::wstring(L"0.0");
            extL += k + std::wstring(L"\"\"");
            grL += k + std::wstring(L"\"\"");
        }
        const std::wstring sk =
            L"(\n local ca = undefined\n try (ca = ::NeoDexSequenceCA) catch (ca = undefined)\n"
            L" if (ca == undefined) do ca = attributes \"NeoDexSequenceData\" (\n  parameters main (\n"
            L"   seqNames type:#stringTab tabSizeVariable:true\n   startFrames type:#intTab tabSizeVariable:true\n"
            L"   endFrames type:#intTab tabSizeVariable:true\n   nonLooping type:#boolTab tabSizeVariable:true\n"
            L"   rarity type:#floatTab tabSizeVariable:true\n   moveSpeed type:#floatTab tabSizeVariable:true\n"
            L"   seqExtents type:#stringTab tabSizeVariable:true\n   sharedGroup type:#stringTab tabSizeVariable:true\n  )\n )\n"
            L" for i = custAttributes.count rootNode to 1 by -1 do if (custAttributes.get rootNode i).name == \"NeoDexSequenceData\" do custAttributes.delete rootNode i\n"
            L" custAttributes.add rootNode ca\n"
            L" rootNode.seqNames = #(" + namenL + L")\n rootNode.startFrames = #(" + startL + L")\n rootNode.endFrames = #(" + endeL +
            L")\n rootNode.nonLooping = #(" + nlL + L")\n rootNode.rarity = #(" + rarL + L")\n rootNode.moveSpeed = #(" + spL +
            L")\n rootNode.seqExtents = #(" + extL + L")\n rootNode.sharedGroup = #(" + grL + L")\n OK\n)\n";
        caOk = FuehreSkript(sk);
    }
    ip->SetAnimRange(Interval(0, std::max(1, plan.back().ende) * tpf));
    ip->SetTime(0);
    ip->EnableSceneRedraw();
    theHold.Resume();
    ip->RedrawViews(ip->GetTime());

    const double sek = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    Log("Folge: %zu Clips (%zu passen nicht, %zu nicht lesbar), %zu Knochen, %zu Keys, %zu Vorzeichenwechsel, Bereich 0..%d, %s s, "
        "Notizspur %zu Keys, Custom Attributes %s%s",
        clips.size(), unpassend, kaputt, z.knochen.size(), keys, flips, plan.back().ende, Dez(sek, 1).c_str(), notizKeys,
        notiz ? (caOk ? "ok" : "FEHLGESCHLAGEN") : "aus", abgebrochen ? " - ABGEBROCHEN" : "");
    char b[400];
    std::snprintf(b, sizeof b, "%zu clips in the timeline (gap %d frames, 0 - %d)%s%s; %zu keys in %s s%s%s", clips.size(), abstand,
                  plan.back().ende, unpassend ? (", " + std::to_string(unpassend) + " did not fit").c_str() : "",
                  kaputt ? (", " + std::to_string(kaputt) + " unreadable").c_str() : "", keys, Dez(sek, 1).c_str(),
                  notiz ? "; note track + sequence attributes" : "", abgebrochen ? " - CANCELLED, bones after that keep the bind pose" : "");
    bericht = Breit(b);
    return true;
}

bool LiesSequenzen(std::vector<Sequenz>& aus) {
    aus.clear();
    Interface* ip = GetCOREInterface();
    INode* w = ip ? ip->GetRootNode() : nullptr;
    if (w == nullptr) return false;
    const TimeValue tpf = std::max(1, GetTicksPerFrame());
    for (int i = 0; i < w->NumNoteTracks(); ++i) {
        DefNoteTrack* nt = static_cast<DefNoteTrack*>(w->GetNoteTrack(i));
        if (nt == nullptr) continue;
        for (int k = 0; k + 1 < nt->keys.Count(); ++k) {
            NoteKey* a = nt->keys[k];
            NoteKey* e = nt->keys[k + 1];
            if (a == nullptr || e == nullptr || a->note != e->note) continue;
            Sequenz sq;
            sq.name = Utf8(std::wstring(a->note.data()));
            sq.start = static_cast<int>(a->time / tpf);
            sq.ende = static_cast<int>(e->time / tpf);
            aus.push_back(sq);
            ++k;
        }
    }
    return !aus.empty();
}

void ZeigeBereich(int startBild, int endeBild) {
    Interface* ip = GetCOREInterface();
    if (ip == nullptr) return;
    const TimeValue tpf = GetTicksPerFrame();
    ip->SetAnimRange(Interval(startBild * tpf, std::max(startBild + 1, endeBild) * tpf));
    ip->SetTime(startBild * tpf);
}

uint32_t ThemeFarbe(int welche) { return static_cast<uint32_t>(GetCustSysColor(welche)); }

// ------------------------------------------------------------
//  Datei -> Importieren: .utoc/.pak/.exe des Spiels oeffnet das Fenster
//  (auf dem Spiel, zu dem die Datei gehoert)
// ------------------------------------------------------------
int ImportiereEingang(const MCHAR* pfad, BOOL) {
    std::wstring w = pfad ? pfad : L"";
    // vom Container oder der EXE zum Spielordner hochgehen
    for (int i = 0; i < 5 && !w.empty() && !IstSpielordner(w); ++i) {
        const size_t p = w.find_last_of(L"\\/");
        if (p == std::wstring::npos) break;
        w = w.substr(0, p);
    }
    if (const int nr = SpielVonOrdner(w)) {
        SchreibeEinstellung(SpielordnerSchluessel(nr), w);
        SetzeAktivesSpiel(nr);
    }
    return OeffneFenster() > 0 ? 1 : 0;
}

} // namespace jsi
