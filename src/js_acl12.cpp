// js_acl12.cpp - ACL 1.2.1 im Namensraum acl12 (Fallen Order, Clip-Version 4)
// Nur diese Datei sieht vendor/acl12/includes; vendor/acl (1.3.5) ist hier nicht im Suchpfad.
#include "js_acl12.h"
#include <cstring>

#define acl acl12
#pragma warning(push, 0)
#include "acl/core/compressed_clip.h"
#include "acl/algorithm/uniformly_sampled/decoder.h"
#pragma warning(pop)

namespace js {

namespace {
struct Schreiber : acl12::OutputWriter {
    Acl12Clip* c = nullptr;
    size_t bild = 0;
    void write_bone_rotation(uint16_t i, const acl12::Quat_32& q) {
        float* d = &c->rot[(bild * c->knochen + i) * 4];
        d[0] = acl12::quat_get_x(q); d[1] = acl12::quat_get_y(q); d[2] = acl12::quat_get_z(q); d[3] = acl12::quat_get_w(q);
    }
    void write_bone_translation(uint16_t i, const acl12::Vector4_32& v) {
        float* d = &c->pos[(bild * c->knochen + i) * 3];
        d[0] = acl12::vector_get_x(v); d[1] = acl12::vector_get_y(v); d[2] = acl12::vector_get_z(v);
    }
    void write_bone_scale(uint16_t i, const acl12::Vector4_32& v) {
        float* d = &c->scl[(bild * c->knochen + i) * 3];
        d[0] = acl12::vector_get_x(v); d[1] = acl12::vector_get_y(v); d[2] = acl12::vector_get_z(v);
    }
};
}

uint16_t Acl12Version(const void* daten, size_t groesse) {
    if (groesse < 16) return 0;
    uint32_t tag; uint16_t ver;
    memcpy(&tag, static_cast<const uint8_t*>(daten) + 8, 4);
    memcpy(&ver, static_cast<const uint8_t*>(daten) + 12, 2);
    return tag == 0xac10ac10u ? ver : 0;
}

bool Acl12Dekodiere(const void* daten, size_t groesse, Acl12Clip& aus, std::string& err) {
    if (groesse < sizeof(acl12::CompressedClip)) { err = "ACL 1.2: zu kurz"; return false; }
    const acl12::CompressedClip* clip = static_cast<const acl12::CompressedClip*>(daten);
    if (clip->get_size() > groesse) { err = "ACL 1.2: Groesse passt nicht"; return false; }
    const acl12::ErrorResult res = clip->is_valid(true);
    if (res.any()) { err = std::string("ACL 1.2: ") + res.c_str(); return false; }
    const acl12::ClipHeader& hdr = acl12::get_clip_header(*clip);
    aus.knochen = hdr.num_bones;
    aus.bilder = hdr.num_samples;
    aus.rate = hdr.sample_rate;
    aus.hatSkalierung = hdr.has_scale != 0;
    if (aus.knochen == 0 || aus.bilder == 0 || aus.bilder > 1000000) { err = "ACL 1.2: leerer Clip"; return false; }
    const size_t n = (size_t)aus.knochen * aus.bilder;
    aus.rot.assign(n * 4, 0.f);
    aus.pos.assign(n * 3, 0.f);
    aus.scl.assign(n * 3, 1.f);
    acl12::uniformly_sampled::DecompressionContext<acl12::uniformly_sampled::DebugDecompressionSettings> ctx;
    ctx.initialize(*clip);
    Schreiber w;
    w.c = &aus;
    for (uint32_t f = 0; f < aus.bilder; f++) {
        w.bild = f;
        ctx.seek(aus.bilder > 1 ? (float)f / hdr.sample_rate : 0.f, acl12::SampleRoundingPolicy::Nearest);
        ctx.decompress_pose(w);
    }
    return true;
}

} // namespace js
