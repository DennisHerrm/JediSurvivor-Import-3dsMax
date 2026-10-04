// js_katalog.cpp - Katalog aufbauen (parallel) und zwischenspeichern
#include "js_katalog.h"
#include "js_anim.h"
#include <windows.h>
#include <atomic>
#include <thread>
#include <cstdio>
#include <algorithm>

namespace js {

static const char* kCacheKennung = "JSIKATALOG 1";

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

// Schluessel fuer den Cache: Groesse + Zeit aller .utoc/.ucas
static std::string Fingerabdruck(Game& g) {
    std::string s = kCacheKennung;
    std::wstring paks = g.Ar().GameDir() + L"\\SwGame\\Content\\Paks\\";
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((paks + L"*.u*").c_str(), &fd);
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
        } else if (s.size() >= 6 && s[0] == "A") {
            AnimEintrag a; a.file = s[1]; a.skeleton = s[2]; a.frames = atoi(s[3].c_str()); a.laenge = (float)atof(s[4].c_str()); a.additiv = s[5] == "1";
            a.name = Katalog::Blatt(a.file); a.gruppe = Katalog::Gruppe(a.file);
            k.anims.push_back(std::move(a));
        }
    }
    return !k.meshes.empty();
}

static void SchreibeCache(const std::wstring& datei, const std::string& fp, const Katalog& k) {
    std::wstring tmp = datei + L".neu";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    fprintf(f, "%s\n", fp.c_str());
    for (auto& m : k.meshes) fprintf(f, "M\t%s\t%s\n", m.file.c_str(), m.skeleton.c_str());
    for (auto& a : k.anims) fprintf(f, "A\t%s\t%s\t%d\t%.4f\t%d\n", a.file.c_str(), a.skeleton.c_str(), a.frames, a.laenge, a.additiv ? 1 : 0);
    fclose(f);
    MoveFileExW(tmp.c_str(), datei.c_str(), MOVEFILE_REPLACE_EXISTING);
}

bool Katalog::Baue(Game& g, const std::wstring& cacheDatei, std::string& err, const std::function<void(size_t, size_t)>& fortschritt) {
    meshes.clear(); anims.clear();
    const std::string fp = Fingerabdruck(g);
    if (!cacheDatei.empty() && LiesCache(cacheDatei, fp, *this)) return true;
    meshes.clear(); anims.clear();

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
                if (me >= 0) {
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

} // namespace js
