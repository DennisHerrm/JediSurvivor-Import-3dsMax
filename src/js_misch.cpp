// js_misch.cpp - additive Clips und Posenmischung wie im Spiel (beide Spiele)
//
// Quellen: UE-Formeln (FAnimationRuntime::AccumulateLocalSpaceAdditivePose / AccumulateMeshSpaceRotAdditive...),
// Mischplan aus AB_Hero (jsdump abgraph) und den Definitionen DA_Hero_LB_* / DA_Hero_BMask_*.
#include "js_misch.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace js {

namespace {

struct Q4 { double x = 0, y = 0, z = 0, w = 1; };

Q4 Mal(const Q4& a, const Q4& b) {   // Hamilton: erst b, dann a
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
Q4 Kehr(const Q4& a) { return { -a.x, -a.y, -a.z, a.w }; }
Q4 Norm(Q4 a) {
    const double l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z + a.w * a.w);
    if (l < 1e-12) return {};
    a.x /= l; a.y /= l; a.z /= l; a.w /= l;
    return a;
}
Q4 Zwischen(const Q4& a, const Q4& b, double t) {   // NLerp auf dem kurzen Weg, wie die Engine
    const double s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t, r = 1 - t;
    return Norm({ a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s, a.w * r + b.w * s });
}

// Lokale Lage aller Skelettknochen in einem Bild
struct Haltung {
    std::vector<Q4> rot;
    std::vector<double> pos, scl;   // 3 je Knochen
};

Haltung Ruhe(const RefSkeleton& sk) {
    Haltung h;
    for (const Bone& b : sk.bones) {
        h.rot.push_back(Norm({ b.rot[0], b.rot[1], b.rot[2], b.rot[3] }));
        for (int c = 0; c < 3; ++c) { h.pos.push_back(b.pos[c]); h.scl.push_back(b.scale[c]); }
    }
    return h;
}

Haltung Neutral(size_t n) {   // additiv "nichts": Drehung 1, Verschiebung 0, Skalierung 0
    Haltung h;
    h.rot.assign(n, Q4());
    h.pos.assign(n * 3, 0.0);
    h.scl.assign(n * 3, 0.0);
    return h;
}

// Spur je Skelettknochen, nullptr = keine
using Spuren = std::vector<const AnimTrack*>;
Spuren Zuordnung(const AnimClip& a, const RefSkeleton& sk) {
    std::unordered_map<std::string, size_t> idx;
    for (size_t i = 0; i < sk.bones.size(); ++i) idx[Lower(sk.bones[i].name)] = i;
    Spuren s(sk.bones.size(), nullptr);
    for (const AnimTrack& t : a.tracks) {
        if (t.bone.empty() || t.rot.empty()) continue;
        const auto it = idx.find(Lower(t.bone));
        if (it != idx.end()) s[it->second] = &t;
    }
    return s;
}

// Clip bei (auch gebrochenem) Bild ueber die Haltung schreiben
void Schreibe(const Spuren& s, double bild, Haltung& h) {
    for (size_t i = 0; i < s.size(); ++i) {
        const AnimTrack* t = s[i];
        if (t == nullptr) continue;
        const size_t n = t->rot.size() / 4;
        const double p = std::min(std::max(0.0, bild), static_cast<double>(n - 1));
        const size_t a = static_cast<size_t>(p), b = std::min(a + 1, n - 1);
        const double f = p - static_cast<double>(a);
        auto q = [&](size_t k) { return Q4{ t->rot[k * 4], t->rot[k * 4 + 1], t->rot[k * 4 + 2], t->rot[k * 4 + 3] }; };
        h.rot[i] = f > 1e-6 ? Zwischen(q(a), q(b), f) : Norm(q(a));
        for (size_t c = 0; c < 3; ++c) {
            h.pos[i * 3 + c] = t->pos[a * 3 + c] * (1 - f) + t->pos[b * 3 + c] * f;
            h.scl[i * 3 + c] = t->scl[a * 3 + c] * (1 - f) + t->scl[b * 3 + c] * f;
        }
    }
}

// Additive Haltung d auf h legen; gewicht je Knochen (leer = 1)
void Addiere(Haltung& h, const Haltung& d, bool koerperraum, const RefSkeleton& sk, const std::vector<float>& gewicht) {
    const size_t n = h.rot.size();
    std::vector<Q4> alt, neu;
    if (koerperraum) {
        alt.resize(n); neu.resize(n);
        for (size_t i = 0; i < n; ++i) {
            const int e = sk.bones[i].parent;
            alt[i] = e >= 0 ? Mal(alt[static_cast<size_t>(e)], h.rot[i]) : h.rot[i];
        }
    }
    for (size_t i = 0; i < n; ++i) {
        const double g = gewicht.empty() ? 1.0 : gewicht[i];
        if (!koerperraum && g <= 0) continue;
        const Q4 dq = g >= 1 ? d.rot[i] : Zwischen(Q4(), d.rot[i], g);
        if (koerperraum) {
            const int e = sk.bones[i].parent;
            neu[i] = Norm(Mal(dq, alt[i]));
            h.rot[i] = e >= 0 ? Norm(Mal(Kehr(neu[static_cast<size_t>(e)]), neu[i])) : neu[i];
        } else {
            h.rot[i] = Norm(Mal(dq, h.rot[i]));
        }
        for (size_t c = 0; c < 3; ++c) {
            h.pos[i * 3 + c] += g * d.pos[i * 3 + c];
            h.scl[i * 3 + c] *= 1.0 + g * d.scl[i * 3 + c];
        }
    }
}

// Fertige Haltung p mit Gewicht je Knochen einblenden (im Elternraum)
void Blende(Haltung& h, const Haltung& p, const std::vector<float>& gewicht) {
    for (size_t i = 0; i < h.rot.size(); ++i) {
        const double g = gewicht[i];
        if (g <= 0) continue;
        h.rot[i] = g >= 1 ? p.rot[i] : Zwischen(h.rot[i], p.rot[i], g);
        for (size_t c = 0; c < 3; ++c) {
            h.pos[i * 3 + c] += g * (p.pos[i * 3 + c] - h.pos[i * 3 + c]);
            h.scl[i * 3 + c] += g * (p.scl[i * 3 + c] - h.scl[i * 3 + c]);
        }
    }
}

// Haltungen als Clip: Spuren fuer alle Knochen, die in einem der beteiligten Clips vorkommen
void AlsClip(AnimClip& a, const std::vector<Haltung>& bilder, const std::vector<char>& dabei, const RefSkeleton& sk) {
    std::vector<AnimTrack> neu;
    for (size_t i = 0; i < sk.bones.size(); ++i) {
        if (!dabei[i]) continue;
        AnimTrack t;
        t.bone = sk.bones[i].name;
        t.skelIndex = static_cast<int>(i);
        t.wurzel = sk.bones[i].parent < 0;
        for (const Haltung& h : bilder) {
            const Q4& q = h.rot[i];
            for (double v : { q.x, q.y, q.z, q.w }) t.rot.push_back(static_cast<float>(v));
            for (size_t c = 0; c < 3; ++c) { t.pos.push_back(static_cast<float>(h.pos[i * 3 + c])); t.scl.push_back(static_cast<float>(h.scl[i * 3 + c])); }
        }
        neu.push_back(std::move(t));
    }
    a.tracks.swap(neu);
    a.numFrames = static_cast<int>(bilder.size());
}

void Merke(std::vector<char>& dabei, const Spuren& s) { for (size_t i = 0; i < s.size(); ++i) if (s[i] != nullptr) dabei[i] = 1; }

bool KoerperRaum(const AnimClip& a) { return a.additive.find("MeshSpace") != std::string::npos; }

std::string Blatt(const std::string& pfad) {
    std::string b = pfad.substr(pfad.find_last_of('/') + 1);
    const size_t p = b.find('.');
    return p == std::string::npos ? b : b.substr(0, p);
}

bool LoeseTief(Game& g, AnimClip& a, const RefSkeleton& sk, std::string& err, int tiefe) {
    if (a.additive.empty()) return true;
    if (a.numFrames <= 0) { err = "empty clip"; return false; }
    const Spuren delta = Zuordnung(a, sk);
    std::vector<char> dabei(sk.bones.size(), 0);
    Merke(dabei, delta);
    AnimClip bezug;
    bool mitBezug = false;
    // 2 = Bezugsclip auf die Laenge gestreckt, 3 = ein Bild daraus; sonst die Grundpose
    if (a.bezugArt >= 2 && !a.bezugClip.empty() && tiefe < 3) {
        std::string e;
        mitBezug = ReadAnimSequence(g, a.bezugClip, bezug, e) && LoeseTief(g, bezug, sk, e, tiefe + 1) && bezug.numFrames > 0;
    }
    const Spuren basis = mitBezug ? Zuordnung(bezug, sk) : Spuren(sk.bones.size(), nullptr);
    Merke(dabei, basis);
    const Haltung ruhe = Ruhe(sk);
    std::vector<Haltung> bilder;
    bilder.reserve(static_cast<size_t>(a.numFrames));
    for (int k = 0; k < a.numFrames; ++k) {
        Haltung h = ruhe;
        if (mitBezug) {
            const double n = bezug.numFrames;
            // Die Engine rechnet Zeit = Laenge * Bild / Bildzahl
            const double p = a.bezugArt == 2 ? (a.numFrames > 1 ? (n - 1) * k / (a.numFrames - 1) : 0.0) : (n - 1) * std::min(1.0, static_cast<double>(a.bezugBild) / std::max(1, bezug.bilderAsset));
            Schreibe(basis, p, h);
            // Knochen mit Laenge von der Figur: die Engine setzt die Basis auf die Ruhelage, dann kommt die Differenz
            for (size_t i = 0; i < sk.bones.size() && i < sk.retarget.size(); ++i)
                if (sk.retarget[i] == RT_Skeleton) for (size_t c = 0; c < 3; ++c) h.pos[i * 3 + c] = ruhe.pos[i * 3 + c];
        }
        Haltung d = Neutral(sk.bones.size());
        Schreibe(delta, k, d);
        Addiere(h, d, KoerperRaum(a), sk, {});
        bilder.push_back(std::move(h));
    }
    AlsClip(a, bilder, dabei, sk);
    a.additive.clear();
    a.aufgeloest = mitBezug ? Blatt(a.bezugClip) : "bind pose";
    return true;
}

// Knochenmaske RsBoneMask: Wert je Knochen; mit bOverrideChildren fuer den ganzen Ast darunter.
// Es gilt der naechste Eintrag nach oben, nicht genannte Knochen sind 0.
bool LiesMaske(Game& g, const std::string& pfad, const RefSkeleton& sk, std::vector<float>& w, std::string& err) {
    Package pk;
    if (!g.LoadPackage(pfad, pk, err)) return false;
    const int e = pk.FindExport("RsBoneMask");
    if (e < 0) { err = "no RsBoneMask in " + pfad; return false; }
    const Export& ex = pk.exports[static_cast<size_t>(e)];
    Reader r(pk.data.data() + ex.dataOffset, static_cast<size_t>(ex.serialSize), &pk);
    std::vector<Prop> ps;
    if (!ReadProps(r, ps)) { err = "bone mask unreadable"; return false; }
    w.assign(sk.bones.size(), 0.f);
    const Prop* werte = FindProp(ps, "BoneValues");
    if (werte == nullptr) return true;
    std::vector<int> art(sk.bones.size(), 0);   // 1 = nur der Knochen, 2 = mit Ast
    std::vector<float> eigen(sk.bones.size(), 0.f);
    for (const Prop& z : werte->kids) {
        const Prop* ref = z.Get("BoneReference");
        const Prop* name = ref ? ref->Get("BoneName") : nullptr;
        const Prop* wert = z.Get("Value");
        const Prop* ast = z.Get("bOverrideChildren");
        const int i = name ? sk.Find(name->str) : -1;
        if (i < 0) continue;
        eigen[static_cast<size_t>(i)] = wert ? static_cast<float>(wert->num) : 0.f;
        art[static_cast<size_t>(i)] = ast && ast->num != 0 ? 2 : 1;
    }
    std::vector<float> erbe(sk.bones.size(), 0.f);
    for (size_t i = 0; i < sk.bones.size(); ++i) {   // Eltern stehen im Skelett immer vor den Kindern
        const int e2 = sk.bones[i].parent;
        const float vonOben = e2 >= 0 ? erbe[static_cast<size_t>(e2)] : 0.f;
        w[i] = art[i] ? eigen[i] : vonOben;
        erbe[i] = art[i] == 2 ? eigen[i] : vonOben;
    }
    return true;
}

struct Schicht { bool additiv = false; std::vector<float> gewicht; };

bool LiesSchichten(Game& g, const std::string& pfad, const RefSkeleton& sk, std::vector<Schicht>& aus, std::string& err) {
    Package pk;
    if (!g.LoadPackage(pfad, pk, err)) return false;
    const int e = pk.FindExport("RsLayeredBlendDefinition");
    if (e < 0) { err = "no RsLayeredBlendDefinition in " + pfad; return false; }
    const Export& ex = pk.exports[static_cast<size_t>(e)];
    Reader r(pk.data.data() + ex.dataOffset, static_cast<size_t>(ex.serialSize), &pk);
    std::vector<Prop> ps;
    if (!ReadProps(r, ps)) { err = "blend definition unreadable"; return false; }
    const Prop* l = FindProp(ps, "Layers");
    if (l == nullptr) { err = "blend definition without layers"; return false; }
    for (const Prop& z : l->kids) {
        Schicht s;
        const Prop* ad = z.Get("bIsAdditive");
        const Prop* m = z.Get("PerBoneBlendWeights");
        s.additiv = ad && ad->num != 0;
        if (m == nullptr || m->obj == 0) { err = "blend layer without bone mask"; return false; }
        std::string mp = g.IndexToPath(pk, m->obj, true);
        const size_t punkt = mp.find('.');
        if (punkt != std::string::npos) mp.resize(punkt);
        if (!LiesMaske(g, mp, sk, s.gewicht, err)) return false;
        aus.push_back(std::move(s));
    }
    return !aus.empty();
}

bool EndetMit(const std::string& s, const char* ende) {
    const size_t n = std::strlen(ende);
    return s.size() >= n && s.compare(s.size() - n, n, ende) == 0;
}

} // namespace

