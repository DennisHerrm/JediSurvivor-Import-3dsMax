// jsdump - Gegenprobe fuer den Jedi-Survivor-Leser (ohne Max-SDK)
#include "js_misch.h"
#include "js_figur.h"
#include "js_katalog.h"
#include "js_tex.h"
#include "js_bp.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <cmath>
#include <string>

using namespace js;

static const wchar_t* kGame = L"C:\\Program Files\\EA Games\\Jedi Survivor";
static const wchar_t* kGameFo = L"C:\\Program Files\\EA Games\\Jedi Fallen Order";

static void Hex(const uint8_t* p, size_t n, size_t base) {
    for (size_t i = 0; i < n; i += 16) {
        printf("%08zx:", base + i);
        for (size_t k = 0; k < 16 && i + k < n; k++) printf(" %02x", p[i + k]);
        printf("  ");
        for (size_t k = 0; k < 16 && i + k < n; k++) { uint8_t c = p[i + k]; printf("%c", c >= 32 && c < 127 ? c : '.'); }
        printf("\n");
    }
}

int wmain(int argc, wchar_t** argv) {
    // "jsdump -fo ..." = Jedi: Fallen Order statt Survivor
    const wchar_t* spielOrdner = kGame;
    if (argc > 1 && std::wstring(argv[1]) == L"-fo") { spielOrdner = kGameFo; argv++; argc--; }
    if (argc < 2) {
        printf("jsdump info                 Container\n"
               "jsdump liste [filter]       Dateien auflisten\n"
               "jsdump roh <pfad> <ziel>    Paketdaten roh speichern\n"
               "jsdump paket <pfad> [exp]   Exporte + Eigenschaften (+ Hex-Rest des Exports)\n"
               "jsdump klassen <filter> [klasse]  Exportklassen aller passenden Pakete\n");
        return 1;
    }
    std::wstring cmd = argv[1];
    Game g; std::string err;
    if (!g.Open(spielOrdner, err)) { printf("Fehler: %s\n", err.c_str()); return 2; }
    Archive& ar = g.Ar();
    if (cmd == L"info") {
        for (auto& c : ar.Containers()) {
            std::map<int, int> types;
            for (auto& e : c->Entries()) types[e.cid.type]++;
            printf("%-45s %7zu Eintraege %7zu Dateien |", Narrow(c->Name()).c_str(), c->Entries().size(), c->Files().size());
            for (auto& t : types) printf(" t%d:%d", t.first, t.second);
            printf("\n");
        }
        for (auto& p : ar.Paks()) printf("%-45s %7zu Eintraege\n", Narrow(p->Name()).c_str(), p->Eintraege().size());
        printf("Dateien gesamt: %zu (Spiel %d)\n", ar.AllFiles().size(), g.Spiel());
    } else if (cmd == L"liste") {
        std::string f = argc > 2 ? Lower(Narrow(argv[2])) : "";
        for (auto& fr : ar.AllFiles())
            if (f.empty() || Lower(fr.path).find(f) != std::string::npos)
                printf("%s\n", fr.path.c_str());
    } else if (cmd == L"roh" && argc > 3) {
        std::vector<uint8_t> d;
        if (!ar.ReadFile(Narrow(argv[2]), d, err)) { printf("Fehler: %s\n", err.c_str()); return 4; }
        FILE* o = _wfopen(argv[3], L"wb"); fwrite(d.data(), 1, d.size(), o); fclose(o);
        printf("%zu Bytes\n", d.size());
    } else if (cmd == L"paket" && argc > 2) {
        Package pk;
        if (!g.LoadPackage(Narrow(argv[2]), pk, err)) { printf("Fehler: %s\n", err.c_str()); return 3; }
        printf("%s  flags %08x  %zu Namen  %zu Importe  %zu Exporte  bulkStart %llx  Daten %zu\n", pk.name.c_str(), pk.flags, pk.names.size(), pk.ImportCount(), pk.exports.size(),
               (unsigned long long)pk.bulkStart, pk.data.size());
        for (size_t i = 0; i < pk.ImportCount(); i++) {
            std::string pn, on, cn;
            if (g.ResolveImport(pk, (int)i, pn, on, cn)) printf("  imp %2zu %s.%s (%s)\n", i, pn.c_str(), on.c_str(), cn.c_str());
            else if (!pk.legacy) printf("  imp %2zu %016llx ?\n", i, (unsigned long long)pk.imports[i]);
            else printf("  imp %2zu ?\n", i);
        }
        int only = argc > 3 ? _wtoi(argv[3]) : -1;
        for (size_t i = 0; i < pk.exports.size(); i++) {
            const Export& ex = pk.exports[i];
            printf("exp %zu %s : %s  @%llx +%llx\n", i, ex.name.c_str(), ex.className.c_str(),
                   (unsigned long long)ex.dataOffset, (unsigned long long)ex.serialSize);
            if (only >= 0 && (int)i != only) continue;
            Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
            std::vector<Prop> ps;
            bool ok = ReadProps(r, ps);
            std::string s; DumpProps(ps, s, 2);
            printf("%s", s.c_str());
            printf("    -- Eigenschaften %s, Ende bei +%zx von %llx\n", ok ? "ok" : "KAPUTT", r.o, (unsigned long long)ex.serialSize);
            if (only >= 0) Hex(r.p + r.o, std::min<size_t>(r.n - r.o, argc > 4 ? _wtoi(argv[4]) : 512), r.o);
        }
    } else if (cmd == L"mesh" && argc > 2) {
        SkelMesh m; std::string tr;
        bool ok = ReadSkeletalMesh(g, Narrow(argv[2]), m, err, &tr);
        printf("%s", tr.c_str());
        if (!ok) { printf("FEHLER: %s\n", err.c_str()); return 5; }
        printf("%s: %u Verts, %zu Tris, %zu Sektionen, %zu Knochen, %u UV, maxInf %u, Normalen %s\n", m.name.c_str(), m.numVerts,
               m.indices.size() / 3, m.sections.size(), m.skel.bones.size(), m.numUV, m.maxInf, m.nrm.empty() ? "nein" : "ja");
        for (size_t i = 0; i < m.materials.size(); i++) printf("  mat %zu %s (%s)\n", i, m.materials[i].c_str(), m.slotNames[i].c_str());
        // Umlaufsinn gegen die Vertexnormalen (im UE-Raum, rechte-Hand-Kreuzprodukt)
        if (!m.nrm.empty()) {
            size_t gleich = 0, n = 0;
            for (size_t t = 0; t + 2 < m.indices.size(); t += 3 * 7) {
                const float* a = &m.pos[m.indices[t] * 3]; const float* b = &m.pos[m.indices[t + 1] * 3]; const float* c = &m.pos[m.indices[t + 2] * 3];
                float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, w[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
                float x[3] = { u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0] };
                const float* nn = &m.nrm[m.indices[t] * 3];
                if (x[0] * nn[0] + x[1] * nn[1] + x[2] * nn[2] > 0) gleich++;
                n++;
            }
            printf("Umlauf: %zu von %zu Dreiecken mit Kreuzprodukt(a,b,c) in Normalenrichtung\n", gleich, n);
        }
        if (argc > 3) {   // OBJ zur Sichtpruefung
            FILE* o = _wfopen(argv[3], L"w");
            for (uint32_t v = 0; v < m.numVerts; v++) fprintf(o, "v %f %f %f\n", m.pos[v * 3], m.pos[v * 3 + 2], m.pos[v * 3 + 1]);
            for (uint32_t v = 0; v < m.numVerts; v++) fprintf(o, "vt %f %f\n", m.uv[v * m.numUV * 2], 1 - m.uv[v * m.numUV * 2 + 1]);
            for (auto& s : m.sections) {
                fprintf(o, "g sec_mat%d\n", s.material);
                for (uint32_t t = 0; t < s.numTris; t++) {
                    uint32_t a = m.indices[s.baseIndex + t * 3] + 1, b = m.indices[s.baseIndex + t * 3 + 1] + 1, c = m.indices[s.baseIndex + t * 3 + 2] + 1;
                    fprintf(o, "f %u/%u %u/%u %u/%u\n", a, a, b, b, c, c);
                }
            }
            fclose(o);
        }
    } else if (cmd == L"anim" && argc > 2) {
        AnimClip a; std::string tr;
        bool ok = ReadAnimSequence(g, Narrow(argv[2]), a, err, nullptr, &tr);
        printf("%s", tr.c_str());
        if (!ok) { printf("FEHLER: %s\n", err.c_str()); return 5; }
        printf("%s: %d Frames @ %.1f Hz, %zu Spuren\n", a.name.c_str(), a.numFrames, a.rate, a.tracks.size());
        int zeige = argc > 3 ? _wtoi(argv[3]) : 4;
        for (int i = 0; i < (int)a.tracks.size() && i < zeige; i++) {
            const AnimTrack& t = a.tracks[i];
            printf("  %d %s (skel %d)\n", i, t.bone.c_str(), t.skelIndex);
            for (int f = 0; f < a.numFrames; f += std::max(1, a.numFrames / 4))
                printf("    f%-3d rot %.4f %.4f %.4f %.4f  pos %.3f %.3f %.3f  scl %.3f\n", f,
                       t.rot[f * 4], t.rot[f * 4 + 1], t.rot[f * 4 + 2], t.rot[f * 4 + 3],
                       t.pos[f * 3], t.pos[f * 3 + 1], t.pos[f * 3 + 2], t.scl[f * 3]);
        }
    } else if (cmd == L"pose" && argc > 5) {
        // jsdump pose <mesh> <anim|-> <frame> <obj> : Mesh in Pose als OBJ (CPU-Skinning)
        SkelMesh m;
        if (!ReadSkeletalMesh(g, Narrow(argv[2]), m, err)) { printf("FEHLER: %s\n", err.c_str()); return 5; }
        AnimClip a;
        bool hasAnim = std::wstring(argv[3]) != L"-";
        if (hasAnim) {
            // "basis|additiv": additive Pose ueber den Clip legen (wie im Animationsfenster)
            const std::string an = Narrow(argv[3]);
            const size_t tr = an.find('|');
            if (!ReadAnimSequence(g, an.substr(0, tr), a, err)) { printf("FEHLER: %s\n", err.c_str()); return 5; }
            RefSkeleton sk;
            if (!ReadSkeleton(g, a.skeletonPath, sk, err) || !LoeseAdditiv(g, a, sk, err) ||
                (tr != std::string::npos && !MischeUeberlagerung(g, a, an.substr(tr + 1), sk, err))) { printf("FEHLER: %s\n", err.c_str()); return 5; }
        }
        int frame = _wtoi(argv[4]);
        auto mat = [](const float* q, const float* t, const float* s, double* M) {   // 3x4, Spalten-Vektoren
            double x = q[0], y = q[1], z = q[2], w = q[3];
            double R[9] = { 1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y),
                            2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
                            2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y) };
            for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) M[r * 4 + c] = R[r * 3 + c] * s[c]; M[r * 4 + 3] = t[r]; }
        };
        auto mul = [](const double* A, const double* B, double* C) {
            for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) {
                double v = A[r * 4 + 0] * B[0 * 4 + c] + A[r * 4 + 1] * B[1 * 4 + c] + A[r * 4 + 2] * B[2 * 4 + c];
                if (c == 3) v += A[r * 4 + 3];
                C[r * 4 + c] = v;
            }
        };
        auto inv = [](const double* A, double* B) {   // allgemeine 3x3-Inverse + Translation
            double a = A[0], b = A[1], c = A[2], d = A[4], e = A[5], f = A[6], gg = A[8], h = A[9], i = A[10];
            double det = a * (e * i - f * h) - b * (d * i - f * gg) + c * (d * h - e * gg);
            double I[9] = { (e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det,
                            (f * gg - d * i) / det, (a * i - c * gg) / det, (c * d - a * f) / det,
                            (d * h - e * gg) / det, (b * gg - a * h) / det, (a * e - b * d) / det };
            for (int r = 0; r < 3; r++) { for (int k = 0; k < 3; k++) B[r * 4 + k] = I[r * 3 + k];
                B[r * 4 + 3] = -(I[r * 3] * A[3] + I[r * 3 + 1] * A[7] + I[r * 3 + 2] * A[11]); }
        };
        size_t nb = m.skel.bones.size();
        std::vector<double> ref(nb * 12), cur(nb * 12), skin(nb * 12);
        std::vector<int> trackOf(nb, -1);
        RefSkeleton sk; std::vector<int> mapAnim(nb, -1);
        for (size_t t = 0; t < a.tracks.size(); t++) { int b = m.skel.Find(a.tracks[t].bone); if (b >= 0) trackOf[b] = (int)t; }
        for (size_t b = 0; b < nb; b++) {
            const Bone& bn = m.skel.bones[b];
            double L[12], C[12];
            mat(bn.rot, bn.pos, bn.scale, L);
            if (bn.parent >= 0) mul(&ref[bn.parent * 12], L, &ref[b * 12]); else memcpy(&ref[b * 12], L, 96);
            if (trackOf[b] >= 0 && frame < a.numFrames) {
                const AnimTrack& t = a.tracks[trackOf[b]];
                mat(&t.rot[frame * 4], &t.pos[frame * 3], &t.scl[frame * 3], C);
            } else memcpy(C, L, 96);
            if (bn.parent >= 0) mul(&cur[bn.parent * 12], C, &cur[b * 12]); else memcpy(&cur[b * 12], C, 96);
            double Ri[12]; inv(&ref[b * 12], Ri); mul(&cur[b * 12], Ri, &skin[b * 12]);
        }
        FILE* o = _wfopen(argv[5], L"w");
        for (uint32_t v = 0; v < m.numVerts; v++) {
            double p[3] = { 0, 0, 0 }, ws = 0;
            for (uint32_t k = 0; k < m.maxInf; k++) {
                double w = m.infWeight[v * m.maxInf + k] / 255.0; if (w <= 0) continue;
                const double* S = &skin[m.infBone[v * m.maxInf + k] * 12];
                for (int r = 0; r < 3; r++) p[r] += w * (S[r * 4] * m.pos[v * 3] + S[r * 4 + 1] * m.pos[v * 3 + 1] + S[r * 4 + 2] * m.pos[v * 3 + 2] + S[r * 4 + 3]);
                ws += w;
            }
            if (ws > 0) for (auto& c : p) c /= ws;
            fprintf(o, "v %f %f %f\n", p[0], p[2], p[1]);
        }
        for (auto& s : m.sections)
            for (uint32_t t = 0; t < s.numTris; t++)
                fprintf(o, "f %u %u %u\n", m.indices[s.baseIndex + t * 3] + 1, m.indices[s.baseIndex + t * 3 + 1] + 1, m.indices[s.baseIndex + t * 3 + 2] + 1);
        fclose(o);
        printf("ok, %zu Knochen, %zu mit Spur\n", nb, (size_t)std::count_if(trackOf.begin(), trackOf.end(), [](int x) { return x >= 0; }));
    } else if (cmd == L"katalog") {
        Katalog k;
        DWORD t0 = GetTickCount();
        std::wstring cache = argc > 2 ? argv[2] : L"";
        if (!k.Baue(g, cache, err, [](size_t a, size_t b) { printf("  %zu / %zu\n", a, b); fflush(stdout); })) { printf("FEHLER %s\n", err.c_str()); return 5; }
        printf("%zu Meshes, %zu Animationen in %.1f s\n", k.meshes.size(), k.anims.size(), (GetTickCount() - t0) / 1000.0);
        int kat[K_Anzahl] = {}; size_t ohneSkel = 0, animOhne = 0;
        for (auto& m : k.meshes) { kat[m.kategorie]++; if (m.skeleton.empty() || m.skeleton[0] != '/') ohneSkel++; }
        for (auto& a : k.anims) if (a.skeleton.empty() || a.skeleton[0] != '/') animOhne++;
        printf("Kategorien: Cal %d, Figuren %d, Gegenstaende %d, Welt %d; Mesh ohne Skelett %zu, Anim ohne Skelett %zu\n",
               kat[0], kat[1], kat[2], kat[3], ohneSkel, animOhne);
        int fk[K_Anzahl] = {};
        for (auto& f : k.figuren) fk[f.kategorie]++;
        printf("%zu Figuren aus Blueprints: Cal %d, Figuren %d, Gegenstaende %d, Welt %d\n", k.figuren.size(), fk[0], fk[1], fk[2], fk[3]);
        if (argc > 3)
            for (auto& f : k.figuren) {
                printf("%-40s %zu Teile  %-5s %s\n", f.name.c_str(), f.teile.size(), f.ganz ? "GANZ" : "-", f.gruppe.c_str());
            }
    } else if (cmd == L"figur" && argc > 3) {
        // jsdump figur <ziel.obj> <mesh> [mesh ...]
        std::vector<SkelMesh> teile;
        for (int i = 3; i < argc; i++) {
            SkelMesh m;
            if (!ReadSkeletalMesh(g, Narrow(argv[i]), m, err)) { printf("FEHLER %s: %s\n", Narrow(argv[i]).c_str(), err.c_str()); return 5; }
            teile.push_back(std::move(m));
        }
        Figur f; std::string log;
        Vollstaendigkeit vs = PruefeTeile(teile);
        printf("Kopfknochen %d, Kopf %zu, Koerper %zu -> %s\n", vs.hatKopfKnochen ? 1 : 0, vs.kopf, vs.koerper, vs.ok ? "GANZ" : "unvollstaendig");
        BaueFigur(teile, f, log);
        printf("%s", log.c_str());
        FILE* o = _wfopen(argv[2], L"w");
        uint32_t basis = 1;
        for (auto& m : f.teile) {
            fprintf(o, "g %s\n", m.name.c_str());
            for (uint32_t v = 0; v < m.numVerts; v++) fprintf(o, "v %f %f %f\n", m.pos[v * 3], m.pos[v * 3 + 2], m.pos[v * 3 + 1]);
            for (auto& s : m.sections)
                for (uint32_t t = 0; t < s.numTris; t++)
                    fprintf(o, "f %u %u %u\n", m.indices[s.baseIndex + t * 3] + basis, m.indices[s.baseIndex + t * 3 + 1] + basis, m.indices[s.baseIndex + t * 3 + 2] + basis);
            basis += m.numVerts;
        }
        fclose(o);
    } else if (cmd == L"material" && argc > 3) {
        // jsdump material </Game/...> <cacheordner>
        TexturSatz ts; std::vector<std::string> prot;
        bool ok = LoeseMaterial(g, Narrow(argv[2]), argv[3], ts, &prot);
        for (auto& z : prot) printf("%s\n", z.c_str());
        printf("%s farbe=%s normal=%s alpha=%d\n", ok ? "ok" : "NICHTS", Narrow(ts.farbe).c_str(), Narrow(ts.normal).c_str(), ts.alpha);
    } else if (cmd == L"bp" && argc > 2) {
        std::vector<FigurTeil> teile; std::string log;
        bool ok = LoeseBlueprint(g, Narrow(argv[2]), teile, &log, argc > 3);
        printf("%s%s\n", log.c_str(), ok ? "ok" : "KEINE TEILE");
        for (auto& t : teile) {
            printf("  %s", t.mesh.c_str());
            for (auto& m : t.materialien) printf(" [%s]", m.c_str());
            if (!t.socket.empty()) printf("  @%s rel %.2f %.2f %.2f", t.socket.c_str(), t.relPos[0], t.relPos[1], t.relPos[2]);
            printf("\n");
        }
    } else if (cmd == L"figurtest") {
        // Alle Figuren des Katalogs (Characters/): Teile laden, Sockets, zusammenfuehren, Materialien aufloesen
        Katalog k;
        if (!k.Baue(g, argc > 2 ? argv[2] : L"", err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        int n = 0, ok = 0, teile = 0, socket = 0, matOhne = 0, mats = 0;
        std::map<std::string, int> fehler;
        std::set<std::string> matGesehen;
        for (auto& fe : k.figuren) {
            if (fe.kategorie != K_Cal && fe.kategorie != K_Figuren) continue;
            n++;
            std::vector<SkelMesh> ms; std::string log, fl;
            LadeTeile(g, fe.teile, ms, log, fl);
            for (auto& t : fe.teile) if (!t.socket.empty()) socket++;
            teile += (int)ms.size();
            if (!fl.empty()) { fehler[fe.name + ": " + fl]++; }
            if (ms.empty()) continue;
            if (argc > 3) {
                Vollstaendigkeit vs = PruefeTeile(ms);
                printf("VS %-40s %d %7zu %7zu %s\n", fe.name.c_str(), vs.hatKopfKnochen ? 1 : 0, vs.kopf, vs.koerper, fe.ganz ? "GANZ" : "-");
            }
            Figur f; std::string flog;
            if (!BaueFigur(ms, f, flog)) { fehler[fe.name + ": BaueFigur"]++; continue; }
            bool gut = true;
            for (auto& m : f.teile) {
                for (uint32_t v = 0; v < m.numVerts && gut; v++) for (int c = 0; c < 3; c++) if (!std::isfinite(m.pos[v * 3 + c]) || std::fabs(m.pos[v * 3 + c]) > 1e5f) { gut = false; break; }
                for (auto& mp : m.materials) {
                    if (matGesehen.count(mp)) continue;
                    matGesehen.insert(mp);
                    mats++;
                    if (mp.empty() || mp[0] != '/') { matOhne++; fehler["Material nicht aufloesbar in " + m.name + ": " + mp]++; }
                }
            }
            if (!gut) { fehler[fe.name + ": Vertices ausserhalb"]++; continue; }
            ok++;
        }
        printf("%d von %d Figuren ok, %d Teile, %d an Sockets, %d Materialien (%d nicht aufloesbar)\n", ok, n, teile, socket, mats, matOhne);
        for (auto& fx : fehler) printf("  %s\n", fx.first.c_str());
    } else if (cmd == L"loop" && argc > 2) {
        // jsdump loop <anim> [anim ...] : groesster Drehunterschied (Grad) zwischen erstem und letztem Bild
        for (int i = 2; i < argc; i++) {
            AnimClip a;
            if (!ReadAnimSequence(g, Narrow(argv[i]), a, err)) { printf("FEHLER %s: %s\n", Narrow(argv[i]).c_str(), err.c_str()); continue; }
            double maxGrad = 0;
            std::string schlimmster;
            for (const AnimTrack& t : a.tracks) {
                if (t.wurzel || t.rot.size() < 8) continue;
                const std::string bn = Lower(t.bone);
                if (bn.find("attach") != std::string::npos || bn.find("blaster") != std::string::npos || bn.find("weapon") != std::string::npos || bn.find("prop") != std::string::npos) continue;   // Halter, kein Koerper
                const size_t n = t.rot.size() / 4;
                const float* q0 = &t.rot[0];
                const float* q1 = &t.rot[(n - 1) * 4];
                double d = std::fabs(q0[0] * q1[0] + q0[1] * q1[1] + q0[2] * q1[2] + q0[3] * q1[3]);
                const double grad = 2.0 * std::acos(std::min(1.0, d)) * 180.0 / 3.14159265358979;
                if (grad > maxGrad) { maxGrad = grad; schlimmster = t.bone; }
            }
            printf("%-40s %3d Frames  max %.1f Grad (%s)\n", a.name.c_str(), a.numFrames, maxGrad, schlimmster.c_str());
        }
    } else if (cmd == L"delta" && argc > 2) {
        // jsdump delta <additiver Clip> : Knochen, die die additive Pose dreht (Bild 0, > 2 Grad)
        AnimClip a;
        if (!ReadAnimSequence(g, Narrow(argv[2]), a, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        printf("%s additiv '%s', %d Bilder\n", a.name.c_str(), a.additive.c_str(), a.numFrames);
        for (const AnimTrack& t : a.tracks) {
            if (t.rot.size() < 4) continue;
            const double w = std::min(1.0, std::fabs((double)t.rot[3]));
            const double grad = 2.0 * std::acos(w) * 180.0 / 3.14159265358979;
            const double weg = t.pos.size() >= 3 ? std::sqrt(t.pos[0] * t.pos[0] + t.pos[1] * t.pos[1] + t.pos[2] * t.pos[2]) : 0.0;
            if (grad > 2.0 || weg > 1.0) printf("  %-36s %6.1f Grad  %6.2f cm\n", t.bone.c_str(), grad, weg);
        }
    } else if (cmd == L"addtest" && argc > 4) {
        // jsdump addtest <basis> <additiv> <ziel> [bild] [start] : Basis + Ueberlagerung (wie im Plugin gemischt) je
        // Knochen gegen das Ziel (Bild 0) und gegen die Basis; start = nur Knochen, deren Name so beginnt
        AnimClip b, z, roh;
        RefSkeleton sk;
        if (!ReadAnimSequence(g, Narrow(argv[2]), b, err) || !ReadAnimSequence(g, Narrow(argv[4]), z, err) ||
            !ReadSkeleton(g, b.skeletonPath, sk, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        roh = b;
        const int bild = argc > 5 ? _wtoi(argv[5]) : 0;
        const std::string start = argc > 6 ? Lower(Narrow(argv[6])) : "";
        if (!MischeUeberlagerung(g, b, Narrow(argv[3]), sk, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        auto grad = [](const AnimClip& c, const std::string& name, size_t f, const float* p) -> double {
            for (const AnimTrack& t : c.tracks) {
                if (Lower(t.bone) != name || t.rot.size() < 4) continue;
                const float* q = &t.rot[std::min(f, t.rot.size() / 4 - 1) * 4];
                const double dd = std::min(1.0, std::fabs((double)p[0] * q[0] + (double)p[1] * q[1] + (double)p[2] * q[2] + (double)p[3] * q[3]));
                return 2.0 * std::acos(dd) * 180.0 / 3.14159265358979;
            }
            return -1;
        };
        for (const AnimTrack& t : b.tracks) {
            const std::string bn = Lower(t.bone);
            if (t.rot.size() < (size_t)(bild + 1) * 4 || bn.rfind(start, 0) != 0) continue;
            const float* p = &t.rot[(size_t)bild * 4];
            const double zz = grad(z, bn, 0, p), bb = grad(roh, bn, (size_t)bild, p);
            printf("%-34s gegen Ziel %6.2f  gegen Basis %6.2f Grad\n", t.bone.c_str(), zz, bb);
        }
    } else if (cmd == L"addpruef" && argc > 2) {
        // jsdump addpruef <liste> : jeden additiven Clip der Liste auf seine Bezugspose legen; gibt es das Original
        // (gleicher Name ohne "_ADD"), alle Bilder und Knochen dagegen messen
        FILE* li = _wfopen(argv[2], L"r");
        if (!li) { printf("Liste fehlt\n"); return 3; }
        char line[2048];
        std::map<std::string, RefSkeleton> skels;
        printf("datei\tadditiv\tbezugart\tauf\toriginal\tbilder\tbilderorig\tmittel\tmax\tknochen\tbild\twegmax\twegknochen\tskalamin\tskalamax\tkoerpermax\tkoerperknochen\tskalaabw\tskalaknochen\n");
        while (fgets(line, sizeof line, li)) {
            std::string p = line;
            while (!p.empty() && (p.back() == '\n' || p.back() == '\r')) p.pop_back();
            if (p.empty()) continue;
            AnimClip a, o; std::string e;
            if (!ReadAnimSequence(g, p, a, e)) { printf("%s\tFEHLER %s\n", p.c_str(), e.c_str()); continue; }
            if (a.additive.empty()) continue;
            const std::string art = a.additive; const int bezugArt = a.bezugArt;
            auto it = skels.find(a.skeletonPath);
            if (it == skels.end()) { RefSkeleton sk; std::string se; ReadSkeleton(g, a.skeletonPath, sk, se); it = skels.emplace(a.skeletonPath, sk).first; }
            if (!LoeseAdditiv(g, a, it->second, e)) { printf("%s\tFEHLER %s\n", p.c_str(), e.c_str()); continue; }
            double sMin = 9, sMax = -9;
            for (const AnimTrack& t : a.tracks) for (float v : t.scl) { sMin = std::min(sMin, (double)v); sMax = std::max(sMax, (double)v); }
            std::string op = p; const size_t w = Lower(op).rfind("_add");
            bool da = false;
            if (w != std::string::npos) { op.erase(w, 4); std::string oe; da = ReadAnimSequence(g, op, o, oe) && o.additive.empty(); }
            double summe = 0, gMax = 0, wMax = 0; size_t n = 0; std::string gk = "-", wk = "-", kk = "-", sk2 = "-"; int gb = 0; double kMax = 0, sAbw = 0;
            if (da) {
                std::map<std::string, const AnimTrack*> on;
                for (const AnimTrack& t : o.tracks) if (!t.bone.empty()) on[Lower(t.bone)] = &t;
                for (const AnimTrack& t : a.tracks) {
                    auto z = on.find(Lower(t.bone));
                    if (z == on.end()) continue;
                    const size_t nf = std::min(t.rot.size(), z->second->rot.size()) / 4;
                    for (size_t f = 0; f < nf; f++) {
                        const float* x = &t.rot[f * 4]; const float* q = &z->second->rot[f * 4];
                        const double dd = std::min(1.0, std::fabs((double)x[0] * q[0] + (double)x[1] * q[1] + (double)x[2] * q[2] + (double)x[3] * q[3]));
                        const double gr = 2.0 * std::acos(dd) * 180.0 / 3.14159265358979;
                        double d2 = 0;
                        for (int c = 0; c < 3; c++) { const double d = t.pos[f * 3 + c] - z->second->pos[f * 3 + c]; d2 += d * d; }
                        summe += gr; ++n;
                        const std::string ln = Lower(t.bone);
                        auto hat = [&](const char* s) { return ln.find(s) != std::string::npos; };
                        const bool koerper = !hat("attach") && !hat("helper") && !hat("segment") && !hat("prop") && !hat("wall") && !hat("vest") && !hat("bib") &&
                            (hat("spine") || hat("neck") || hat("head") || hat("pelvis") || hat("hip") || hat("_clav") || hat("_shoulder") || hat("_elbow") ||
                             hat("_wrist") || hat("_knee") || hat("_ankle") || hat("_ball") || hat("_fin"));
                        if (koerper && gr > kMax) { kMax = gr; kk = t.bone; }
                        for (int c = 0; c < 3; c++) { const double d = std::fabs(t.scl[f * 3 + c] - z->second->scl[f * 3 + c]); if (d > sAbw) { sAbw = d; sk2 = t.bone; } }
                        if (gr > gMax) { gMax = gr; gk = t.bone; gb = (int)f; }
                        if (std::sqrt(d2) > wMax) { wMax = std::sqrt(d2); wk = t.bone; }
                    }
                }
            }
            printf("%s\t%s\t%d\t%s\t%s\t%d\t%d\t%.3f\t%.2f\t%s\t%d\t%.2f\t%s\t%.3f\t%.3f\t%.2f\t%s\t%.3f\t%s\n", p.c_str(), art.c_str(), bezugArt, a.aufgeloest.c_str(),
                   da ? "ja" : "-", a.numFrames, o.numFrames, n ? summe / n : 0.0, gMax, gk.c_str(), gb, wMax, wk.c_str(), sMin, sMax, kMax, kk.c_str(), sAbw, sk2.c_str());
        }
        fclose(li);
    } else if (cmd == L"teile" && argc > 3) {
        // jsdump teile <cache> <praefix> : Teile der Katalogfiguren, deren Name so beginnt
        Katalog k;
        if (!k.Baue(g, argv[2], err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        const std::string pf = Lower(Narrow(argv[3]));
        for (auto& fe : k.figuren) {
            if (Lower(fe.name).rfind(pf, 0) != 0) continue;
            printf("%s%s\n", fe.name.c_str(), fe.ganz ? "" : "  (unvollstaendig)");
            for (auto& t : fe.teile) printf("    %-12s %s\n", t.slot.c_str(), t.mesh.c_str());
        }
    } else if (cmd == L"eigene" && argc > 2) {
        // jsdump eigene <cache> [figur] : eigene Clips je Figur (Reiter Characters); mit Figur: alle Clips + Schluessel
        Katalog k;
        if (!k.Baue(g, argv[2], err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        const std::string nur = argc > 3 ? Narrow(argv[3]) : std::string();
        for (auto& fe : k.figuren) {
            if (!fe.ganz) continue;
            if (!nur.empty() && _stricmp(fe.name.c_str(), nur.c_str()) != 0) continue;
            std::vector<std::string> ms;
            std::vector<std::string> sk;
            for (auto& t : fe.teile) {
                ms.push_back(t.mesh);
                const std::string datei = "SwGame/Content" + t.mesh.substr(5) + ".uasset";
                for (auto& m : k.meshes) if (_stricmp(m.file.c_str(), datei.c_str()) == 0) { sk.push_back(m.skeleton); break; }
            }
            const std::vector<std::string> eigen = EigeneSchluessel(fe.file, ms, fe.name);
            EigeneClips ec(eigen, sk);
            bool weit = false;
            if (std::none_of(k.anims.begin(), k.anims.end(), [&](const AnimEintrag& a) { return ec.Passt(a); })) { ec = EigeneClips(eigen, sk, true); weit = true; }
            size_t n = 0, alt = 0, cine = 0;
            for (auto& a : k.anims) {
                if (ec.skelette.count(Lower(a.skeleton))) alt++;
                if (!ec.Passt(a)) continue;
                n++;
                if (Lower(a.file).find("/cinematics/") != std::string::npos) cine++;
                if (!nur.empty()) printf("  %s  [%s]\n", a.file.c_str(), a.skeleton.c_str());
            }
            std::string ks;
            for (auto& e : eigen) ks += e + " ";
            printf("%-34s eigene %5zu (Zwischensequenz %4zu)  bisher %5zu  %s\n", fe.name.c_str(), n, cine, alt, ks.c_str());
        }
    } else if (cmd == L"verweise" && argc > 2) {
        // jsdump verweise </Game/...> : alle Pakete, deren Namensliste diesen Paketnamen enthaelt
        const std::string ziel = Lower(Narrow(argv[2]));
        for (auto& fr : ar.AllFiles()) {
            size_t l = fr.path.size();
            if (!(l > 7 && _stricmp(fr.path.c_str() + l - 7, ".uasset") == 0) && !(l > 5 && _stricmp(fr.path.c_str() + l - 5, ".umap") == 0)) continue;
            Package pk;
            if (!g.LoadPackage(fr.path, pk, err)) continue;
            for (auto& n : pk.names) if (Lower(n) == ziel && Lower(pk.name) != ziel) { printf("%s\n", fr.path.c_str()); break; }
        }
    } else if (cmd == L"mapsuche" && argc > 2) {
        // jsdump mapsuche <BP_Name> : Platzierungen in Levels und ihre Mesh-/Customization-Ueberschreibungen
        const std::string klasse = Narrow(argv[2]) + "_C";
        size_t maps = 0, treffer = 0;
        for (auto& fr : ar.AllFiles()) {
            if (fr.path.size() < 5 || _stricmp(fr.path.c_str() + fr.path.size() - 5, ".umap") != 0) continue;
            Package pk;
            if (!g.LoadPackage(fr.path, pk, err)) continue;
            maps++;
            for (size_t i = 0; i < pk.exports.size(); i++) {
                if (pk.exports[i].className != klasse) continue;
                treffer++;
                printf("%s : %s\n", fr.path.c_str(), pk.exports[i].name.c_str());
                for (size_t k = 0; k < pk.exports.size(); k++) {
                    const Export& ex = pk.exports[k];
                    if (pk.legacy ? ex.lOuter != (int32_t)i + 1 : ex.outer != (uint64_t)i) continue;
                    if (ex.className.find("MeshComponent") == std::string::npos) continue;
                    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
                    std::vector<Prop> ps;
                    ReadProps(r, ps);
                    printf("   %s (%s)\n", ex.name.c_str(), ex.className.c_str());
                    for (auto& p : ps) {
                        if (p.name == "SkeletalMesh") printf("      SkeletalMesh %s\n", g.IndexToPath(pk, p.obj).c_str());
                        if (p.name == "DefaultCustomizationsAssets" || p.name == "OverrideMaterials")
                            for (auto& c : p.kids) printf("      %s %s\n", p.name.c_str(), g.IndexToPath(pk, c.obj).c_str());
                    }
                }
            }
        }
        printf("%zu Maps, %zu Platzierungen\n", maps, treffer);
    } else if (cmd == L"bpfigur" && argc > 3) {
        // jsdump bpfigur <ziel.obj> <blueprint> : Figur wie im Spiel, als OBJ
        std::vector<FigurTeil> bt; std::string log, fehler;
        LoeseBlueprint(g, Narrow(argv[3]), bt, nullptr, true);
        std::vector<SkelMesh> teile;
        LadeTeile(g, bt, teile, log, fehler);
        Figur f;
        BaueFigur(teile, f, log);
        printf("%s%s\n", log.c_str(), fehler.c_str());
        FILE* o = _wfopen(argv[2], L"w");
        uint32_t basis = 1;
        for (auto& m : f.teile) {
            fprintf(o, "g %s\n", m.name.c_str());
            for (uint32_t v = 0; v < m.numVerts; v++) fprintf(o, "v %f %f %f\n", m.pos[v * 3], m.pos[v * 3 + 2], m.pos[v * 3 + 1]);
            for (auto& s : m.sections)
                for (uint32_t t = 0; t < s.numTris; t++)
                    fprintf(o, "f %u %u %u\n", m.indices[s.baseIndex + t * 3] + basis, m.indices[s.baseIndex + t * 3 + 1] + basis, m.indices[s.baseIndex + t * 3 + 2] + basis);
            basis += m.numVerts;
        }
        fclose(o);
    } else if (cmd == L"knochen" && argc > 2) {
        SkelMesh m;
        if (!ReadSkeletalMesh(g, Narrow(argv[2]), m, err)) { printf("FEHLER: %s\n", err.c_str()); return 5; }
        for (size_t i = 0; i < m.skel.bones.size(); i++) {
            const Bone& b = m.skel.bones[i];
            printf("%zu\t%s\t%d\t%s\t%.4f %.4f %.4f %.4f\t%.3f %.3f %.3f\n", i, b.name.c_str(), b.parent,
                   b.parent >= 0 ? m.skel.bones[b.parent].name.c_str() : "-", b.rot[0], b.rot[1], b.rot[2], b.rot[3], b.pos[0], b.pos[1], b.pos[2]);
        }
    } else if ((cmd == L"meshtest" || cmd == L"animtest") && argc > 2) {
        // Massentest: Liste mit Paketpfaden (eine Zeile je Paket)
        FILE* li = _wfopen(argv[2], L"r");
        if (!li) { printf("Liste fehlt\n"); return 3; }
        char line[2048]; int n = 0, okc = 0, mitAus = 0, ausSek = 0;
        std::map<std::string, int> fehler;
        std::map<std::string, RefSkeleton> skels;
        while (fgets(line, sizeof line, li)) {
            std::string p = line;
            while (!p.empty() && (p.back() == '\n' || p.back() == '\r')) p.pop_back();
            if (p.empty()) continue;
            n++;
            std::string e;
            bool ok;
            if (cmd == L"meshtest") {
                SkelMesh m;
                ok = ReadSkeletalMesh(g, p, m, e);
                if (ok && m.abgeschaltet) { mitAus++; ausSek += m.abgeschaltet; if (mitAus <= 15) printf("  abgeschaltet %d: %s\n", m.abgeschaltet, p.c_str()); }
                if (ok) {
                    // Plausibilitaet: Indizes im Bereich, Gewichte summieren ~255
                    for (uint32_t ix : m.indices) if (ix >= m.numVerts) { ok = false; e = "Index ausserhalb"; break; }
                    for (uint32_t v = 0; ok && v < m.numVerts; v++) {
                        int s = 0; for (uint32_t k = 0; k < m.maxInf; k++) s += m.infWeight[v * m.maxInf + k];
                        if (s < 250 || s > 260) { ok = false; e = "Gewichtssumme " + std::to_string(s); }
                    }
                }
            } else {
                AnimClip a;
                Package pk;
                ok = g.LoadPackage(p, pk, e);
                if (ok) {
                    int ei = pk.FindExport("AnimSequence");
                    if (ei < 0) { ok = false; e = "kein AnimSequence"; }
                    else {
                        ReadAnimInfo(g, pk, ei, a);
                        auto it = skels.find(a.skeletonPath);
                        if (it == skels.end()) { RefSkeleton sk; std::string se; ReadSkeleton(g, a.skeletonPath, sk, se); it = skels.emplace(a.skeletonPath, sk).first; }
                        ok = ReadAnimSequence(g, p, a, e, it->second.bones.empty() ? nullptr : &it->second);
                    }
                }
            }
            if (ok) okc++;
            else { fehler[e]++; if (fehler[e] <= 3) printf("  %s: %s\n", p.c_str(), e.c_str()); }
            if (n % 500 == 0) { printf("... %d (%d ok)\n", n, okc); fflush(stdout); }
        }
        fclose(li);
        printf("%d von %d ok\n", okc, n);
        if (mitAus) printf("%d Meshes mit zusammen %d abgeschalteten Sektionen (verworfen)\n", mitAus, ausSek);
        for (auto& f : fehler) printf("%6d x %s\n", f.second, f.first.c_str());
    } else if (cmd == L"animpruef" && argc > 3) {
        // jsdump animpruef <liste> <mesh> : je Clip eine TSV-Zeile - Additiv-Art, Bezugspose, Knochenlaengen gegen
        // die Ruhelage des Meshes, Skalierung, fehlende Spuren, groesster Sprung zwischen zwei Bildern
        SkelMesh m;
        if (!ReadSkeletalMesh(g, Narrow(argv[3]), m, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        FILE* li = _wfopen(argv[2], L"r");
        if (!li) { printf("Liste fehlt\n"); return 3; }
        char line[2048];
        std::map<std::string, RefSkeleton> skels;
        printf("datei\tadditiv\tbezugart\tbezug\tbezugbild\tquelle\tratescale\tbilder\thz\tspuren\tlaengeabw\tlaengeknochen\tskala\tskalaknochen\tsprung\tsprungknochen\tsprungbild\tfehlend\n");
        while (fgets(line, sizeof line, li)) {
            std::string p = line;
            while (!p.empty() && (p.back() == '\n' || p.back() == '\r')) p.pop_back();
            if (p.empty()) continue;
            Package pk; std::string e;
            if (!g.LoadPackage(p, pk, e)) { printf("%s\tFEHLER %s\n", p.c_str(), e.c_str()); continue; }
            const int ei = pk.FindExport("AnimSequence");
            if (ei < 0) { printf("%s\tkein AnimSequence\n", p.c_str()); continue; }
            const Export& ex = pk.exports[ei];
            Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
            std::vector<Prop> ps; ReadProps(r, ps);
            auto text = [&](const char* n) -> std::string { const Prop* q = FindProp(ps, n); return q ? (q->str.empty() ? std::to_string(q->num) : q->str) : std::string("-"); };
            std::string bezug = "-";
            if (const Prop* q = FindProp(ps, "RefPoseSeq")) bezug = g.IndexToPath(pk, q->obj, true);
            AnimClip a;
            ReadAnimInfo(g, pk, ei, a);
            auto it = skels.find(a.skeletonPath);
            if (it == skels.end()) { RefSkeleton sk; std::string se; ReadSkeleton(g, a.skeletonPath, sk, se); it = skels.emplace(a.skeletonPath, sk).first; }
            if (!ReadAnimSequence(g, p, a, e, it->second.bones.empty() ? nullptr : &it->second)) { printf("%s\tFEHLER %s\n", p.c_str(), e.c_str()); continue; }
            double lMax = 0, sMax = 0, jMax = 0; std::string lk = "-", sk = "-", jk = "-"; int jb = 0;
            std::set<std::string> da;
            for (const AnimTrack& s : a.tracks) {
                if (s.bone.empty()) continue;
                da.insert(Lower(s.bone));
                const int b = m.skel.Find(s.bone);
                if (b < 0) continue;
                const Bone& bn = m.skel.bones[b];
                const size_t n = s.rot.size() / 4;
                for (size_t k = 0; k < n; k++) {
                    double d2 = 0;
                    for (int c = 0; c < 3; c++) { const double d = s.pos[k * 3 + c] - (a.additive.empty() ? bn.pos[c] : 0.f); d2 += d * d; }
                    if (bn.parent > 0 && std::sqrt(d2) > lMax) { lMax = std::sqrt(d2); lk = s.bone; }
                    for (int c = 0; c < 3; c++) { const double d = std::fabs(s.scl[k * 3 + c] - (a.additive.empty() ? bn.scale[c] : 0.f)); if (d > sMax) { sMax = d; sk = s.bone; } }
                    if (k > 0) {
                        const float* q0 = &s.rot[(k - 1) * 4]; const float* q1 = &s.rot[k * 4];
                        const double dd = std::min(1.0, std::fabs((double)q0[0] * q1[0] + (double)q0[1] * q1[1] + (double)q0[2] * q1[2] + (double)q0[3] * q1[3]));
                        const double gr = 2.0 * std::acos(dd) * 180.0 / 3.14159265358979;
                        if (gr > jMax) { jMax = gr; jk = s.bone; jb = (int)k; }
                    }
                }
            }
            std::string fehlt; int nf = 0;
            for (const Bone& bn : m.skel.bones) if (!da.count(Lower(bn.name)) && it->second.Find(bn.name) >= 0) { nf++; if (nf <= 30) fehlt += bn.name + " "; }
            printf("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%d\t%.1f\t%zu\t%.2f\t%s\t%.3f\t%s\t%.1f\t%s\t%d\t%d %s\n", p.c_str(), a.additive.empty() ? "-" : a.additive.c_str(),
                   text("RefPoseType").c_str(), bezug.c_str(), text("RefFrameIndex").c_str(), text("RetargetSource").c_str(), text("RateScale").c_str(), a.numFrames, a.rate, a.tracks.size(),
                   lMax, lk.c_str(), sMax, sk.c_str(), jMax, jk.c_str(), jb, nf, fehlt.c_str());
        }
        fclose(li);
    } else if (cmd == L"abgraph" && argc > 2) {
        // jsdump abgraph <AnimBlueprint> : Knoten des Animationsgraphen (Default__..._C) mit allen Werten,
        // Objektverweise aufgeloest - zeigt, welche Clips das Spiel wie mischt (LinkID = Eingang)
        Package pk;
        if (!g.LoadPackage(Narrow(argv[2]), pk, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        struct Aus {
            Game& g; Package& pk;
            void Zeig(const std::vector<Prop>& ps, int ind) {
                for (auto& p : ps) {
                    printf("%*s%s", ind * 2, "", p.name.c_str());
                    if (p.arrayIndex) printf("[%d]", p.arrayIndex);
                    if (!p.structName.empty()) printf(" <%s>", p.structName.c_str());
                    if (p.type == "ObjectProperty" || p.obj != 0) printf(" = %s", g.IndexToPath(pk, p.obj, true).c_str());
                    else if (!p.str.empty()) printf(" = %s", p.str.c_str());
                    else if (!p.vec.empty()) { printf(" ="); for (double v : p.vec) printf(" %g", v); }
                    else if (p.kids.empty()) printf(" = %g", p.num);
                    printf("\n");
                    Zeig(p.kids, ind + 1);
                }
            }
        } aus{ g, pk };
        for (const Export& ex : pk.exports) {
            if (ex.name.rfind("Default__", 0) != 0) { printf("# %s (%s)\n", ex.name.c_str(), ex.className.c_str()); continue; }
            Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
            std::vector<Prop> ps;
            const bool ok = ReadProps(r, ps);
            printf("== %s (%s) %zu Eigenschaften%s\n", ex.name.c_str(), ex.className.c_str(), ps.size(), ok ? "" : " [unvollstaendig]");
            aus.Zeig(ps, 1);
        }
    } else if (cmd == L"skelmodi" && argc > 2) {
        // jsdump skelmodi <skelett> [mesh] : Retarget-Art der Verschiebung je Knochen; mit Mesh: Ruhelage Mesh gegen Skelett
        Package pk;
        if (!g.LoadPackage(Narrow(argv[2]), pk, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        RefSkeleton sk;
        if (!ReadSkeleton(g, Narrow(argv[2]), sk, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        const int ei = pk.FindExport("Skeleton");
        const Export& ex = pk.exports[ei];
        Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
        std::vector<Prop> ps; ReadProps(r, ps);
        std::map<std::string, std::vector<std::string>> modi;
        if (const Prop* bt = FindProp(ps, "BoneTree"))
            for (size_t i = 0; i < bt->kids.size(); i++) {
                const Prop* q = bt->kids[i].Get("TranslationRetargetingMode");
                modi[q ? q->str : std::string("-")].push_back(i < sk.bones.size() ? sk.bones[i].name : "?");
            }
        for (auto& x : modi) { printf("%5zu %s:", x.second.size(), x.first.c_str()); for (size_t i = 0; i < x.second.size() && i < 12; i++) printf(" %s", x.second[i].c_str()); printf("\n"); }
        for (int k = 3; k < argc; k++) {
            SkelMesh m;
            if (!ReadSkeletalMesh(g, Narrow(argv[k]), m, err)) { printf("FEHLER %s\n", err.c_str()); continue; }
            int n = 0, ab = 0; double mx = 0, mg = 0; std::string wo, wog;
            for (const Bone& b : m.skel.bones) {
                const int s = sk.Find(b.name); if (s < 0) continue;
                const Bone& c = sk.bones[s]; n++;
                const double d = std::sqrt(std::pow(b.pos[0] - c.pos[0], 2) + std::pow(b.pos[1] - c.pos[1], 2) + std::pow(b.pos[2] - c.pos[2], 2));
                const double dd = std::min(1.0, std::fabs((double)b.rot[0] * c.rot[0] + (double)b.rot[1] * c.rot[1] + (double)b.rot[2] * c.rot[2] + (double)b.rot[3] * c.rot[3]));
                const double gr = 2 * std::acos(dd) * 180 / 3.14159265358979;
                if (d > 0.1 || gr > 1) ab++;
                if (d > mx) { mx = d; wo = b.name; } if (gr > mg) { mg = gr; wog = b.name; }
            }
            printf("%s: %d gemeinsame Knochen, %d abweichend, max %.2f cm (%s), max %.1f Grad (%s)\n", m.name.c_str(), n, ab, mx, wo.c_str(), mg, wog.c_str());
        }
    } else if (cmd == L"laengen" && argc > 3) {
        // jsdump laengen <mesh> <clip...> : Knochen mit Laenge von der Figur (RT_*): wie weit laege der Clip daneben?
        SkelMesh m;
        if (!ReadSkeletalMesh(g, Narrow(argv[2]), m, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        for (int k = 3; k < argc; k++) {
            AnimClip a; RefSkeleton sk;
            if (!ReadAnimSequence(g, Narrow(argv[k]), a, err) || !ReadSkeleton(g, a.skeletonPath, sk, err) || !LoeseAdditiv(g, a, sk, err)) { printf("FEHLER %s\n", err.c_str()); continue; }
            MerkeRetarget(a, sk);
            std::vector<std::pair<double, std::string>> ab; double summe = 0;
            for (const AnimTrack& t : a.tracks) {
                const int b = m.skel.Find(t.bone);
                if (t.retarget == RT_Animation || b < 0 || t.pos.size() < 3 || m.skel.bones[b].parent < 0) continue;
                const Bone& f = m.skel.bones[b];
                double d2 = 0;
                for (int c = 0; c < 3; c++) {
                    const double ist = t.pos[c], soll = t.retarget == RT_Skeleton ? f.pos[c] : ist + f.pos[c] - t.bezug.pos[c];
                    d2 += (ist - soll) * (ist - soll);
                }
                ab.push_back({ std::sqrt(d2), t.bone }); summe += std::sqrt(d2);
            }
            std::sort(ab.rbegin(), ab.rend());
            printf("%s auf %s: %zu Knochen, Summe %.1f cm, groesste:", a.name.c_str(), m.name.c_str(), ab.size(), summe);
            for (size_t i = 0; i < ab.size() && i < 9; i++) printf(" %s %.2f", ab[i].second.c_str(), ab[i].first);
            printf("\n");
        }
    } else if (cmd == L"clipvergleich" && argc > 2) {
        // jsdump clipvergleich <liste> : dieselben Clips in Fallen Order und Survivor (Gegenprobe der Leser), je Clip eine TSV-Zeile
        Game h;
        if (!h.Open(spielOrdner == kGameFo ? kGame : kGameFo, err)) { printf("Fehler: %s\n", err.c_str()); return 2; }
        FILE* li = _wfopen(argv[2], L"r");
        if (!li) { printf("Liste fehlt\n"); return 3; }
        char line[2048];
        while (fgets(line, sizeof line, li)) {
            std::string p = line;
            while (!p.empty() && (p.back() == '\n' || p.back() == '\r')) p.pop_back();
            AnimClip a, b; std::string e;
            if (p.empty() || !ReadAnimSequence(g, p, a, e) || !ReadAnimSequence(h, p, b, e)) { printf("%s\tFEHLER %s\n", p.c_str(), e.c_str()); continue; }
            std::map<std::string, const AnimTrack*> bn;
            for (const AnimTrack& s : b.tracks) if (!s.bone.empty()) bn[Lower(s.bone)] = &s;
            double sum = 0, mx = 0; size_t n = 0; std::string wo = "-"; int bild = 0;
            if (a.numFrames == b.numFrames) for (const AnimTrack& s : a.tracks) {
                auto it = bn.find(Lower(s.bone)); if (it == bn.end()) continue;
                const std::string l = Lower(s.bone);
                if (l.find("attach") != std::string::npos || l.find("prop") != std::string::npos || l.find("helper") != std::string::npos) continue;
                for (int k = 0; k < a.numFrames; k++) {
                    const float* q0 = &s.rot[(size_t)k * 4]; const float* q1 = &it->second->rot[(size_t)k * 4];
                    const double dd = std::min(1.0, std::fabs((double)q0[0] * q1[0] + (double)q0[1] * q1[1] + (double)q0[2] * q1[2] + (double)q0[3] * q1[3]));
                    const double gr = 2 * std::acos(dd) * 180 / 3.14159265358979;
                    sum += gr; n++; if (gr > mx) { mx = gr; wo = s.bone; bild = k; }
                }
            }
            printf("%s\t%d\t%d\t%.3f\t%.2f\t%s\t%d\n", p.c_str(), a.numFrames, b.numFrames, n ? sum / n : -1.0, mx, wo.c_str(), bild);
        }
        fclose(li);
    } else if (cmd == L"props" && argc > 3) {
        // jsdump props <paket> <exportname-teil> : getaggte Eigenschaften der passenden Exporte
        Package pk;
        if (!g.LoadPackage(Narrow(argv[2]), pk, err)) { printf("FEHLER %s\n", err.c_str()); return 5; }
        const std::string such = Lower(Narrow(argv[3]));
        for (const Export& ex : pk.exports) {
            if (Lower(ex.name).find(such) == std::string::npos) continue;
            Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
            std::vector<Prop> ps;
            const bool ok = ReadProps(r, ps);
            std::string s;
            DumpProps(ps, s, 1);
            printf("== %s (%s)%s\n%s", ex.name.c_str(), ex.className.c_str(), ok ? "" : " [unvollstaendig]", s.c_str());
        }
    } else if (cmd == L"klassen" && argc > 2) {
        std::string f = Lower(Narrow(argv[2]));
        std::string want = argc > 3 ? Narrow(argv[3]) : "";
        std::map<std::string, int> cnt;
        for (auto& fr : ar.AllFiles()) {
            if (fr.path.size() < 7 || fr.path.compare(fr.path.size() - 7, 7, ".uasset") != 0) continue;
            if (Lower(fr.path).find(f) == std::string::npos) continue;
            Package pk;
            if (!g.LoadPackage(fr.path, pk, err)) continue;
            for (auto& ex : pk.exports) {
                cnt[ex.className]++;
                if (!want.empty() && ex.className == want) printf("%s\n", fr.path.c_str());
            }
        }
        if (want.empty()) for (auto& c : cnt) printf("%7d %s\n", c.second, c.first.c_str());
    }
    return 0;
}
