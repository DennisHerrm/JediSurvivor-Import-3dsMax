// js_katalog.cpp - Katalog aufbauen (parallel) und zwischenspeichern
#include "js_katalog.h"
#include "js_anim.h"
#include "js_figur.h"
#include <windows.h>
#include <atomic>
#include <thread>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <charconv>
#include <map>
#include <set>

namespace js {

static const char* kCacheKennung = "JSIKATALOG 9";   // 9: Zahlen immer mit Punkt

std::string Katalog::Blatt(const std::string& file) {
    size_t sl = file.find_last_of('/');
    std::string b = sl == std::string::npos ? file : file.substr(sl + 1);
    size_t dot = b.find_last_of('.');
    return dot == std::string::npos ? b : b.substr(0, dot);
}

std::string Katalog::Gruppe(const std::string& file) {
    size_t c = file.find("/Content/");
    std::string g = c == std::string::npos ? file : file.substr(c + 9);
    if (file.rfind("SwGame/", 0) != 0 && c != std::string::npos) g = file.substr(0, c) + "/" + g;   // Engine/Plugins
    size_t sl = g.find_last_of('/');
    return sl == std::string::npos ? std::string() : g.substr(0, sl);
}

static int KategorieVon(const std::string& file) {
    std::string l = Lower(file);
    if (l.find("swgame/content/characters/hero/") == 0 || l.find("swgame/content/characters/herorevise/") == 0) return K_Cal;
    if (l.find("swgame/content/characters/") == 0) return K_Figuren;
    if (l.find("swgame/content/items/") == 0 || l.find("swgame/content/weapons/") == 0) return K_Gegenstaende;
    return K_Welt;
}

// Schluessel fuer den Cache: Groesse + Zeit aller .utoc/.ucas (Survivor) bzw. .pak (Fallen Order)
static std::string Fingerabdruck(Game& g) {
    std::string s = kCacheKennung;
    if (g.Alt()) s += "|FO 2";   // 2: ohne Kletterkrallen
    std::wstring paks = g.Ar().GameDir() + L"\\SwGame\\Content\\Paks\\";
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((paks + (g.Alt() ? L"*.pak" : L"*.u*")).c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return s;
    std::vector<std::string> teile;
    do {
        char b[400];
        snprintf(b, sizeof b, "|%s:%llu:%llu", Narrow(fd.cFileName).c_str(),
                 ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow,
                 ((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime);
        teile.push_back(b);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    std::sort(teile.begin(), teile.end());
    for (auto& t : teile) s += t;
    return s;
}

static std::vector<std::string> Spalten(const std::string& z) {
    std::vector<std::string> o;
    size_t p = 0;
    while (true) {
        size_t t = z.find('\t', p);
        o.push_back(z.substr(p, t == std::string::npos ? std::string::npos : t - p));
        if (t == std::string::npos) break;
        p = t + 1;
    }
    return o;
}

static float ZahlAus(const std::string& s) {
    float v = 0.f;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

static bool LiesCache(const std::wstring& datei, const std::string& fp, Katalog& k) {
    FILE* f = _wfopen(datei.c_str(), L"rb");
    if (!f) return false;
    std::string inhalt;
    char b[65536]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) inhalt.append(b, n);
    fclose(f);
    size_t p = inhalt.find('\n');
    if (p == std::string::npos || inhalt.substr(0, p) != fp) return false;
    p++;
    while (p < inhalt.size()) {
        size_t e = inhalt.find('\n', p);
        if (e == std::string::npos) e = inhalt.size();
        std::vector<std::string> s = Spalten(inhalt.substr(p, e - p));
        p = e + 1;
        if (s.size() >= 3 && s[0] == "M") {
            MeshEintrag m; m.file = s[1]; m.skeleton = s[2];
            m.name = Katalog::Blatt(m.file); m.gruppe = Katalog::Gruppe(m.file); m.kategorie = KategorieVon(m.file);
            k.meshes.push_back(std::move(m));
        } else if (s.size() >= 5 && s[0] == "B") {
            FigurEintrag fe; fe.file = s[1]; fe.ganz = s[2] == "1"; fe.name = s[3];
            for (size_t i = 4; i < s.size(); i++) {
                // mesh|mat,mat|socket|qx,qy,qz,qw,tx,ty,tz,sx,sy,sz
                FigurTeil t;
                auto teile = [](const std::string& m, char z) {
                    std::vector<std::string> o;
                    size_t q = 0;
                    while (q <= m.size()) { size_t e = m.find(z, q); if (e == std::string::npos) e = m.size(); o.push_back(m.substr(q, e - q)); q = e + 1; }
                    return o;
                };
                const std::vector<std::string> feld = teile(s[i], '|');
                t.mesh = feld[0];
                if (feld.size() > 1 && !feld[1].empty()) t.materialien = teile(feld[1], ',');
                if (feld.size() > 3 && !feld[2].empty()) {
                    t.socket = feld[2];
                    const std::vector<std::string> z = teile(feld[3], ',');
                    if (z.size() >= 10) {
                        for (int c = 0; c < 4; c++) t.relRot[c] = ZahlAus(z[c].c_str());
                        for (int c = 0; c < 3; c++) { t.relPos[c] = ZahlAus(z[4 + c].c_str()); t.relScale[c] = ZahlAus(z[7 + c].c_str()); }
                    }
                }
                if (feld.size() > 4) t.slot = feld[4];
                fe.teile.push_back(t);
            }
            fe.gruppe = Katalog::Gruppe(fe.file); fe.kategorie = KategorieVon(fe.file);
            k.figuren.push_back(std::move(fe));
        } else if (s.size() >= 6 && s[0] == "A") {
            AnimEintrag a; a.file = s[1]; a.skeleton = s[2]; a.frames = atoi(s[3].c_str()); a.laenge = ZahlAus(s[4].c_str()); a.additiv = s[5] == "1";
            a.name = Katalog::Blatt(a.file); a.gruppe = Katalog::Gruppe(a.file);
            k.anims.push_back(std::move(a));
        }
    }
    return !k.meshes.empty();
}

// Zahlen im Cache immer mit Dezimalpunkt: Max stellt die Sprache des Systems ein, printf schrieb dann
// "0,7069991" - und das Komma trennt hier die Felder (Waffen lagen nach dem Einlesen Kilometer entfernt).
static std::string Zahl(float v) {
    char b[48];
    const auto r = std::to_chars(b, b + sizeof b, v);
    return std::string(b, r.ptr);
}

static void SchreibeCache(const std::wstring& datei, const std::string& fp, const Katalog& k) {
    std::wstring tmp = datei + L".neu";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    fprintf(f, "%s\n", fp.c_str());
    for (auto& fi : k.figuren) {
        fprintf(f, "B\t%s\t%d\t%s", fi.file.c_str(), fi.ganz ? 1 : 0, fi.name.c_str());
        for (auto& t : fi.teile) {
            fprintf(f, "\t%s|", t.mesh.c_str());
            for (size_t i = 0; i < t.materialien.size(); i++) fprintf(f, "%s%s", i ? "," : "", t.materialien[i].c_str());
            fprintf(f, "|%s|", t.socket.c_str());
            if (!t.socket.empty())
                fprintf(f, "%s,%s,%s,%s,%s,%s,%s,%s,%s,%s", Zahl(t.relRot[0]).c_str(), Zahl(t.relRot[1]).c_str(), Zahl(t.relRot[2]).c_str(),
                        Zahl(t.relRot[3]).c_str(), Zahl(t.relPos[0]).c_str(), Zahl(t.relPos[1]).c_str(), Zahl(t.relPos[2]).c_str(),
                        Zahl(t.relScale[0]).c_str(), Zahl(t.relScale[1]).c_str(), Zahl(t.relScale[2]).c_str());
            fprintf(f, "|%s", t.slot.c_str());
        }
        fprintf(f, "\n");
    }
    for (auto& m : k.meshes) fprintf(f, "M\t%s\t%s\n", m.file.c_str(), m.skeleton.c_str());
    for (auto& a : k.anims) fprintf(f, "A\t%s\t%s\t%d\t%s\t%d\n", a.file.c_str(), a.skeleton.c_str(), a.frames, Zahl(a.laenge).c_str(), a.additiv ? 1 : 0);
    fclose(f);
    MoveFileExW(tmp.c_str(), datei.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ------------------------------------------------------------
//  Cal-Kostueme: das Spiel hat keine fertigen Outfits, nur Teile je Slot (Jacke, Hemd, Hose,
//  Haare, Holster). Die Teile gleichen Namens (Wanderer, Hunter ...) bilden ein Outfit. Jede
//  Jacke waehlt per AltMeshTags ("Customization.Hero.Shirt.DefaultB") die Hemd-/Hosenvariante,
//  die darunter passt - wie im Spiel.
// ------------------------------------------------------------
namespace {

struct Stueck {
    FigurTeil t;
    std::vector<std::string> slots, tags;
    std::string da;     // DA-Name ("DA_Hero_ShirtDefaultVersionA"), leer fuer Nicht-Customization (Hero_common)
};

const char* const kCalDA = "/Game/Characters/Hero/Logic/Definitions/Customization/";

bool LiesStueck(Game& g, const std::string& da, Stueck& s) {
    s = Stueck();
    if (!LiesCustomization(g, da, s.t, false, &s.slots, &s.tags)) return false;
    s.da = Katalog::Blatt(da);
    return true;
}

// "DA_Hero_ShirtDefaultVersionA" -> "Default", "DA_Hero_TankTopAVersionA" -> "TankTopA", "DA_Hero_PantsHunter" -> "Hunter"
std::string StueckFamilie(const std::string& da) {
    std::string f = da;
    if (f.rfind("DA_Hero_", 0) == 0) f = f.substr(8);
    for (const char* v : { "Shirt", "Pants" })
        if (f.rfind(v, 0) == 0) { f = f.substr(strlen(v)); break; }
    const size_t v = f.rfind("Version");
    if (v != std::string::npos && v + 8 == f.size()) f = f.substr(0, v);
    return f;
}

// Variante <buchstabe> eines Meshes: Hero_shirtDefaultVersionA_aux -> Hero_shirtDefaultVersionB ...
std::string Variante(const std::string& mesh, const std::string& typ, const std::string& familie, char buchstabe,
                     const std::map<std::string, std::string>& alle) {
    const size_t sl = mesh.find_last_of('/');
    const std::string ordner = mesh.substr(0, sl + 1), blatt = mesh.substr(sl + 1);
    std::vector<std::string> kand;
    std::string vor = blatt, nach;
    const size_t v = blatt.rfind("Version");
    if (v != std::string::npos && v + 7 < blatt.size()) { vor = blatt.substr(0, v); nach = blatt.substr(v + 8); }
    const std::string L(1, buchstabe);
    for (int durchgang = 0; durchgang < 2; ++durchgang) {
        kand.push_back(vor + "Version" + L + nach);
        kand.push_back(vor + "Version" + L);
        kand.push_back(vor + "Version" + L + "_aux");
        kand.push_back(vor + "Version" + L + "_Hvk_ClothMesh");
        while (!vor.empty() && isdigit(static_cast<unsigned char>(vor.back()))) vor.pop_back();   // Hero_shirtJFO1 -> Hero_shirtJFO
    }
    const std::string t = typ == "Shirt" ? "shirt" : "pants";
    for (const char* e : { "", "_aux", "_Hvk_ClothMesh" }) kand.push_back("Hero_" + t + familie + "Version" + L + e);
    for (const std::string& k : kand) {
        auto it = alle.find(Lower(ordner + k));
        if (it != alle.end()) return it->second;
    }
    return std::string();
}

std::vector<FigurEintrag> CalKostueme(Game& g, const FigurEintrag& hero, const std::map<std::string, std::string>& meshes) {
    std::vector<FigurEintrag> aus;
    // Grundfigur mit den Slots ihrer Teile (Hero_common hat keinen Slot und bleibt immer)
    std::vector<Stueck> basis;
    for (const FigurTeil& t : hero.teile) {
        Stueck s;
        if (t.quelle.empty() || !LiesStueck(g, t.quelle, s)) s = Stueck();
        s.t = t;
        basis.push_back(s);
    }
    struct Vorlage { std::string name; std::vector<std::string> da; };
    std::vector<Vorlage> vorlagen;
    static const char* const outfits[] = { "Default", "Wanderer", "Hunter", "Commander", "Bomber", "Cowboy", "Mercenary", "ShinCal",
                                           "HanSolo", "LukeSkywalker", "ObiWan", "JFO", "Jedi", "ISBOfficer" };
    for (const char* o : outfits) {
        const std::string f = o;
        Vorlage v{ "Cal_" + f, { "Jacket/DA_Hero_Jacket" + f, "Shirt/DA_Hero_Shirt" + f + "VersionA", "Pants/DA_Hero_Pants" + f + "VersionA",
                                 "Pants/DA_Hero_Pants" + f } };
        if (f == "Default") v.da = { "Jacket/DA_Hero_JacketDefault" };
        if (f == "LukeSkywalker") v.da.push_back("HairAJK/DA_Hero_HairLuke");
        if (f == "JFO") v.da.push_back("HairAJK/DA_Hero_HairJFO");
        if (f == "ISBOfficer") v.da.push_back("Holster/DA_Hero_Holster_ISBOfficerDisguise");
        vorlagen.push_back(v);
    }
    for (const char* j : { "Ace", "Aviator", "Bandolier", "Poncho", "Drifter", "Exotic", "Ronin", "Survivor" })
        vorlagen.push_back({ std::string("Cal_") + j, { std::string("Jacket/DA_Hero_Jacket") + j } });
    vorlagen.push_back({ "Cal_Inquisitor", { "MainBody/DA_InquisitorCal" } });
    vorlagen.push_back({ "Cal_JFO_Upgraded", { "MainBody/DA_HeroJFO_Upgraded" } });

    for (const Vorlage& v : vorlagen) {
        std::vector<Stueck> teile = basis;
        size_t neu = 0;
        for (const std::string& d : v.da) {
            Stueck s;
            if (!LiesStueck(g, kCalDA + d, s)) continue;
            // was dieselben Slots belegt, wird ersetzt
            teile.erase(std::remove_if(teile.begin(), teile.end(), [&](const Stueck& b) {
                for (const std::string& x : b.slots)
                    if (std::find(s.slots.begin(), s.slots.end(), x) != s.slots.end()) return true;
                return false;
            }), teile.end());
            teile.push_back(s);
            ++neu;
        }
        if (neu == 0) continue;
        // Tags der Jacke: passende Hemd-/Hosenvariante darunter
        std::vector<std::string> tags;
        for (const Stueck& s : teile) tags.insert(tags.end(), s.tags.begin(), s.tags.end());
        for (Stueck& s : teile) {
            if (s.da.empty() || s.slots.size() != 1) continue;
            const std::string typ = s.slots[0] == "UpperBody" ? "Shirt" : s.slots[0] == "LowerBody" ? "Pants" : "";
            if (typ.empty()) continue;
            const std::string fam = Lower(StueckFamilie(s.da));
            const std::string praefix = "Customization.Hero." + typ + ".";
            for (const std::string& tg : tags) {
                if (tg.rfind(praefix, 0) != 0 || tg.size() < praefix.size() + 2) continue;
                const std::string x = tg.substr(praefix.size());
                const std::string tf = x.substr(0, x.size() - 1);
                if (fam.rfind(Lower(tf), 0) != 0) continue;
                const std::string m = Variante(s.t.mesh, typ, tf, x.back(), meshes);
                if (!m.empty() && _stricmp(m.c_str(), s.t.mesh.c_str()) != 0) { s.t.mesh = m; s.t.materialien.clear(); }
                break;
            }
        }
        FigurEintrag fe;
        fe.file = hero.file;
        fe.name = v.name;
        fe.gruppe = hero.gruppe;
        fe.kategorie = hero.kategorie;
        for (const Stueck& s : teile) fe.teile.push_back(s.t);
        aus.push_back(std::move(fe));
    }
    return aus;
}

} // namespace

bool Katalog::Baue(Game& g, const std::wstring& cacheDatei, std::string& err, const std::function<void(size_t, size_t)>& fortschritt) {
    meshes.clear(); anims.clear(); figuren.clear();
    const std::string fp = Fingerabdruck(g);
    if (!cacheDatei.empty() && LiesCache(cacheDatei, fp, *this)) return true;
    meshes.clear(); anims.clear(); figuren.clear();

    std::vector<const Archive::FileRef*> liste;
    for (auto& fr : g.Ar().AllFiles()) {
        size_t l = fr.path.size();
        if (l > 7 && _stricmp(fr.path.c_str() + l - 7, ".uasset") == 0) liste.push_back(&fr);
    }
    struct Ergebnis { char art = 0; std::string skeleton; int frames = 0; float laenge = 0; bool additiv = false; };
    std::vector<Ergebnis> erg(liste.size());
    std::atomic<size_t> naechster{ 0 }, fertig{ 0 };
    auto arbeit = [&]() {
        for (;;) {
            size_t i = naechster++;
            if (i >= liste.size()) break;
            Package pk; std::string e;
            if (g.LoadPackage(liste[i]->path, pk, e)) {
                int me = pk.FindExport("SkeletalMesh");
                int ae = me < 0 ? pk.FindExport("AnimSequence") : -1;
                bool bp = false, komp = false;
                for (auto& ex : pk.exports) {
                    if (ex.className == "BlueprintGeneratedClass") bp = true;
                    if (ex.className == "SkeletalMeshComponent" || ex.className == "RsActorSkeletalMeshComponent") komp = true;
                }
                if (bp && komp && me < 0) erg[i].art = 'B';
                else if (!pk.exports.empty() && pk.exports[0].className == "RsCustomizationPiece") erg[i].art = 'C';
                else if (me >= 0) {
                    const Export& ex = pk.exports[me];
                    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
                    std::vector<Prop> ps;
                    ReadProps(r, ps);
                    if (const Prop* p = FindProp(ps, "Skeleton")) {
                        std::string path = g.IndexToPath(pk, p->obj, false);
                        size_t dot = path.find('.');
                        erg[i].skeleton = dot == std::string::npos ? path : path.substr(0, dot);
                    }
                    erg[i].art = 'M';
                } else if (ae >= 0) {
                    AnimClip a;
                    ReadAnimInfo(g, pk, ae, a, false);
                    erg[i].art = 'A';
                    erg[i].skeleton = a.skeletonPath;
                    erg[i].frames = a.numFrames;
                    erg[i].laenge = a.length;
                    erg[i].additiv = !a.additive.empty();
                }
            }
            size_t f = ++fertig;
            if (fortschritt && (f % 2000 == 0 || f == liste.size())) fortschritt(f, liste.size());
        }
    };
    unsigned n = std::max(2u, std::min(16u, std::thread::hardware_concurrency()));
    std::vector<std::thread> th;
    for (unsigned t = 0; t < n; t++) th.emplace_back(arbeit);
    for (auto& t : th) t.join();

    // Figuren-Blueprints aufloesen (parallel, nur Schnellaufloesung - threadsicher)
    std::vector<size_t> bps;
    for (size_t i = 0; i < liste.size(); i++) if (erg[i].art == 'B') bps.push_back(i);
    std::vector<std::vector<FigurTeil>> bpTeile(bps.size());
    std::atomic<size_t> nb{ 0 };
    auto bpArbeit = [&]() {
        for (;;) {
            size_t i = nb++;
            if (i >= bps.size()) break;
            LoeseBlueprint(g, liste[bps[i]]->path, bpTeile[i], nullptr, false);
        }
    };
    std::vector<std::thread> th2;
    for (unsigned t = 0; t < n; t++) th2.emplace_back(bpArbeit);
    for (auto& t : th2) t.join();
    // Figuren ohne Kopf: Customization-Teile, die nach der Figur heissen ("BaseFemale_Face_Toa" fuer
    // BP_Toa) - im Spiel setzt die Figur im Level sie ein. Nur Slots, die der Figur noch fehlen.
    std::vector<FigurTeil> stuecke;
    for (size_t i = 0; i < liste.size(); i++) {
        if (erg[i].art != 'C') continue;
        FigurTeil t;
        if (LiesCustomization(g, liste[i]->path, t, false)) stuecke.push_back(t);
    }
    for (size_t i = 0; i < bps.size(); i++) {
        std::vector<FigurTeil>& tl = bpTeile[i];
        if (tl.empty()) continue;
        std::set<std::string> slots, teilMeshes;
        for (auto& t : tl) { if (!t.slot.empty()) slots.insert(t.slot); teilMeshes.insert(Lower(t.mesh)); }
        if (slots.count("Head")) continue;
        std::string name = Lower(Blatt(liste[bps[i]]->path));
        if (name.rfind("bp_", 0) == 0) name = name.substr(3);
        if (name.size() < 3) continue;
        const std::string ende = "_" + name;
        for (const FigurTeil& s : stuecke) {
            const std::string b = Lower(Blatt(s.quelle));
            if (b.size() < ende.size() || b.compare(b.size() - ende.size(), ende.size(), ende) != 0) continue;
            if (s.slot.empty() || slots.count(s.slot) || teilMeshes.count(Lower(s.mesh))) continue;
            slots.insert(s.slot);
            teilMeshes.insert(Lower(s.mesh));
            tl.push_back(s);
        }
    }
    // Gleiche Teilelisten nur einmal (BP_Merrin_Cine == BP_Merrin): der kuerzeste Name gewinnt
    std::map<std::string, size_t> nachTeilen;
    for (size_t i = 0; i < bps.size(); i++) {
        if (bpTeile[i].empty()) continue;
        std::vector<std::string> ms;
        for (auto& t : bpTeile[i]) ms.push_back(Lower(t.mesh));
        std::sort(ms.begin(), ms.end());
        std::string schl;
        for (auto& m : ms) schl += m + ";";
        FigurEintrag f;
        f.file = liste[bps[i]]->path;
        f.teile = bpTeile[i];
        f.name = Blatt(f.file);
        if (f.name.rfind("BP_", 0) == 0) f.name = f.name.substr(3);
        f.gruppe = Gruppe(f.file);
        f.kategorie = KategorieVon(f.file);
        auto it = nachTeilen.find(schl);
        if (it == nachTeilen.end()) { nachTeilen[schl] = figuren.size(); figuren.push_back(std::move(f)); }
        else if (f.name.size() < figuren[it->second].name.size()) figuren[it->second] = std::move(f);
    }
    // Cal-Kostueme neben der Grundfigur
    {
        std::map<std::string, std::string> meshPfade;   // klein -> /Game/...
        for (size_t i = 0; i < liste.size(); i++)
            if (erg[i].art == 'M') {
                std::string pf = liste[i]->path;   // SwGame/Content/...uasset
                if (pf.rfind("SwGame/Content/", 0) == 0) pf = "/Game/" + pf.substr(15);
                const size_t pu = pf.rfind(".uasset");
                if (pu != std::string::npos) pf = pf.substr(0, pu);
                meshPfade[Lower(pf)] = pf;
            }
        for (size_t i = 0, n0 = figuren.size(); i < n0; i++)
            if (_stricmp(figuren[i].name.c_str(), "Hero") == 0) {
                figuren[i].name = "Cal";   // BP_Hero - steht so neben seinen Kostuemen
                std::vector<FigurEintrag> k = CalKostueme(g, figuren[i], meshPfade);
                for (auto& x : k) figuren.push_back(std::move(x));
                break;
            }
    }
    std::sort(figuren.begin(), figuren.end(), [](const FigurEintrag& a, const FigurEintrag& b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });

    // Reiter "Characters": nur ganze Figuren. Einzelwaffen/Requisiten raus, dann je Figur die
    // Geometrie pruefen (Kopf UND Koerper da). Parallel, nur Schnellaufloesung.
    auto requisite = [](const FigurEintrag& fe) {
        const std::string nm = Lower(fe.name);
        static const char* const w[] = { "lightsaber", "weapon", "tkobject", "destruct", "dummy", "bpfx", "mocap", "_viz" };
        for (const char* s : w) if (nm.find(s) != std::string::npos) return true;
        if (nm == "bow" || (nm.size() > 4 && nm.compare(nm.size() - 4, 4, "_leg") == 0)) return true;
        // Hauptteil liegt bei den Gegenstaenden (Items/), nicht bei den Figuren
        return !fe.teile.empty() && Lower(fe.teile.front().mesh).rfind("/game/items/", 0) == 0;
    };
    std::vector<size_t> pruefen;
    for (size_t i = 0; i < figuren.size(); i++)
        if ((figuren[i].kategorie == K_Cal || figuren[i].kategorie == K_Figuren) && !requisite(figuren[i])) pruefen.push_back(i);
    std::atomic<size_t> np{ 0 };
    auto pruefArbeit = [&]() {
        for (;;) {
            size_t i = np++;
            if (i >= pruefen.size()) break;
            FigurEintrag& fe = figuren[pruefen[i]];
            std::vector<SkelMesh> ms;
            for (const FigurTeil& t : fe.teile) {
                SkelMesh m;
                std::string e;
                if (ReadSkeletalMesh(g, t.mesh, m, e, nullptr, false)) ms.push_back(std::move(m));
            }
            fe.ganz = !ms.empty() && PruefeTeile(ms).ok;
        }
    };
    std::vector<std::thread> th3;
    for (unsigned t = 0; t < n; t++) th3.emplace_back(pruefArbeit);
    for (auto& t : th3) t.join();

    for (size_t i = 0; i < liste.size(); i++) {
        const Ergebnis& e = erg[i];
        if (e.art == 'M') {
            MeshEintrag m; m.file = liste[i]->path; m.skeleton = e.skeleton;
            m.name = Blatt(m.file); m.gruppe = Gruppe(m.file); m.kategorie = KategorieVon(m.file);
            meshes.push_back(std::move(m));
        } else if (e.art == 'A') {
            AnimEintrag a; a.file = liste[i]->path; a.skeleton = e.skeleton; a.frames = e.frames; a.laenge = e.laenge; a.additiv = e.additiv;
            a.name = Blatt(a.file); a.gruppe = Gruppe(a.file);
            anims.push_back(std::move(a));
        }
    }
    auto nachPfad = [](const auto& a, const auto& b) { return _stricmp(a.file.c_str(), b.file.c_str()) < 0; };
    std::sort(meshes.begin(), meshes.end(), nachPfad);
    std::sort(anims.begin(), anims.end(), nachPfad);
    if (meshes.empty()) { err = "keine SkeletalMeshes gefunden"; return false; }
    if (!cacheDatei.empty()) SchreibeCache(cacheDatei, fp, *this);
    return true;
}

// ------------------------------------------------------------
//  Eigene Clips einer Figur
// ------------------------------------------------------------
std::string FigurOrdner(const std::string& pfad) {
    const std::string l = Lower(pfad);
    const size_t c = l.find("characters/");
    if (c == std::string::npos) return std::string();
    static const char* const halt[] = { "rig", "animation", "animations", "anim", "anims", "logic", "skeleton", "misc",
                                        "customization", "face", "faceajk", "materials", "textures", "mesh", "meshes" };
    std::string aus = "characters/";
    size_t p = c + 11;
    int teile = 0;
    for (;;) {
        const size_t e = l.find('/', p);
        if (e == std::string::npos) break;          // Dateiname zaehlt nicht
        const std::string seg = l.substr(p, e - p);
        bool stopp = false;
        for (const char* h : halt) if (seg == h) { stopp = true; break; }
        if (stopp) break;
        aus += seg + "/";
        ++teile;
        p = e + 1;
    }
    return teile > 0 ? aus : std::string();
}

static std::string OhneStriche(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), '_'), s.end());
    return Lower(s);
}

std::string ClipAkteur(const std::string& clipName) {
    const std::string l = Lower(clipName);
    size_t e = l.find("_rig");
    if (e == std::string::npos || e == 0) e = l.find('_');
    if (e == std::string::npos || e == 0) return std::string();
    return OhneStriche(l.substr(0, e));
}

// Letzter Ordnername ohne Unterstriche: "characters/cere_ajk/" -> "cereajk"
static std::string OrdnerBlatt(const std::string& f) {
    const size_t e = f.find_last_of('/', f.size() - 2);
    return OhneStriche(f.substr(e + 1, f.size() - e - 2));
}

// Verwandte Ordnernamen: "cereajk"/"cere", "ubermount"/"mount", "greezajk"/"greeze"
static bool Verwandt(const std::string& a, const std::string& b) {
    if (a.size() >= 4 && b.size() >= 4 && (a.find(b) != std::string::npos || b.find(a) != std::string::npos)) return true;
    size_t n = 0;
    while (n < a.size() && n < b.size() && a[n] == b[n]) ++n;
    return n >= 5;
}

std::vector<std::string> EigeneSchluessel(const std::string& blueprint, const std::vector<std::string>& meshes, const std::string& name) {
    // Nur der Ordner der Figur und eng verwandte Ordner. Teile aus fremden Ordnern (Koob traegt Bodes
    // Koerper, Archer den der Sturmtruppen) bringen deren Clips NICHT mit.
    std::set<std::string> o, k;
    const std::string heim = FigurOrdner(blueprint);
    const std::string heimBlatt = heim.empty() ? std::string() : OrdnerBlatt(heim);
    const std::string nameVoll = OhneStriche(name);
    const size_t us = name.find('_');
    const std::string nameStamm = OhneStriche(us == std::string::npos ? name : name.substr(0, us));
    auto gehoert = [&](const std::string& f) {
        if (f.empty()) return false;
        if (!heim.empty() && f.rfind(heim, 0) == 0) return true;    // Unterordner des eigenen
        const std::string b = OrdnerBlatt(f);
        return (!heimBlatt.empty() && Verwandt(b, heimBlatt)) || Verwandt(b, nameVoll);
    };
    if (!heim.empty()) { o.insert(heim); k.insert(heimBlatt); }
    // wo/wk: Rueckfall fuer Figuren ohne eigene Clips (Toa, Partisan): die Ordner aller Teile
    std::set<std::string> wo, wk;
    for (const std::string& m : meshes) {
        const std::string f = FigurOrdner(m);
        if (f.empty()) continue;                   // Waffen/Gegenstaende geben keine Clips vor
        const bool eigen = gehoert(f);
        (eigen ? o : wo).insert(f);
        (eigen ? k : wk).insert(OrdnerBlatt(f));
        // Rig-Name des Teils fuer Zwischensequenzen ("InquisNine_rig" -> "inquisnine")
        const std::string b = Katalog::Blatt(m);
        const size_t e = b.find('_');
        const std::string st = OhneStriche(e == std::string::npos ? b : b.substr(0, e));
        if (st.size() >= 3) (eigen ? k : wk).insert(st);
    }
    if (nameVoll.size() >= 3) k.insert(nameVoll);
    if (nameStamm.size() >= 3) k.insert(nameStamm);
    std::vector<std::string> aus;
    for (const std::string& x : o) aus.push_back("o:" + x);
    for (const std::string& x : k) aus.push_back("k:" + x);
    for (const std::string& x : wo) if (!o.count(x)) aus.push_back("wo:" + x);
    for (const std::string& x : wk) if (!k.count(x)) aus.push_back("wk:" + x);
    return aus;
}

bool IstGesichtsClip(const AnimEintrag& a) {
    const std::string d = Lower(a.file);
    if (d.find("facialanim") != std::string::npos || d.find("/face/") != std::string::npos) return true;
    const std::string sk = Lower(Katalog::Blatt(a.skeleton));
    return sk.find("_face") != std::string::npos;
}

bool IstZwischensequenz(const AnimEintrag& a) {
    return Lower(a.file).find("/cinematics/") != std::string::npos;
}

EigeneClips::EigeneClips(const std::vector<std::string>& eigen, const std::vector<std::string>& sk, bool weit) {
    for (std::string e : eigen) {
        if (e.rfind("w", 0) == 0) { if (!weit) continue; e = e.substr(1); }
        if (e.rfind("o:", 0) == 0) ordner.insert(Lower(e.substr(2)));
        else if (e.rfind("k:", 0) == 0) schluessel.insert(Lower(e.substr(2)));
    }
    for (const std::string& s : sk) skelette.insert(Lower(s));
}

bool EigeneClips::Passt(const AnimEintrag& a) const {
    const std::string datei = Lower(a.file);
    bool meins = false;
    if (datei.find("/cinematics/") != std::string::npos) meins = schluessel.count(ClipAkteur(a.name)) != 0;
    else meins = ordner.count(FigurOrdner(datei)) != 0;
    if (!meins) return false;
    const std::string sk = Lower(a.skeleton);
    if (skelette.count(sk)) return true;
    // Clip im eigenen Ordner auf dem Koerperskelett einer anderen Figur (Cere_ATT_* auf Cals Skelett):
    // passt ueber die Knochennamen. Fremde Skelette aus dem eigenen Ordner (alte Haare, altes Gesicht) nicht.
    const std::string so = FigurOrdner(sk);
    return !so.empty() && !ordner.count(so);
}

} // namespace js
