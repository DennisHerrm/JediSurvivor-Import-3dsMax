// js_mesh.cpp - SkeletalMesh (UE 4.26 cooked, Jedi Survivor)
#include "js_mesh.h"
#include "js_bp.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdarg>

namespace js {

int RefSkeleton::Find(const std::string& n) const {
    for (size_t i = 0; i < bones.size(); i++) if (_stricmp(bones[i].name.c_str(), n.c_str()) == 0) return (int)i;
    return -1;
}

bool ReadRefSkeleton(Reader& r, RefSkeleton& sk) {
    int32_t n = r.i32();
    if (n < 0 || n > 65535) return false;
    sk.bones.resize(n);
    for (auto& b : sk.bones) { b.name = r.fname(); b.parent = r.i32(); }
    int32_t nt = r.i32();
    if (nt != n) return false;
    for (auto& b : sk.bones) {
        for (int k = 0; k < 4; k++) b.rot[k] = r.f32();
        for (int k = 0; k < 3; k++) b.pos[k] = r.f32();
        for (int k = 0; k < 3; k++) b.scale[k] = r.f32();
    }
    int32_t nm = r.i32();
    if (nm < 0 || nm > 65535) return false;
    r.skip((size_t)nm * 12);
    return !r.bad;
}

namespace {
struct Tr {
    std::string* t;
    void operator()(const char* fmt, ...) {
        if (!t) return;
        char b[512]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
        *t += b; *t += "\n";
    }
};

// Bulk-Array: int32 Elementgroesse, int32 Anzahl, Daten
bool BulkArray(Reader& r, std::vector<uint8_t>& out, uint32_t& elemSize, uint32_t& count) {
    elemSize = r.u32(); count = r.u32();
    uint64_t sz = (uint64_t)elemSize * count;
    if (r.bad || sz > 0x40000000ull || !r.ok((size_t)sz)) { r.bad = true; return false; }
    out.assign(r.p + r.o, r.p + r.o + sz); r.o += (size_t)sz;
    return true;
}

float Half(uint16_t h) {
    uint32_t s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
    float v;
    if (e == 0) v = std::ldexp((float)m, -24);
    else if (e == 31) v = m ? NAN : INFINITY;
    else v = std::ldexp((float)(m | 1024), (int)e - 25);
    return s ? -v : v;
}

// Indexpuffer (FMultiSizeIndexContainer)
bool Indizes(Reader& r, SkelMesh& m, Tr& tr) {
    uint8_t its = r.u8();
    std::vector<uint8_t> raw; uint32_t es, cnt;
    if (!BulkArray(r, raw, es, cnt)) return false;
    tr("  Indizes: typ %u, elem %u x %u -> @%zx", its, es, cnt, r.o);
    if (es != 2 && es != 4) return false;
    m.indices.resize(cnt);
    for (uint32_t i = 0; i < cnt; i++) {
        if (es == 2) { uint16_t v; memcpy(&v, &raw[i * 2], 2); m.indices[i] = v; }
        else memcpy(&m.indices[i], &raw[i * 4], 4);
    }
    return true;
}

bool VertexDaten(Reader& r, SkelMesh& m, bool hasColors, Tr& tr, bool alt);

// Gestreamte LOD-Daten (SerializeStreamedData)
bool StreamedData(Reader& r, SkelMesh& m, bool hasColors, Tr& tr) {
    uint16_t sf = r.u16();
    tr("  StripFlags %04x @%zx", sf, r.o);
    if (!Indizes(r, m, tr)) return false;
    return VertexDaten(r, m, hasColors, tr, false);
}

// Positionen, Normalen/UVs, Skin-Gewichte, Farben. alt = Fallen Order (UE 4.21)
bool VertexDaten(Reader& r, SkelMesh& m, bool hasColors, Tr& tr, bool alt) {
    std::vector<uint8_t> raw; uint32_t es, cnt;
    // Positionen
    uint32_t stride = r.u32(), nv = r.u32();
    if (!BulkArray(r, raw, es, cnt)) return false;
    tr("  Positionen: stride %u, %u Verts, elem %u x %u -> @%zx", stride, nv, es, cnt, r.o);
    if (es != 12) return false;
    m.numVerts = cnt;
    m.pos.resize((size_t)cnt * 3);
    memcpy(m.pos.data(), raw.data(), raw.size());
    // StaticMeshVertexBuffer
    uint16_t sf2 = r.u16();
    uint32_t numUV = r.u32(), nv2 = r.u32();
    bool fullUV = r.b32(), hiTan = r.b32();
    bool dropNormals = r.b32();     // Jedi Survivor (wie Fallen Order)
    tr("  VertexBuffer: strip %04x, %u UV, %u Verts, fullUV %d, hiTan %d, dropNormals %d @%zx", sf2, numUV, nv2, fullUV, hiTan, dropNormals, r.o);
    if (numUV == 0 || numUV > 8 || nv2 != m.numVerts) return false;
    m.numUV = numUV;
    if (!dropNormals) {
        if (!BulkArray(r, raw, es, cnt)) return false;
        tr("  Tangenten: elem %u x %u -> @%zx", es, cnt, r.o);
        m.nrm.resize((size_t)m.numVerts * 3);
        size_t per = hiTan ? 16 : 8;
        if (es * cnt == per * m.numVerts) {
            for (uint32_t v = 0; v < m.numVerts; v++) {
                const uint8_t* q = &raw[v * per];
                float n[3];
                if (hiTan) for (int k = 0; k < 3; k++) { int16_t s; memcpy(&s, q + 8 + k * 2, 2); n[k] = s / 32767.0f; }
                else for (int k = 0; k < 3; k++) n[k] = (float)(int8_t)q[4 + k] / 127.0f;   // 4.26: FPackedNormal mit Vorzeichen
                float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (l > 1e-6f) for (int k = 0; k < 3; k++) n[k] /= l;
                memcpy(&m.nrm[v * 3], n, 12);
            }
        } else m.nrm.clear();
    }
    if (!BulkArray(r, raw, es, cnt)) return false;
    tr("  UVs: elem %u x %u -> @%zx", es, cnt, r.o);
    m.uv.resize((size_t)m.numVerts * numUV * 2);
    size_t per = (fullUV ? 8 : 4) * numUV;
    if (raw.size() != per * m.numVerts) return false;
    for (uint32_t v = 0; v < m.numVerts; v++)
        for (uint32_t k = 0; k < numUV * 2; k++) {
            float f;
            if (fullUV) memcpy(&f, &raw[v * per + k * 4], 4);
            else { uint16_t h; memcpy(&h, &raw[v * per + k * 2], 2); f = Half(h); }
            m.uv[(v * numUV) * 2 + k] = f;
        }
    // Skin-Gewichte
    if (alt) {
        // UE 4.21: StripFlags, bExtraBoneInfluences, NumVertices, Bulk {4 bzw. 8 Knochen-Bytes, dann ebenso viele Gewichte}
        uint16_t sfa = r.u16();
        const bool extra = r.b32();
        const uint32_t nva = r.u32();
        if (!BulkArray(r, raw, es, cnt)) return false;
        tr("  Skin (4.21): strip %04x, extra %d, verts %u, elem %u x %u -> @%zx", sfa, extra, nva, es, cnt, r.o);
        const uint32_t inf = extra ? 8 : 4;
        if (nva != m.numVerts || raw.size() < (size_t)m.numVerts * inf * 2) return false;
        m.maxInf = inf;
        m.infBone.assign((size_t)m.numVerts * inf, 0);
        m.infWeight.assign((size_t)m.numVerts * inf, 0);
        for (uint32_t v = 0; v < m.numVerts; v++)
            for (uint32_t k = 0; k < inf; k++) {
                m.infBone[v * inf + k] = raw[(size_t)v * inf * 2 + k];
                m.infWeight[v * inf + k] = raw[(size_t)v * inf * 2 + inf + k];
            }
        if (hasColors) {
            uint16_t sf4 = r.u16(); uint32_t cs = r.u32(), cn = r.u32();
            if (cn > 0) {
                if (!BulkArray(r, raw, es, cnt)) return false;
                if (es == 4 && cnt == m.numVerts) { m.color.resize(cnt); memcpy(m.color.data(), raw.data(), raw.size()); }
            }
            tr("  Farben: strip %04x stride %u n %u -> @%zx", sf4, cs, cn, r.o);
        }
        return !r.bad;
    }
    uint16_t sf3 = r.u16();
    bool variable = r.b32();
    uint32_t maxInf = r.u32(), numBones = r.u32(), nv3 = r.u32();
    bool bone16 = r.b32();
    tr("  Skin: strip %04x, variabel %d, maxInf %u, bones %u, verts %u, 16bit %d @%zx", sf3, variable, maxInf, numBones, nv3, bone16, r.o);
    if (maxInf == 0 || maxInf > 12) return false;
    if (!BulkArray(r, raw, es, cnt)) return false;
    tr("  Skin-Daten: elem %u x %u -> @%zx", es, cnt, r.o);
    std::vector<uint8_t> lookup;
    if (variable) {
        uint32_t lnv = r.u32();
        uint32_t les, lcnt;
        if (!BulkArray(r, lookup, les, lcnt)) return false;
        tr("  Lookup: %u, elem %u x %u -> @%zx", lnv, les, lcnt, r.o);
    }
    m.maxInf = maxInf;
    m.infBone.assign((size_t)m.numVerts * maxInf, 0);
    m.infWeight.assign((size_t)m.numVerts * maxInf, 0);
    size_t bsz = bone16 ? 2 : 1;
    for (uint32_t v = 0; v < m.numVerts; v++) {
        size_t off, nInf = maxInf;
        if (variable) {
            if ((v + 1) * 4 > lookup.size()) return false;
            uint32_t lk; memcpy(&lk, &lookup[v * 4], 4);
            off = lk >> 8; nInf = lk & 0xFF;
        } else off = v * maxInf * (bsz + 1);
        if (off + nInf * (bsz + 1) > raw.size()) return false;
        for (size_t k = 0; k < nInf && k < maxInf; k++) {
            uint16_t b = bone16 ? (uint16_t)(raw[off + k * 2] | (raw[off + k * 2 + 1] << 8)) : raw[off + k];
            m.infBone[v * maxInf + k] = b;
            m.infWeight[v * maxInf + k] = raw[off + nInf * bsz + k];
        }
    }
    if (hasColors) {
        uint16_t sf4 = r.u16(); uint32_t cs = r.u32(), cn = r.u32();
        if (!BulkArray(r, raw, es, cnt)) return false;
        tr("  Farben: strip %04x stride %u n %u, elem %u x %u -> @%zx", sf4, cs, cn, es, cnt, r.o);
        if (es == 4 && cnt == m.numVerts) { m.color.resize(cnt); memcpy(m.color.data(), raw.data(), raw.size()); }
    }
    return !r.bad;
}
}

bool FindeSocket(Game& g, const SkelMesh& m, const std::string& name, std::string& knochen, float rot[4], float pos[3], float scale[3]) {
    for (const std::string& paket : { m.packageName, m.skeletonPath }) {
        if (paket.empty()) continue;
        Package pk;
        std::string e;
        if (!g.LoadPackage(paket, pk, e)) continue;
        for (const Export& ex : pk.exports) {
            if (ex.className != "SkeletalMeshSocket") continue;
            Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
            std::vector<Prop> ps;
            if (!ReadProps(r, ps)) continue;
            const Prop* sn = FindProp(ps, "SocketName");
            if (!sn || _stricmp(sn->str.c_str(), name.c_str()) != 0) continue;
            const Prop* bn = FindProp(ps, "BoneName");
            if (!bn) continue;
            knochen = bn->str;
            rot[0] = rot[1] = rot[2] = 0; rot[3] = 1;
            pos[0] = pos[1] = pos[2] = 0;
            scale[0] = scale[1] = scale[2] = 1;
            if (const Prop* p = FindProp(ps, "RelativeLocation")) if (p->vec.size() >= 3) for (int c = 0; c < 3; c++) pos[c] = (float)p->vec[c];
            if (const Prop* p = FindProp(ps, "RelativeRotation")) if (p->vec.size() >= 3) RotatorZuQuat(p->vec.data(), rot);
            if (const Prop* p = FindProp(ps, "RelativeScale")) if (p->vec.size() >= 3) for (int c = 0; c < 3; c++) scale[c] = (float)p->vec[c];
            return true;
        }
    }
    return false;
}

bool ReadSkeleton(Game& g, const std::string& fileOrName, RefSkeleton& sk, std::string& err) {
    Package pk;
    if (!g.LoadPackage(fileOrName, pk, err)) return false;
    int e = pk.FindExport("Skeleton");
    if (e < 0) { err = "kein Skeleton-Export"; return false; }
    const Export& ex = pk.exports[e];
    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
    std::vector<Prop> ps;
    if (!ReadProps(r, ps)) { err = "Skeleton-Eigenschaften kaputt"; return false; }
    if (r.b32()) r.skip(16);
    if (!ReadRefSkeleton(r, sk)) { err = "RefSkeleton kaputt"; return false; }
    sk.retarget.assign(sk.bones.size(), RT_Animation);
    if (const Prop* bt = FindProp(ps, "BoneTree"))
        for (size_t i = 0; i < bt->kids.size() && i < sk.bones.size(); i++) {
            const Prop* q = bt->kids[i].Get("TranslationRetargetingMode");
            if (!q) continue;
            const std::string art = q->str.substr(q->str.find_last_of(':') + 1);
            if (art == "Skeleton") sk.retarget[i] = RT_Skeleton;
            else if (art == "AnimationScaled") sk.retarget[i] = RT_AnimationScaled;
            else if (art == "AnimationRelative") sk.retarget[i] = RT_AnimationRelative;
        }
    return true;
}

bool ReadSkeletalMesh(Game& g, const std::string& file, SkelMesh& m, std::string& err, std::string* trace, bool laden) {
    Tr tr{ trace };
    Package pk;
    if (!g.LoadPackage(file, pk, err)) return false;
    int e = pk.FindExport("SkeletalMesh");
    if (e < 0) { err = "kein SkeletalMesh-Export"; return false; }
    const Export& ex = pk.exports[e];
    m.name = ex.name; m.packageName = pk.name;
    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
    std::vector<Prop> ps;
    if (!ReadProps(r, ps)) { err = "Eigenschaften kaputt"; return false; }
    if (const Prop* p = FindProp(ps, "Skeleton")) {
        std::string path = g.IndexToPath(pk, p->obj, laden);
        size_t dot = path.find('.');
        m.skeletonPath = dot == std::string::npos ? path : path.substr(0, dot);
    }
    bool hasColors = false;
    if (const Prop* p = FindProp(ps, "bHasVertexColors")) hasColors = p->num != 0;
    tr("Eigenschaften bis @%zx, Skeleton %s, Farben %d", r.o, m.skeletonPath.c_str(), hasColors);
    if (r.b32()) r.skip(16);
    r.u16();                // StripFlags
    r.skip(28);             // ImportedBounds
    int32_t nmat = r.i32();
    if (nmat < 0 || nmat > 1000) { err = "Materialanzahl kaputt"; return false; }
    for (int32_t i = 0; i < nmat; i++) {
        int32_t mi = r.i32();
        std::string slot = r.fname();
        if (!pk.legacy && r.b32()) r.fname();   // ImportedMaterialSlotName (Fallen Order: ohne den Schalter)
        r.skip(24);                   // UVChannelData
        std::string path = g.IndexToPath(pk, mi, laden);
        size_t dot = path.find('.');
        m.materials.push_back(dot == std::string::npos ? path : path.substr(0, dot));
        m.slotNames.push_back(slot);
    }
    tr("%d Materialien -> @%zx", nmat, r.o);
    if (!ReadRefSkeleton(r, m.skel)) { err = "RefSkeleton kaputt"; return false; }
    tr("%zu Knochen -> @%zx", m.skel.bones.size(), r.o);
    bool cooked = r.b32();
    if (!cooked) { err = "keine gekochten Renderdaten"; return false; }
    int32_t nlod = r.i32();
    m.lodCount = nlod;
    tr("%d LODs @%zx", nlod, r.o);
    if (nlod <= 0 || nlod > 16) { err = "LOD-Anzahl kaputt"; return false; }

    if (pk.legacy) {
        // Fallen Order (UE 4.21): LOD0 vollstaendig im Export, kein Streaming-Kopf
        uint16_t sf = r.u16();
        int32_t nsec = r.i32();
        tr("LOD0 (4.21): strip %04x, %d Sektionen @%zx", sf, nsec, r.o);
        if (nsec < 0 || nsec > 1000) { err = "Sektionsanzahl kaputt"; return false; }
        for (int32_t i = 0; i < nsec; i++) {
            MeshSection s;
            size_t st = r.o;
            uint16_t ssf = r.u16();
            s.material = r.u16();
            s.baseIndex = r.u32();
            s.numTris = r.u32();
            bool recomp = r.b32();
            bool shadow = r.b32();
            s.baseVertex = r.u32();
            int32_t ncm = r.i32();
            if (ncm < 0 || !r.ok((size_t)ncm * 64)) { err = "ClothMapping kaputt"; return false; }
            r.skip((size_t)ncm * 64);
            int32_t nbm = r.i32();
            if (nbm < 0 || nbm > 65535 || !r.ok((size_t)nbm * 2)) { err = "BoneMap kaputt"; return false; }
            s.boneMap.resize(nbm);
            for (auto& b : s.boneMap) b = r.u16();
            s.numVerts = r.u32();
            uint32_t maxInf = r.u32();
            int16_t clothIdx = (int16_t)r.u16();
            r.skip(20);                  // ClothingData
            size_t dupAt = r.o;
            if (!(ssf & 0x100)) {
                int32_t nd = r.i32();
                if (nd < 0 || !r.ok((size_t)nd * 4)) { err = "DuplicatedVertices kaputt"; return false; }
                r.skip((size_t)nd * 4);
                int32_t ni = r.i32();
                if (ni < 0 || !r.ok((size_t)ni * 8)) { err = "DuplicatedVertices kaputt"; return false; }
                r.skip((size_t)ni * 8);
            }
            s.disabled = r.b32();
            tr("  Sektion %d @%zx: strip %04x mat %d base %u tris %u recomp %d shadow %d bv %u cloth %d bones %d verts %u maxInf %u clothIdx %d dup@%zx disabled %d -> @%zx",
               i, st, ssf, s.material, s.baseIndex, s.numTris, recomp, shadow, s.baseVertex, ncm, nbm, s.numVerts, maxInf, clothIdx, dupAt, s.disabled, r.o);
            if (r.bad) { err = "Sektion kaputt"; return false; }
            m.sections.push_back(std::move(s));
        }
        if (!Indizes(r, m, tr)) { err = "Indexpuffer kaputt"; return false; }
        int32_t nact = r.i32();
        if (nact < 0 || !r.ok((size_t)nact * 2)) { err = "ActiveBones kaputt"; return false; }
        r.skip((size_t)nact * 2);
        int32_t nreq = r.i32();
        if (nreq < 0 || !r.ok((size_t)nreq * 2)) { err = "RequiredBones kaputt"; return false; }
        r.skip((size_t)nreq * 2);
        tr("%d ActiveBones, %d RequiredBones -> @%zx", nact, nreq, r.o);
        if (!VertexDaten(r, m, hasColors, tr, true)) { err = "LOD0-Daten kaputt"; return false; }
    } else {
    // LOD 0
    uint16_t sf = r.u16();
    bool cookedOut = r.b32(), inlined = r.b32();
    int32_t nreq = r.i32(); r.skip((size_t)nreq * 2);
    tr("LOD0: strip %04x cookedOut %d inlined %d, %d RequiredBones -> @%zx", sf, cookedOut, inlined, nreq, r.o);
    if (cookedOut) { err = "LOD0 ausgekocht"; return false; }
    int32_t nsec = r.i32();
    if (nsec < 0 || nsec > 1000) { err = "Sektionsanzahl kaputt"; return false; }
    for (int32_t i = 0; i < nsec; i++) {
        MeshSection s;
        size_t st = r.o;
        uint16_t ssf = r.u16();
        s.material = r.u16();
        s.baseIndex = r.u32();
        s.numTris = r.u32();
        bool recomp = r.b32();
        uint8_t mask = r.u8();
        bool shadow = r.b32();
        s.baseVertex = r.u32();
        int32_t ncm = r.i32();
        r.skip((size_t)ncm * 64);    // FMeshToMeshVertData
        int32_t nbm = r.i32();
        if (nbm < 0 || nbm > 65535 || !r.ok((size_t)nbm * 2)) { err = "BoneMap kaputt"; return false; }
        s.boneMap.resize(nbm);
        for (auto& b : s.boneMap) b = r.u16();
        s.numVerts = r.u32();
        uint32_t maxInf = r.u32();
        int16_t clothIdx = (int16_t)r.u16();
        r.skip(20);                  // ClothingData
        // DuplicatedVerticesBuffer (nur wenn nicht weggestrippt)
        size_t dupAt = r.o;
        if (!(ssf & 0x100)) {
            // Jedi Survivor: zwei einfache TArrays ohne Elementgroesse (uint32 Daten, {Index,Laenge}-Paare)
            int32_t nd = r.i32(); r.skip((size_t)nd * 4);
            int32_t ni = r.i32(); r.skip((size_t)ni * 8);
        }
        s.disabled = r.b32();
        tr("  Sektion %d @%zx: strip %04x mat %d base %u tris %u recomp %d mask %u shadow %d bv %u cloth %d bones %d verts %u maxInf %u clothIdx %d dup@%zx disabled %d -> @%zx",
           i, st, ssf, s.material, s.baseIndex, s.numTris, recomp, mask, shadow, s.baseVertex, ncm, nbm, s.numVerts, maxInf, clothIdx, dupAt, s.disabled, r.o);
        if (r.bad) { err = "Sektion kaputt"; return false; }
        m.sections.push_back(std::move(s));
    }
    int32_t nact = r.i32(); r.skip((size_t)nact * 2);
    uint32_t bufSize = r.u32();
    tr("%d ActiveBones, BuffersSize %u -> @%zx", nact, bufSize, r.o);
    if (inlined) {
        if (!StreamedData(r, m, hasColors, tr)) { err = "LOD0-Daten kaputt"; return false; }
    } else {
        uint32_t flags = r.u32();
        int64_t count, sizeOnDisk;
        if (flags & 0x2000) { count = r.i64(); sizeOnDisk = r.i64(); }
        else { count = r.i32(); sizeOnDisk = r.i32(); }
        int64_t offset = r.i64();
        tr("Bulk: flags %08x count %lld size %lld offset %lld", flags, count, sizeOnDisk, offset);
        std::vector<uint8_t> bulk;
        if (flags & 0x100) {
            uint8_t ct = (flags & 0x800) ? CT_OptionalBulkData : CT_BulkData;
            if (!g.ReadBulk(pk.id, ct, (uint64_t)offset, (uint64_t)sizeOnDisk, bulk, err)) return false;
        } else if (flags & 0x40) {
            bulk.assign(r.p + r.o, r.p + r.o + (size_t)sizeOnDisk);
        } else {
            // am Ende des Pakets
            if ((uint64_t)offset + sizeOnDisk > pk.data.size()) { err = "Bulk ausserhalb"; return false; }
            bulk.assign(pk.data.begin() + (size_t)offset, pk.data.begin() + (size_t)(offset + sizeOnDisk));
        }
        Reader br(bulk.data(), bulk.size(), &pk);
        if (!StreamedData(br, m, hasColors, tr)) { err = "LOD0-Bulkdaten kaputt"; return false; }
        tr("Bulk gelesen bis @%zx von %zu", br.o, bulk.size());
    }
    }   // Survivor
    // Einflussknochen von Sektions-BoneMap auf Skelett umrechnen
    for (auto& s : m.sections) {
        for (uint32_t v = s.baseVertex; v < s.baseVertex + s.numVerts && v < m.numVerts; v++)
            for (uint32_t k = 0; k < m.maxInf; k++) {
                uint16_t& b = m.infBone[v * m.maxInf + k];
                b = b < s.boneMap.size() ? s.boneMap[b] : 0;
            }
    }
    // Abgeschaltete Sektionen (bDisabled) zeichnet UE nie - meist Stoffsimulations-Hilfsnetze
    // ("M_skirt_cloth_sim" bei FO-Vader), die sonst weiss durch den Rock stechen.
    const size_t vorher = m.sections.size();
    m.sections.erase(std::remove_if(m.sections.begin(), m.sections.end(),
                                    [](const MeshSection& s) { return s.disabled; }), m.sections.end());
    m.abgeschaltet = static_cast<int>(vorher - m.sections.size());
    if (m.abgeschaltet) tr("%d abgeschaltete Sektion(en) verworfen", m.abgeschaltet);
    m.lodUsed = 0;
    return true;
}

} // namespace js
