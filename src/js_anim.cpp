// js_anim.cpp - AnimSequence (UE 4.26 cooked) mit ACL-1.3-Daten
#include "js_anim.h"
#include "js_acl12.h"
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <map>

#pragma warning(push, 0)
#include "acl/core/compressed_clip.h"
#include "acl/algorithm/uniformly_sampled/decoder.h"
#pragma warning(pop)

namespace js {

namespace {
struct Tr {
    std::string* t;
    void operator()(const char* fmt, ...) {
        if (!t) return;
        char b[512]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
        *t += b; *t += "\n";
    }
};

struct Writer : acl::OutputWriter {
    AnimClip* a; int frame;
    void write_bone_rotation(uint16_t i, const acl::Quat_32& q) {
        float* d = &a->tracks[i].rot[(size_t)frame * 4];
        d[0] = acl::quat_get_x(q); d[1] = acl::quat_get_y(q); d[2] = acl::quat_get_z(q); d[3] = acl::quat_get_w(q);
    }
    void write_bone_translation(uint16_t i, const acl::Vector4_32& v) {
        float* d = &a->tracks[i].pos[(size_t)frame * 3];
        d[0] = acl::vector_get_x(v); d[1] = acl::vector_get_y(v); d[2] = acl::vector_get_z(v);
    }
    void write_bone_scale(uint16_t i, const acl::Vector4_32& v) {
        float* d = &a->tracks[i].scl[(size_t)frame * 3];
        d[0] = acl::vector_get_x(v); d[1] = acl::vector_get_y(v); d[2] = acl::vector_get_z(v);
    }
};

// Liest die Eigenschaften und springt an den Anfang der komprimierten Daten.
bool Kopf(Game& g, const Package& pk, int e, AnimClip& a, Reader& r, std::vector<Prop>& ps, bool laden = true) {
    const Export& ex = pk.exports[e];
    a.name = ex.name; a.packageName = pk.name;
    if (!ReadProps(r, ps)) return false;
    if (const Prop* p = FindProp(ps, "Skeleton")) {
        std::string path = g.IndexToPath(pk, p->obj, laden);
        size_t dot = path.find('.');
        a.skeletonPath = dot == std::string::npos ? path : path.substr(0, dot);
    }
    if (const Prop* p = FindProp(ps, "NumFrames")) a.numFrames = (int)p->num;
    if (const Prop* p = FindProp(ps, "SequenceLength")) a.length = (float)p->num;
    if (const Prop* p = FindProp(ps, "bEnableRootMotion")) a.rootMotion = p->num != 0;
    if (const Prop* p = FindProp(ps, "AdditiveAnimType")) if (p->str.find("AAT_None") == std::string::npos) a.additive = p->str;
    a.bilderAsset = a.numFrames;
    if (!a.additive.empty()) {
        if (const Prop* p = FindProp(ps, "RefPoseType")) {
            if (p->str.find("ABPT_RefPose") != std::string::npos) a.bezugArt = 1;
            else if (p->str.find("ABPT_AnimScaled") != std::string::npos) a.bezugArt = 2;
            else if (p->str.find("ABPT_AnimFrame") != std::string::npos) a.bezugArt = 3;
        }
        if (const Prop* p = FindProp(ps, "RefFrameIndex")) a.bezugBild = (int)p->num;
        const Prop* seq = laden ? FindProp(ps, "RefPoseSeq") : nullptr;
        if (seq && seq->obj != 0) {
            const std::string path = g.IndexToPath(pk, seq->obj, true);
            a.bezugClip = path.substr(0, path.find('.'));
        }
    }
    return true;
}
}

namespace {
// ------------------------------------------------------------
//  Klassische UE4-Key-Kompression (Fallen Order: gut 2/3 der Clips)
//  Uebernommen aus dem Shinobi-Striker-Import (UE 4.16, dort erprobt; Bit-Aufteilungen wie in
//  der Engine, nachgelesen in UEViewer - nur die Fakten):
//    AKF_ConstantKeyLerp 0 / VariableKeyLerp 1: 4 Offsets je Spur, globale Formate
//    AKF_PerTrackCompression 2: 2 Offsets je Spur, jede Spur mit eigenem Kopf
//      Kopf u32: Format (4 Bit) | Komponentenmaske (4 Bit, 8 = Zeittabelle) | Keys (24 Bit)
//    Bei Skalenspuren liegen die Daten vor 4.23 Spur fuer Spur hintereinander (T/R/S), die
//    Offsets meinen aber die Lage "wie geplant" - erst umsortieren.
// ------------------------------------------------------------
enum Acf { ACF_None = 0, ACF_Float96NoW, ACF_Fixed48NoW, ACF_IntervalFixed32NoW, ACF_Fixed32NoW, ACF_Float32NoW, ACF_Identity };

struct Strom {
    const uint8_t* p; size_t n; size_t o = 0; bool bad = false;
    template<class T> T get() { T v{}; if (o + sizeof(T) > n) { bad = true; o = n; return v; } memcpy(&v, p + o, sizeof(T)); o += sizeof(T); return v; }
    void ausrichten() { o = (o + 3) & ~(size_t)3; if (o > n) { bad = true; o = n; } }
};

float WAusXyz(float x, float y, float z) { const float w = 1.f - (x * x + y * y + z * z); return w > 0 ? std::sqrt(w) : 0.f; }

struct Spur {
    std::vector<float> v;        // 3 (Vektor) oder 4 (Quaternion) je Key
    std::vector<float> zeit;     // leer = gleichmaessig verteilt
    int n = 0;
};

void Zeiten(Strom& s, int numKeys, int numFrames, Spur& out) {
    out.zeit.clear();
    if (numKeys <= 1) return;
    out.zeit.resize((size_t)numKeys);
    for (int k = 0; k < numKeys; k++) out.zeit[(size_t)k] = numFrames < 256 ? (float)s.get<uint8_t>() : (float)s.get<uint16_t>();
}

void QuatKey(Strom& s, int fmt, int mask, const float mins[3], const float ranges[3], float q[4]) {
    float x = 0, y = 0, z = 0;
    switch (fmt) {
    case ACF_None: x = s.get<float>(); y = s.get<float>(); z = s.get<float>(); q[0] = x; q[1] = y; q[2] = z; q[3] = s.get<float>(); return;
    case ACF_Float96NoW: x = s.get<float>(); y = s.get<float>(); z = s.get<float>(); break;
    case ACF_Fixed48NoW: {
        uint16_t X = 32767, Y = 32767, Z = 32767;
        if (mask & 1) X = s.get<uint16_t>();
        if (mask & 2) Y = s.get<uint16_t>();
        if (mask & 4) Z = s.get<uint16_t>();
        x = ((int)X - 32767) / 32767.f; y = ((int)Y - 32767) / 32767.f; z = ((int)Z - 32767) / 32767.f;
        break;
    }
    case ACF_Fixed32NoW: case ACF_IntervalFixed32NoW: {
        const uint32_t d = s.get<uint32_t>();
        // Z 10 Bit unten, Y 11 Bit, X 11 Bit oben
        x = (d >> 21) / 1023.f - 1.f; y = ((d >> 10) & 0x7FF) / 1023.f - 1.f; z = (d & 0x3FF) / 511.f - 1.f;
        if (fmt == ACF_IntervalFixed32NoW) { x = x * ranges[0] + mins[0]; y = y * ranges[1] + mins[1]; z = z * ranges[2] + mins[2]; }
        break;
    }
    case ACF_Float32NoW: {
        const uint32_t d = s.get<uint32_t>();
        const uint32_t X = d >> 21, Y = (d >> 10) & 0x7FF, Z = d & 0x3FF;
        // 11/11/10-Bit-Gleitkomma: 3 Bit Exponent (+123), Mantisse 7 bzw. 6 Bit, Vorzeichen oben
        uint32_t fx = ((((X >> 7) & 7) + 123) << 23) | (((X & 0x7F) | (32 * (X & 0xFFFFFC00u))) << 16);
        uint32_t fy = ((((Y >> 7) & 7) + 123) << 23) | (((Y & 0x7F) | (32 * (Y & 0xFFFFFC00u))) << 16);
        uint32_t fz = ((((Z >> 6) & 7) + 123) << 23) | (((Z & 0x3F) | (32 * (Z & 0xFFFFFE00u))) << 17);
        memcpy(&x, &fx, 4); memcpy(&y, &fy, 4); memcpy(&z, &fz, 4);
        break;
    }
    case ACF_Identity: default: q[0] = q[1] = q[2] = 0; q[3] = 1; return;
    }
    q[0] = x; q[1] = y; q[2] = z; q[3] = WAusXyz(x, y, z);
}

void VecKey(Strom& s, int fmt, int mask, bool perTrack, const float mins[3], const float ranges[3], float v[3]) {
    v[0] = v[1] = v[2] = 0;
    switch (fmt) {
    case ACF_None: case ACF_Float96NoW:
        if (perTrack && (mask & 7)) {
            if (mask & 1) v[0] = s.get<float>();
            if (mask & 2) v[1] = s.get<float>();
            if (mask & 4) v[2] = s.get<float>();
        } else { v[0] = s.get<float>(); v[1] = s.get<float>(); v[2] = s.get<float>(); }
        break;
    case ACF_Fixed48NoW:
        if (perTrack) {
            if (mask & 1) v[0] = (float)((int)s.get<uint16_t>() - 255);
            if (mask & 2) v[1] = (float)((int)s.get<uint16_t>() - 255);
            if (mask & 4) v[2] = (float)((int)s.get<uint16_t>() - 255);
        } else {
            const float k = 128.f / 32767.f;
            for (int c = 0; c < 3; c++) v[c] = ((int)s.get<uint16_t>() - 32767) * k;
        }
        break;
    case ACF_IntervalFixed32NoW: {
        const uint32_t d = s.get<uint32_t>();
        // X 10 Bit unten, Y 11 Bit, Z 11 Bit oben
        v[0] = ((d & 0x3FF) / 511.f - 1.f) * ranges[0] + mins[0];
        v[1] = (((d >> 10) & 0x7FF) / 1023.f - 1.f) * ranges[1] + mins[1];
        v[2] = ((d >> 21) / 1023.f - 1.f) * ranges[2] + mins[2];
        break;
    }
    case ACF_Identity: default: break;
    }
}

bool PerTrackSpur(Strom& s, bool quat, int numFrames, Spur& out, int& fmtOut) {
    const uint32_t kopf = s.get<uint32_t>();
    const int fmt = (int)(kopf >> 28), mask = (int)((kopf >> 24) & 0xF), n = (int)(kopf & 0xFFFFFF);
    fmtOut = fmt;
    if (fmt > ACF_Identity || n > 1000000 || s.bad) return false;
    float mins[3] = { 0, 0, 0 }, ranges[3] = { 0, 0, 0 };
    if (fmt == ACF_IntervalFixed32NoW)
        for (int c = 0; c < 3; c++) if (mask & (1 << c)) { mins[c] = s.get<float>(); ranges[c] = s.get<float>(); }
    const int dim = quat ? 4 : 3;
    out.n = n;
    out.v.resize((size_t)n * dim);
    for (int k = 0; k < n; k++) {
        if (quat) QuatKey(s, fmt, mask, mins, ranges, &out.v[(size_t)k * 4]);
        else VecKey(s, fmt, mask, true, mins, ranges, &out.v[(size_t)k * 3]);
    }
    s.ausrichten();
    if (mask & 8) Zeiten(s, n, numFrames, out);
    return !s.bad;
}

size_t PerTrackGroesse(const uint8_t* d, size_t rest, int numFrames, size_t start) {
    if (rest < 4) return 0;
    uint32_t kopf; memcpy(&kopf, d, 4);
    const int fmt = (int)(kopf >> 28), mask = (int)((kopf >> 24) & 0xF), n = (int)(kopf & 0xFFFFFF);
    static const int komp[8] = { 3, 1, 1, 2, 1, 2, 2, 3 };
    const int nk = komp[mask & 7];
    size_t g = 4;
    if (fmt == ACF_IntervalFixed32NoW) g += (size_t)nk * 8;
    switch (fmt) {
    case ACF_None: case ACF_Float96NoW: g += (size_t)nk * 4 * n; break;
    case ACF_Fixed48NoW: g += (size_t)nk * 2 * n; break;
    case ACF_IntervalFixed32NoW: case ACF_Fixed32NoW: case ACF_Float32NoW: g += (size_t)4 * n; break;
    default: break;
    }
    auto ausr = [&](size_t x) { return ((start + x + 3) & ~(size_t)3) - start; };
    if (mask & 8) { g = ausr(g); g += (size_t)(numFrames < 256 ? 1 : 2) * n; }
    return ausr(g);
}

void Abtasten(const Spur& sp, int dim, int numFrames, double pos, float* out) {
    if (sp.n <= 0) return;
    if (sp.n == 1) { memcpy(out, sp.v.data(), (size_t)dim * 4); return; }
    int a = 0, b = 0;
    double t = 0;
    if (sp.zeit.empty()) {
        const double kp = numFrames > 1 ? pos * (sp.n - 1) / (numFrames - 1) : 0.0;
        a = std::min(sp.n - 1, std::max(0, (int)std::floor(kp)));
        b = std::min(sp.n - 1, a + 1);
        t = kp - a;
    } else {
        b = 0;
        while (b < sp.n && sp.zeit[(size_t)b] < pos) b++;
        if (b == 0) a = 0;
        else if (b >= sp.n) { a = b = sp.n - 1; }
        else {
            a = b - 1;
            const double d = sp.zeit[(size_t)b] - sp.zeit[(size_t)a];
            t = d > 0 ? (pos - sp.zeit[(size_t)a]) / d : 0.0;
        }
    }
    const float* A = &sp.v[(size_t)a * dim];
    const float* B = &sp.v[(size_t)b * dim];
    if (dim == 4) {
        const float dot = A[0] * B[0] + A[1] * B[1] + A[2] * B[2] + A[3] * B[3];
        const float sg = dot < 0 ? -1.f : 1.f;
        float l = 0;
        for (int c = 0; c < 4; c++) { out[c] = (float)(A[c] * (1 - t) + sg * B[c] * t); l += out[c] * out[c]; }
        l = std::sqrt(l);
        if (l > 1e-8f) for (int c = 0; c < 4; c++) out[c] /= l;
    } else for (int c = 0; c < dim; c++) out[c] = (float)(A[c] * (1 - t) + B[c] * t);
}

// Klassischer Bytestrom -> Spuren (30 Bilder/s ueber die Laenge, wie das Spiel abspielt)
bool KlassischDekodieren(int keyFmt, int transFmt, int rotFmt, int scaleFmt, const std::vector<int32_t>& off,
                         const std::vector<int32_t>& scOff, int32_t scStrip, const std::vector<int32_t>& trackToSkel,
                         std::vector<uint8_t> strom, const RefSkeleton& skel, AnimClip& a, std::string& err, Tr& tr) {
    const int ntr = (int)trackToSkel.size();
    const int jeSpur = keyFmt == 2 ? 2 : 4;
    if (keyFmt > 2) { err = "Key-Format " + std::to_string(keyFmt) + " unbekannt"; return false; }
    if (ntr == 0 || (int)off.size() != ntr * jeSpur) { err = "Offsets passen nicht zur Spuranzahl"; return false; }
    const int numFrames = std::max(1, a.numFrames);
    if (keyFmt == 2 && scStrip > 0 && !scOff.empty()) {
        std::vector<uint8_t> neu(strom.size(), 0);
        size_t q = 0;
        for (int i = 0; i < ntr; i++)
            for (int art = 0; art < 3; art++) {
                const int32_t o = art == 0 ? off[(size_t)i * 2] : art == 1 ? off[(size_t)i * 2 + 1]
                                                                            : ((size_t)i * scStrip < scOff.size() ? scOff[(size_t)i * scStrip] : -1);
                if (o < 0) continue;
                const size_t gr = PerTrackGroesse(strom.data() + q, strom.size() - q, numFrames, (size_t)o);
                if (gr == 0 || q + gr > strom.size() || (size_t)o + gr > neu.size()) { err = "Umsortieren fehlgeschlagen"; return false; }
                memcpy(neu.data() + o, strom.data() + q, gr);
                q += gr;
            }
        strom.swap(neu);
        tr("PerTrack mit Skalen umsortiert");
    }
    a.rate = 30.f;
    const int aus = a.length > 0 ? std::max(1, (int)std::lround(a.length * a.rate) + 1) : numFrames;
    a.tracks.resize((size_t)ntr);
    Strom s{ strom.data(), strom.size() };
    int formate[8] = {};
    for (int i = 0; i < ntr; i++) {
        AnimTrack& t = a.tracks[(size_t)i];
        t.skelIndex = trackToSkel[(size_t)i];
        const bool gueltig = t.skelIndex >= 0 && t.skelIndex < (int)skel.bones.size();
        t.bone = gueltig ? skel.bones[(size_t)t.skelIndex].name : "";
        t.wurzel = gueltig && skel.bones[(size_t)t.skelIndex].parent < 0;
        Spur pos, rot, scl;
        bool hatScl = false;
        if (keyFmt == 2) {
            const int32_t to = off[(size_t)i * 2], ro = off[(size_t)i * 2 + 1];
            const int32_t so = (scStrip > 0 && (size_t)i * scStrip < scOff.size()) ? scOff[(size_t)i * scStrip] : -1;
            int f = 0;
            if (to >= 0) { s.o = (size_t)to; if (!PerTrackSpur(s, false, numFrames, pos, f)) { err = "Translation kaputt (Spur " + std::to_string(i) + ")"; return false; } formate[f & 7]++; }
            else { pos.n = 1; pos.v = { 0, 0, 0 }; }
            if (ro >= 0) { s.o = (size_t)ro; if (!PerTrackSpur(s, true, numFrames, rot, f)) { err = "Rotation kaputt (Spur " + std::to_string(i) + ")"; return false; } formate[f & 7]++; }
            else { rot.n = 1; rot.v = { 0, 0, 0, 1 }; }
            if (so >= 0) { s.o = (size_t)so; if (!PerTrackSpur(s, false, numFrames, scl, f)) { err = "Skalierung kaputt (Spur " + std::to_string(i) + ")"; return false; } hatScl = true; }
        } else {
            const int32_t to = off[(size_t)i * 4], tn = off[(size_t)i * 4 + 1], ro = off[(size_t)i * 4 + 2], rn = off[(size_t)i * 4 + 3];
            const float null3[3] = { 0, 0, 0 };
            float mins[3] = { 0, 0, 0 }, ranges[3] = { 0, 0, 0 };
            if (tn > 0) {
                s.o = (size_t)to;
                const int fmt = tn == 1 ? ACF_None : transFmt;
                if (fmt == ACF_IntervalFixed32NoW) { for (auto& v : mins) v = s.get<float>(); for (auto& v : ranges) v = s.get<float>(); }
                pos.n = tn; pos.v.resize((size_t)tn * 3);
                for (int k = 0; k < tn; k++) VecKey(s, fmt, 7, false, fmt == ACF_IntervalFixed32NoW ? mins : null3, ranges, &pos.v[(size_t)k * 3]);
                s.ausrichten();
                if (keyFmt == 1) Zeiten(s, tn, numFrames, pos);
            } else { pos.n = 1; pos.v = { 0, 0, 0 }; }
            if (rn > 0) {
                s.o = (size_t)ro;
                const int fmt = rn == 1 ? ACF_Float96NoW : rotFmt;
                if (fmt == ACF_IntervalFixed32NoW) { for (auto& v : mins) v = s.get<float>(); for (auto& v : ranges) v = s.get<float>(); }
                rot.n = rn; rot.v.resize((size_t)rn * 4);
                for (int k = 0; k < rn; k++) QuatKey(s, fmt, 7, mins, ranges, &rot.v[(size_t)k * 4]);
                if (keyFmt == 1) { s.ausrichten(); Zeiten(s, rn, numFrames, rot); }
            } else { rot.n = 1; rot.v = { 0, 0, 0, 1 }; }
            if (scStrip >= 2 && (size_t)i * scStrip + 1 < scOff.size() && scOff[(size_t)i * scStrip + 1] > 0) {
                const int32_t so = scOff[(size_t)i * scStrip], sn = scOff[(size_t)i * scStrip + 1];
                s.o = (size_t)so;
                const int fmt = sn == 1 ? ACF_None : scaleFmt;
                if (fmt == ACF_IntervalFixed32NoW) { for (auto& v : mins) v = s.get<float>(); for (auto& v : ranges) v = s.get<float>(); }
                scl.n = sn; scl.v.resize((size_t)sn * 3);
                for (int k = 0; k < sn; k++) VecKey(s, fmt, 7, false, fmt == ACF_IntervalFixed32NoW ? mins : null3, ranges, &scl.v[(size_t)k * 3]);
                s.ausrichten();
                if (keyFmt == 1) Zeiten(s, sn, numFrames, scl);
                hatScl = true;
            }
            if (s.bad) { err = "Keys ausserhalb des Datenstroms (Spur " + std::to_string(i) + ")"; return false; }
        }
        t.rot.resize((size_t)aus * 4);
        t.pos.resize((size_t)aus * 3);
        t.scl.assign((size_t)aus * 3, a.additive.empty() ? 1.f : 0.f);   // additiv: 0 = keine Aenderung
        for (int f = 0; f < aus; f++) {
            const double p = aus > 1 ? (double)f * (numFrames - 1) / (aus - 1) : 0.0;
            Abtasten(rot, 4, numFrames, p, &t.rot[(size_t)f * 4]);
            Abtasten(pos, 3, numFrames, p, &t.pos[(size_t)f * 3]);
            if (hatScl) Abtasten(scl, 3, numFrames, p, &t.scl[(size_t)f * 3]);
        }
    }
    a.numFrames = aus;
    tr("UE-Codec: Formate je Spur: Float96 %d, Fixed48 %d, Interval32 %d, Fixed32 %d, Float32 %d, Identity %d -> %d Bilder @ %.0f Hz",
       formate[1] + formate[0], formate[2], formate[3], formate[4], formate[5], formate[6], aus, a.rate);
    return true;
}

// Fallen Order (UE 4.21 + ACL-Engine-Patch): SerializeCompressedData der alten Engine
bool LiesAlt(Game& g, Reader& r, AnimClip& a, std::string& err, const RefSkeleton* skel, Tr& tr) {
    const uint8_t kef = r.u8(), tf = r.u8(), rf = r.u8(), sfm = r.u8();
    int32_t n = r.i32();
    if (n < 0 || !r.ok((size_t)n * 4)) { err = "TrackOffsets kaputt"; return false; }
    std::vector<int32_t> trackOffsets((size_t)n);
    for (auto& v : trackOffsets) v = r.i32();
    n = r.i32();
    if (n < 0 || !r.ok((size_t)n * 4)) { err = "ScaleOffsets kaputt"; return false; }
    std::vector<int32_t> scaleOffsets((size_t)n);
    for (auto& v : scaleOffsets) v = r.i32();
    const int32_t scaleStrip = r.i32();
    const int32_t nseg = r.i32();
    tr("4.21: KeyFormat %u, T %u R %u S %u, %zu TrackOffsets, %zu ScaleOffsets (Strip %d), %d Segmente @%zx",
       kef, tf, rf, sfm, trackOffsets.size(), scaleOffsets.size(), scaleStrip, nseg, r.o);
    if (nseg != 0) { err = "Segmente (noch nicht unterstuetzt)"; return false; }
    const int32_t ntr = r.i32();
    if (ntr < 0 || ntr > 65535 || !r.ok((size_t)ntr * 4)) { err = "Spurtabelle kaputt"; return false; }
    std::vector<int32_t> trackToSkel((size_t)ntr);
    for (auto& t : trackToSkel) t = r.i32();
    std::vector<Prop> kurven;
    if (!ReadProps(r, kurven)) { err = "Kurvendaten kaputt"; return false; }
    const int32_t rawSize = r.i32();
    const int32_t nbytes = r.i32();
    tr("%d Spuren, Kurven bis @%zx, rawSize %d, %d Bytes", ntr, r.o, rawSize, nbytes);
    if (nbytes < 0 || !r.ok((size_t)nbytes)) { err = "Bytestrom kaputt"; return false; }
    RefSkeleton own;
    if (!skel) {
        if (!ReadSkeleton(g, a.skeletonPath, own, err)) return false;
        skel = &own;
    }
    // Klassische UE-Codecs (kein ACL-Format): KeyFormat 0/1/2
    if (kef <= 2) {
        std::vector<uint8_t> strom(r.p + r.o, r.p + r.o + nbytes);
        r.skip((size_t)nbytes);
        return KlassischDekodieren(kef, tf, rf, sfm, trackOffsets, scaleOffsets, scaleStrip, trackToSkel, std::move(strom), *skel, a, err, tr);
    }
    if (nbytes == 0) { err = "ACL-Bytestrom leer"; return false; }
    // ACL braucht 16-Byte-Ausrichtung
    struct Puffer { void* p; ~Puffer() { _aligned_free(p); } } mem{ _aligned_malloc((size_t)nbytes, 16) };
    memcpy(mem.p, r.p + r.o, (size_t)nbytes);
    r.skip((size_t)nbytes);
    auto spuren = [&](int frames) {
        a.numFrames = frames;
        a.tracks.resize((size_t)ntr);
        for (int i = 0; i < ntr; i++) {
            AnimTrack& t = a.tracks[(size_t)i];
            t.skelIndex = trackToSkel[(size_t)i];
            const bool gueltig = t.skelIndex >= 0 && t.skelIndex < (int)skel->bones.size();
            t.bone = gueltig ? skel->bones[(size_t)t.skelIndex].name : "";
            t.wurzel = gueltig && skel->bones[(size_t)t.skelIndex].parent < 0;
            t.rot.resize((size_t)frames * 4);
            t.pos.resize((size_t)frames * 3);
            t.scl.assign((size_t)frames * 3, a.additive.empty() ? 1.f : 0.f);
        }
    };
    const uint16_t ver = Acl12Version(mem.p, (size_t)nbytes);
    tr("ACL-Version %u", ver);
    if (ver == 4) {
        Acl12Clip c;
        if (!Acl12Dekodiere(mem.p, (size_t)nbytes, c, err)) return false;
        if (c.knochen != (uint32_t)ntr) { err = "Spuranzahl passt nicht zu ACL"; return false; }
        tr("ACL 1.2: %u Knochen, %u Bilder, %.1f Hz, Skalierung %d", c.knochen, c.bilder, c.rate, c.hatSkalierung);
        spuren((int)c.bilder);
        a.rate = c.rate;
        for (uint32_t f = 0; f < c.bilder; f++)
            for (int i = 0; i < ntr; i++) {
                const size_t q = (size_t)f * c.knochen + (size_t)i;
                AnimTrack& t = a.tracks[(size_t)i];
                memcpy(&t.rot[(size_t)f * 4], &c.rot[q * 4], 16);
                memcpy(&t.pos[(size_t)f * 3], &c.pos[q * 3], 12);
                memcpy(&t.scl[(size_t)f * 3], &c.scl[q * 3], 12);
            }
        return true;
    }
    if (ver == 5) {
        const acl::CompressedClip* clip = static_cast<const acl::CompressedClip*>(mem.p);
        acl::ErrorResult res = clip->is_valid(true);
        if (res.any()) { err = std::string("ACL: ") + res.c_str(); return false; }
        const acl::ClipHeader& hdr = acl::get_clip_header(*clip);
        if (hdr.num_bones != (uint32_t)ntr) { err = "Spuranzahl passt nicht zu ACL"; return false; }
        spuren((int)hdr.num_samples);
        a.rate = hdr.sample_rate;
        acl::uniformly_sampled::DecompressionContext<acl::uniformly_sampled::DebugDecompressionSettings> ctx;
        ctx.initialize(*clip);
        Writer w; w.a = &a;
        for (int f = 0; f < a.numFrames; f++) {
            w.frame = f;
            ctx.seek(a.numFrames > 1 ? (float)f / hdr.sample_rate : 0.f, acl::SampleRoundingPolicy::Nearest);
            ctx.decompress_pose(w);
        }
        return true;
    }
    err = "Animationsformat " + std::to_string(kef) + "/" + std::to_string(rf) + " (alter UE-Codec, noch nicht unterstuetzt)";
    return false;
}
}

bool ReadAnimInfo(Game& g, const Package& pk, int e, AnimClip& a, bool laden) {
    const Export& ex = pk.exports[e];
    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
    std::vector<Prop> ps;
    return Kopf(g, pk, e, a, r, ps, laden);
}

bool ReadAnimSequence(Game& g, const std::string& file, AnimClip& a, std::string& err, const RefSkeleton* skel, std::string* trace) {
    Tr tr{ trace };
    Package pk;
    if (!g.LoadPackage(file, pk, err)) return false;
    int e = pk.FindExport("AnimSequence");
    if (e < 0) { err = "kein AnimSequence-Export"; return false; }
    const Export& ex = pk.exports[e];
    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
    std::vector<Prop> ps;
    if (!Kopf(g, pk, e, a, r, ps)) { err = "Eigenschaften kaputt"; return false; }
    tr("Eigenschaften bis @%zx, Skelett %s, %d Frames, %.3f s, additiv '%s'", r.o, a.skeletonPath.c_str(), a.numFrames, a.length, a.additive.c_str());
    if (r.b32()) r.skip(16);            // Objekt-GUID
    r.skip(16);                         // RawDataGuid (UAnimSequence)
    uint16_t sf = r.u16();
    bool cooked = r.b32();
    tr("strip %04x, compressed %d @%zx", sf, cooked, r.o);
    if (!cooked) { err = "keine komprimierten Daten"; return false; }
    if (pk.legacy) return LiesAlt(g, r, a, err, skel, tr);
    int32_t rawSize = r.i32();
    int32_t ntr = r.i32();
    if (ntr < 0 || ntr > 65535) { err = "Spurtabelle kaputt"; return false; }
    std::vector<int32_t> trackToSkel(ntr);
    for (auto& t : trackToSkel) t = r.i32();
    int32_t ncur = r.i32();
    if (ncur < 0 || ncur > 100000) { err = "Kurvennamen kaputt"; return false; }
    r.skip((size_t)ncur * 8);
    int32_t nbytes = r.i32();
    bool bulk = r.b32();
    tr("rawSize %d, %d Spuren, %d Kurven, %d Bytes, bulk %d @%zx", rawSize, ntr, ncur, nbytes, bulk, r.o);
    if (bulk) { err = "Animationsdaten in Bulk (noch nicht unterstuetzt)"; return false; }
    if (nbytes <= 0 || !r.ok((size_t)nbytes)) { err = "Bytestrom kaputt"; return false; }

    // ACL braucht 16-Byte-Ausrichtung
    void* mem = _aligned_malloc((size_t)nbytes, 16);
    memcpy(mem, r.p + r.o, (size_t)nbytes);
    r.skip((size_t)nbytes);
    std::string boneCodec = r.fstr();
    tr("Codec '%s'", boneCodec.c_str());
    if (boneCodec.find("ACL") == std::string::npos) {
        // Alter UE-Codec (AnimCompress_BitwiseCompressOnly, 49 Holster-Posen): je Spur
        // {Verschiebung Offset, Anzahl, Drehung Offset, Anzahl}, dann die Keys ungepackt
        // (Verschiebung 3 float, Drehung 3 float ohne W). Nur wenn die Tabelle aufgeht.
        const uint8_t* d = static_cast<const uint8_t*>(mem);
        const size_t tabelle = (size_t)ntr * 16;
        if ((size_t)nbytes < tabelle) { err = "UE-Codec: Spurtabelle zu kurz"; _aligned_free(mem); return false; }
        const size_t daten = (size_t)nbytes - tabelle;
        std::vector<int32_t> tab((size_t)ntr * 4);
        memcpy(tab.data(), d, tabelle);
        int frames = std::max(1, a.numFrames);
        for (int i = 0; i < ntr; i++) {
            const int32_t to = tab[i * 4], tn = tab[i * 4 + 1], ro = tab[i * 4 + 2], rn = tab[i * 4 + 3];
            const bool ok = to >= 0 && ro >= 0 && tn >= 0 && rn >= 0 && (size_t)to + (size_t)tn * 12 <= daten && (size_t)ro + (size_t)rn * 12 <= daten &&
                            (tn <= 1 || tn == frames) && (rn <= 1 || rn == frames);
            if (!ok) { err = "UE-Codec '" + boneCodec + "': unbekanntes Format"; _aligned_free(mem); return false; }
        }
        RefSkeleton ownUe;
        if (!skel) {
            if (!ReadSkeleton(g, a.skeletonPath, ownUe, err)) { _aligned_free(mem); return false; }
            skel = &ownUe;
        }
        a.numFrames = frames;
        a.rate = a.length > 0 && frames > 1 ? (float)(frames - 1) / a.length : 30.f;
        a.tracks.resize(ntr);
        const uint8_t* keys = d + tabelle;
        for (int i = 0; i < ntr; i++) {
            AnimTrack& t = a.tracks[i];
            t.skelIndex = trackToSkel[i];
            const bool gueltig = t.skelIndex >= 0 && t.skelIndex < (int)skel->bones.size();
            t.bone = gueltig ? skel->bones[t.skelIndex].name : "";
            t.wurzel = gueltig && skel->bones[t.skelIndex].parent < 0;
            t.rot.resize((size_t)frames * 4);
            t.pos.resize((size_t)frames * 3);
            t.scl.assign((size_t)frames * 3, a.additive.empty() ? 1.f : 0.f);
            const int32_t to = tab[i * 4], tn = tab[i * 4 + 1], ro = tab[i * 4 + 2], rn = tab[i * 4 + 3];
            for (int f = 0; f < frames; f++) {
                float p[3] = { 0, 0, 0 }, q[4] = { 0, 0, 0, 1 };
                if (tn > 0) memcpy(p, keys + to + (size_t)std::min(f, tn - 1) * 12, 12);
                else if (gueltig && a.additive.empty()) memcpy(p, skel->bones[t.skelIndex].pos, 12);
                if (rn > 0) {
                    memcpy(q, keys + ro + (size_t)std::min(f, rn - 1) * 12, 12);
                    const float ww = 1.f - (q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
                    q[3] = ww > 0 ? std::sqrt(ww) : 0.f;
                } else if (gueltig && a.additive.empty()) memcpy(q, skel->bones[t.skelIndex].rot, 16);
                memcpy(&t.pos[(size_t)f * 3], p, 12);
                memcpy(&t.rot[(size_t)f * 4], q, 16);
            }
        }
        tr("UE-Codec: %d Spuren, %d Frames", ntr, frames);
        _aligned_free(mem);
        return true;
    }
    const acl::CompressedClip* clip = static_cast<const acl::CompressedClip*>(mem);
    acl::ErrorResult res = clip->is_valid(true);
    if (res.any()) { err = std::string("ACL: ") + res.c_str(); _aligned_free(mem); return false; }
    const acl::ClipHeader& hdr = acl::get_clip_header(*clip);
    tr("ACL: %u Knochen, %u Segmente, %u Samples, %.1f Hz, rot %d trans %d scale %d hasScale %d",
       hdr.num_bones, hdr.num_segments, hdr.num_samples, hdr.sample_rate, (int)hdr.rotation_format,
       (int)hdr.translation_format, (int)hdr.scale_format, hdr.has_scale);
    if (hdr.num_bones != (uint32_t)ntr) { err = "Spuranzahl passt nicht zu ACL"; _aligned_free(mem); return false; }

    RefSkeleton own;
    if (!skel) {
        if (!ReadSkeleton(g, a.skeletonPath, own, err)) { _aligned_free(mem); return false; }
        skel = &own;
    }
    a.numFrames = (int)hdr.num_samples;
    a.rate = hdr.sample_rate;
    a.tracks.resize(ntr);
    for (int i = 0; i < ntr; i++) {
        AnimTrack& t = a.tracks[i];
        t.skelIndex = trackToSkel[i];
        t.bone = t.skelIndex >= 0 && t.skelIndex < (int)skel->bones.size() ? skel->bones[t.skelIndex].name : "";
        t.wurzel = t.skelIndex >= 0 && t.skelIndex < (int)skel->bones.size() && skel->bones[t.skelIndex].parent < 0;
        t.rot.resize((size_t)a.numFrames * 4);
        t.pos.resize((size_t)a.numFrames * 3);
        t.scl.assign((size_t)a.numFrames * 3, a.additive.empty() ? 1.f : 0.f);
    }
    acl::uniformly_sampled::DecompressionContext<acl::uniformly_sampled::DebugDecompressionSettings> ctx;
    ctx.initialize(*clip);
    Writer w; w.a = &a;
    for (int f = 0; f < a.numFrames; f++) {
        w.frame = f;
        ctx.seek(a.numFrames > 1 ? (float)f / hdr.sample_rate : 0.f, acl::SampleRoundingPolicy::Nearest);
        ctx.decompress_pose(w);
    }
    _aligned_free(mem);
    return true;
}

} // namespace js
