// js_anim.cpp - AnimSequence (UE 4.26 cooked) mit ACL-1.3-Daten
#include "js_anim.h"
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cmath>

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
    return true;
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
            t.scl.assign((size_t)frames * 3, 1.f);
            const int32_t to = tab[i * 4], tn = tab[i * 4 + 1], ro = tab[i * 4 + 2], rn = tab[i * 4 + 3];
            for (int f = 0; f < frames; f++) {
                float p[3] = { 0, 0, 0 }, q[4] = { 0, 0, 0, 1 };
                if (tn > 0) memcpy(p, keys + to + (size_t)std::min(f, tn - 1) * 12, 12);
                else if (gueltig) memcpy(p, skel->bones[t.skelIndex].pos, 12);
                if (rn > 0) {
                    memcpy(q, keys + ro + (size_t)std::min(f, rn - 1) * 12, 12);
                    const float ww = 1.f - (q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
                    q[3] = ww > 0 ? std::sqrt(ww) : 0.f;
                } else if (gueltig) memcpy(q, skel->bones[t.skelIndex].rot, 16);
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
        t.scl.assign((size_t)a.numFrames * 3, 1.f);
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