void MerkeRetarget(AnimClip& a, const RefSkeleton& sk) {
    for (AnimTrack& t : a.tracks) {
        if (t.skelIndex < 0 || static_cast<size_t>(t.skelIndex) >= sk.bones.size() || static_cast<size_t>(t.skelIndex) >= sk.retarget.size()) continue;
        t.retarget = sk.retarget[static_cast<size_t>(t.skelIndex)];
        t.bezug = sk.bones[static_cast<size_t>(t.skelIndex)];
        if (t.retarget == RT_Skeleton && !a.aufgeloest.empty()) t.retarget = RT_RelativVerschiebung;
    }
}

bool LoeseAdditiv(Game& g, AnimClip& a, const RefSkeleton& sk, std::string& err) { return LoeseTief(g, a, sk, err, 0); }

bool MischeUeberlagerung(Game& g, AnimClip& basis, const std::string& addPfad, const RefSkeleton& sk, std::string& err) {
    if (!basis.additive.empty()) { err = "base clip is additive itself"; return false; }
    AnimClip add;
    if (!ReadAnimSequence(g, addPfad, add, err)) return false;
    if (add.additive.empty()) { err = add.name + " is not an additive clip"; return false; }

    // Haltung aus dem Namen: hero_NAV_CombatRun_Saber_ADD -> DA_Hero_LB_Saber
    static const std::string kLB = "/Game/Characters/Hero/Logic/Definitions/LayeredBlendNode/";
    static const std::string kAnim = "/Game/Characters/Hero/Animation/";
    struct Rezept { const char* ende; const char* definition; const char* fingerMaske; const char* fingerClip; };
    static const Rezept rezepte[] = {
        { "_saber_add", "DA_Hero_LB_Saber", "DA_Hero_BMask_SaberFingers", "zTarget/BaseStrafe/Base/hero_NAV_CombatIdle_Saber" },
        { "_twin_add", "DA_Hero_LB_Twin", "DA_Hero_BMask_TwinFingers", "Idles/Hero_Twin_Idle" },
        { "_heavy_add", "DA_Hero_LB_Heavy", nullptr, nullptr },
    };
    const std::string blatt = Lower(Blatt(addPfad));
    const Rezept* rz = nullptr;
    if (blatt.rfind("hero_nav_combat", 0) == 0)
        for (const Rezept& x : rezepte) if (EndetMit(blatt, x.ende)) rz = &x;

    std::vector<Schicht> schichten;
    AnimClip pose, finger;
    std::vector<float> fingerGewicht;
    std::string e;
    if (rz != nullptr) {
        // die fertige Pose heisst wie die additive, nur ohne "_ADD"
        std::string posePfad = addPfad;
        const size_t p = Lower(posePfad).rfind("_add");
        posePfad.erase(p, 4);
        if (!LiesSchichten(g, kLB + rz->definition, sk, schichten, err)) return false;
        if (!ReadAnimSequence(g, posePfad, pose, err) || !LoeseAdditiv(g, pose, sk, err)) return false;
        if (rz->fingerMaske != nullptr && LiesMaske(g, kLB + rz->fingerMaske, sk, fingerGewicht, e) &&
            !(ReadAnimSequence(g, kAnim + rz->fingerClip, finger, e) && LoeseAdditiv(g, finger, sk, e))) fingerGewicht.clear();
    }

    const Spuren sBasis = Zuordnung(basis, sk), sAdd = Zuordnung(add, sk), sPose = Zuordnung(pose, sk), sFinger = Zuordnung(finger, sk);
    std::vector<char> dabei(sk.bones.size(), 0);
    Merke(dabei, sBasis); Merke(dabei, sAdd); Merke(dabei, sPose);
    const Haltung ruhe = Ruhe(sk);
    std::vector<Haltung> bilder;
    bilder.reserve(static_cast<size_t>(basis.numFrames));
    for (int k = 0; k < basis.numFrames; ++k) {
        Haltung h = ruhe;
        Schreibe(sBasis, k, h);
        Haltung d = Neutral(sk.bones.size());
        Schreibe(sAdd, std::min(k, add.numFrames - 1), d);
        if (rz == nullptr) {
            Addiere(h, d, KoerperRaum(add), sk, {});
        } else {
            Haltung p = ruhe;
            Schreibe(sPose, std::min(k, pose.numFrames - 1), p);
            for (const Schicht& s : schichten) {
                if (s.additiv) Addiere(h, d, KoerperRaum(add), sk, s.gewicht);
                else Blende(h, p, s.gewicht);
            }
            if (!fingerGewicht.empty()) {
                Haltung f = ruhe;
                Schreibe(sFinger, 0, f);
                Blende(h, f, fingerGewicht);
            }
        }
        bilder.push_back(std::move(h));
    }
    AlsClip(basis, bilder, dabei, sk);
    basis.name += " + " + add.name;
    return true;
}

} // namespace js
