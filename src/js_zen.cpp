// js_zen.cpp - Zen-Pakete (UE 4.26 IoStore)
#include "js_zen.h"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <cstdio>

namespace js {

// ---------------------------------------------------------------- CityHash64 (Google CityHash v1.1)
namespace {
const uint64_t k0 = 0xc3a5c85c97cb3127ULL, k1 = 0xb492b66fbe98f273ULL, k2 = 0x9ae16a3b2f90404fULL;
inline uint64_t F64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }
inline uint32_t F32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
inline uint64_t Rot(uint64_t v, int s) { return s == 0 ? v : ((v >> s) | (v << (64 - s))); }
inline uint64_t SM(uint64_t v) { return v ^ (v >> 47); }
inline uint64_t Bswap(uint64_t v) { return _byteswap_uint64(v); }
inline uint64_t H16(uint64_t u, uint64_t v, uint64_t mul) {
    uint64_t a = (u ^ v) * mul; a ^= (a >> 47);
    uint64_t b = (v ^ a) * mul; b ^= (b >> 47); b *= mul; return b;
}
inline uint64_t H16(uint64_t u, uint64_t v) { return H16(u, v, 0x9ddfea08eb382d69ULL); }
uint64_t H0to16(const uint8_t* s, size_t len) {
    if (len >= 8) {
        uint64_t mul = k2 + len * 2, a = F64(s) + k2, b = F64(s + len - 8);
        uint64_t c = Rot(b, 37) * mul + a, d = (Rot(a, 25) + b) * mul;
        return H16(c, d, mul);
    }
    if (len >= 4) {
        uint64_t mul = k2 + len * 2, a = F32(s);
        return H16(len + (a << 3), F32(s + len - 4), mul);
    }
    if (len > 0) {
        uint8_t a = s[0], b = s[len >> 1], c = s[len - 1];
        uint32_t y = (uint32_t)a + ((uint32_t)b << 8), z = (uint32_t)len + ((uint32_t)c << 2);
        return SM(y * k2 ^ z * k0) * k2;
    }
    return k2;
}
uint64_t H17to32(const uint8_t* s, size_t len) {
    uint64_t mul = k2 + len * 2, a = F64(s) * k1, b = F64(s + 8), c = F64(s + len - 8) * mul, d = F64(s + len - 16) * k2;
    return H16(Rot(a + b, 43) + Rot(c, 30) + d, a + Rot(b + k2, 18) + c, mul);
}
struct P2 { uint64_t first, second; };
P2 WH32(uint64_t w, uint64_t x, uint64_t y, uint64_t z, uint64_t a, uint64_t b) {
    a += w; b = Rot(b + a + z, 21); uint64_t c = a; a += x; a += y; b += Rot(a, 44);
    return { a + z, b + c };
}
P2 WH32(const uint8_t* s, uint64_t a, uint64_t b) { return WH32(F64(s), F64(s + 8), F64(s + 16), F64(s + 24), a, b); }
uint64_t H33to64(const uint8_t* s, size_t len) {
    uint64_t mul = k2 + len * 2, a = F64(s) * k2, b = F64(s + 8), c = F64(s + len - 24), d = F64(s + len - 32);
    uint64_t e = F64(s + 16) * k2, f = F64(s + 24) * 9, g = F64(s + len - 8), h = F64(s + len - 16) * mul;
    uint64_t u = Rot(a + g, 43) + (Rot(b, 30) + c) * 9, v = ((a + g) ^ d) + f + 1;
    uint64_t w = Bswap((u + v) * mul) + h, x = Rot(e + f, 42) + c, y = (Bswap((v + w) * mul) + g) * mul;
    uint64_t z = e + f + c;
    a = Bswap((x + z) * mul + y) + b;
    b = SM((z + a) * mul + d + h) * mul;
    return b + x;
}
}

uint64_t CityHash64(const void* data, size_t len) {
    const uint8_t* s = (const uint8_t*)data;
    if (len <= 32) return len <= 16 ? H0to16(s, len) : H17to32(s, len);
    if (len <= 64) return H33to64(s, len);
    uint64_t x = F64(s + len - 40), y = F64(s + len - 16) + F64(s + len - 56);
    uint64_t z = H16(F64(s + len - 48) + len, F64(s + len - 24));
    P2 v = WH32(s + len - 64, len, z), w = WH32(s + len - 32, y + k1, x);
    x = x * k1 + F64(s);
    len = (len - 1) & ~(size_t)63;
    do {
        x = Rot(x + y + v.first + F64(s + 8), 37) * k1;
        y = Rot(y + v.second + F64(s + 48), 42) * k1;
        x ^= w.second;
        y += v.first + F64(s + 40);
        z = Rot(z + w.first, 33) * k1;
        v = WH32(s, v.second * k1, x + w.first);
        w = WH32(s + 32, z + w.second, y + F64(s + 16));
        std::swap(z, x);
        s += 64; len -= 64;
    } while (len != 0);
    return H16(H16(v.first, w.first) + SM(y) * k1 + z, H16(v.second, w.second) + x);
}

static uint64_t HashLowerUtf16(const std::string& s) {
    std::wstring w = Widen(Lower(s));
    return CityHash64(w.data(), w.size() * 2);
}
uint64_t PackageIdFromName(const std::string& n) { return HashLowerUtf16(n); }
uint64_t ObjectPathHash(const std::string& path) {
    std::string p = path;
    for (auto& c : p) if (c == '.' || c == ':') c = '/';
    return HashLowerUtf16(p) & ~(3ull << 62);
}

std::string FileToPackageName(const std::string& file) {
    std::string f = file;
    size_t dot = f.find_last_of('.');
    if (dot != std::string::npos) f = f.substr(0, dot);
    // ".../<Plugin>/Content/..." -> "/<Plugin>/..."; SwGame -> Game
    size_t c = f.find("/Content/");
    if (c == std::string::npos) return "/" + f;
    std::string root = f.substr(0, c);
    std::string rest = f.substr(c + 9);
    size_t sl = root.find_last_of('/');
    std::string mod = sl == std::string::npos ? root : root.substr(sl + 1);
    if (mod == "SwGame") mod = "Game";
    return "/" + mod + "/" + rest;
}

// ---------------------------------------------------------------- Namen
static bool ReadNameBatch(const uint8_t* names, size_t nsize, size_t count, std::vector<std::string>& out) {
    size_t o = 0;
    out.reserve(out.size() + count);
    for (size_t i = 0; i < count; i++) {
        if (o + 2 > nsize) return false;
        bool wide = (names[o] & 0x80) != 0;
        size_t len = ((size_t)(names[o] & 0x7F) << 8) | names[o + 1];
        o += 2;
        if (wide) {
            if (o & 1) o++;
            if (o + len * 2 > nsize) return false;
            std::wstring w((const wchar_t*)(names + o), len); o += len * 2;
            out.push_back(Narrow(w));
        } else {
            if (o + len > nsize) return false;
            out.emplace_back((const char*)names + o, len); o += len;
        }
    }
    return true;
}

std::string Package::Name(int32_t idx, int32_t num) const {
    uint32_t i = (uint32_t)idx & 0x3FFFFFFFu;
    std::string s = i < names.size() ? names[i] : ("?name" + std::to_string(idx));
    if (num > 0) s += "_" + std::to_string(num - 1);
    return s;
}
int Package::FindExport(const std::string& cls) const {
    for (size_t i = 0; i < exports.size(); i++) if (exports[i].className == cls) return (int)i;
    return -1;
}

std::string Reader::fstr() {
    int32_t len = i32();
    if (len == 0) return {};
    if (len > 0) {
        if (!ok(len) || len > (1 << 20)) { bad = true; return {}; }
        std::string s((const char*)p + o, len - 1); o += len; return s;
    }
    size_t cnt = (size_t)(-(int64_t)len);
    if (cnt > (1 << 20) || !ok(cnt * 2)) { bad = true; return {}; }
    std::wstring w((const wchar_t*)(p + o), cnt - 1); o += cnt * 2; return Narrow(w);
}

// ---------------------------------------------------------------- Spiel
int SpielImOrdner(const std::wstring& gameDir) {
    if (gameDir.empty()) return 0;
    const std::wstring paks = gameDir + L"\\SwGame\\Content\\Paks\\";
    if (GetFileAttributesW((paks + L"global.utoc").c_str()) != INVALID_FILE_ATTRIBUTES) return 2;
    if (GetFileAttributesW((paks + L"pakchunk0-WindowsNoEditor.pak").c_str()) != INVALID_FILE_ATTRIBUTES) return 1;
    return 0;
}

bool Game::Open(const std::wstring& gameDir, std::string& err) {
    if (!ar_.Open(gameDir, err)) return false;
    if (ar_.IstPak()) {
        // Fallen Order: klassische Pakete, keine globalen Namen
        spiel_ = 1;
        for (auto& f : ar_.AllFiles()) {
            size_t l = f.path.size();
            if (l > 7 && (_stricmp(f.path.c_str() + l - 7, ".uasset") == 0 || _stricmp(f.path.c_str() + l - 5, ".umap") == 0))
                idToFile_[PackageIdFromName(FileToPackageName(f.path))] = f.path;
        }
        return true;
    }
    spiel_ = 2;
    // globale Namen + Skriptobjekte aus global.utoc
    std::vector<uint8_t> nm, hs, meta; std::string e;
    if (!ar_.ReadChunk({ 0, 0, CT_LoaderGlobalNames }, nm, e) || !ar_.ReadChunk({ 0, 0, CT_LoaderGlobalNameHashes }, hs, e)) {
        err = "globale Namen fehlen: " + e; return false;
    }
    if (hs.size() >= 8) ReadNameBatch(nm.data(), nm.size(), hs.size() / 8 - 1, gnames_);
    if (ar_.ReadChunk({ 0, 0, CT_LoaderInitialLoadMeta }, meta, e) && meta.size() >= 4) {
        int32_t n; memcpy(&n, meta.data(), 4);
        for (int32_t i = 0; i < n && 4 + (size_t)(i + 1) * 32 <= meta.size(); i++) {
            const uint8_t* b = meta.data() + 4 + (size_t)i * 32;
            uint32_t ni, nn; uint64_t gi, oi;
            memcpy(&ni, b, 4); memcpy(&nn, b + 4, 4); memcpy(&gi, b + 8, 8); memcpy(&oi, b + 16, 8);
            uint32_t idx = ni & 0x3FFFFFFFu;
            std::string s = idx < gnames_.size() ? gnames_[idx] : "?";
            if (nn > 0) s += "_" + std::to_string(nn - 1);
            script_[gi] = { s, oi };
        }
    }
    for (auto& f : ar_.AllFiles()) {
        size_t l = f.path.size();
        if (l > 7 && (_stricmp(f.path.c_str() + l - 7, ".uasset") == 0 || _stricmp(f.path.c_str() + l - 5, ".umap") == 0))
            idToFile_[PackageIdFromName(FileToPackageName(f.path))] = f.path;
    }
    return true;
}

std::string Game::ScriptObjectName(uint64_t idx) const {
    auto it = script_.find(idx);
    if (it == script_.end()) return {};
    std::string s = it->second.name;
    auto o = script_.find(it->second.outer);
    if (o != script_.end() && it->second.outer != ~0ull) {
        std::string on = o->second.name;
        size_t sl = on.find_last_of('/');
        s = (sl == std::string::npos ? on : on.substr(sl + 1)) + "." + s;
    }
    return s;
}

bool Game::LoadPackageById(uint64_t id, Package& pk, std::string& err) {
    std::string f = FileOfPackageId(id);
    if (f.empty()) { err = "Paket-ID unbekannt"; return false; }
    return LoadPackage(f, pk, err);
}

bool Game::LoadPackage(const std::string& fileOrName, Package& pk, std::string& err) {
    std::string file = fileOrName;
    if (!file.empty() && file[0] == '/') {
        file = FileOfPackageId(PackageIdFromName(fileOrName));
        if (file.empty()) { err = "Paket nicht gefunden: " + fileOrName; return false; }
    }
    if (spiel_ == 1) return LoadLegacyPackage(file, pk, err);
    int c; uint32_t e;
    if (!ar_.FindFile(file, c, e)) { err = "Datei nicht gefunden: " + file; return false; }
    pk = Package();
    pk.file = file;
    pk.name = FileToPackageName(file);
    pk.id = PackageIdFromName(pk.name);
    if (!ar_.Containers()[c]->Read(e, pk.data, err)) return false;
    const auto& d = pk.data;
    if (d.size() < 64) { err = "Paket zu kurz"; return false; }
    Reader r(d.data(), d.size());
    r.skip(16);
    pk.flags = r.u32();
    r.u32(); // CookedHeaderSize
    int32_t nmOff = r.i32(), nmSize = r.i32(), hOff = r.i32(), hSize = r.i32();
    int32_t impOff = r.i32(), expOff = r.i32(), bunOff = r.i32(), grOff = r.i32(), grSize = r.i32();
    (void)hOff;
    if (nmOff < 0 || nmOff + nmSize > (int64_t)d.size() || hSize < 8 || grOff + grSize > (int64_t)d.size()) { err = "Kopf kaputt"; return false; }
    if (!ReadNameBatch(d.data() + nmOff, nmSize, hSize / 8 - 1, pk.names)) { err = "Namensliste kaputt"; return false; }
    for (int32_t o = impOff; o + 8 <= expOff; o += 8) { uint64_t v; memcpy(&v, d.data() + o, 8); pk.imports.push_back(v); }
    size_t nexp = (size_t)(bunOff - expOff) / 72;
    pk.exports.resize(nexp);
    for (size_t i = 0; i < nexp; i++) {
        Reader x(d.data() + expOff + i * 72, 72);
        Export& ex = pk.exports[i];
        x.get<uint64_t>();
        ex.serialSize = x.get<uint64_t>();
        uint32_t ni = x.u32(), nn = x.u32();
        ex.name = pk.Name((int32_t)ni, (int32_t)nn);
        ex.outer = x.get<uint64_t>(); ex.cls = x.get<uint64_t>(); ex.super = x.get<uint64_t>();
        ex.tmpl = x.get<uint64_t>(); ex.globalImport = x.get<uint64_t>();
        ex.flags = x.u32();
        std::string cn = ScriptObjectName(ex.cls);
        size_t dt = cn.find('.');
        ex.className = dt == std::string::npos ? cn : cn.substr(dt + 1);
        if (ex.className.empty()) ex.className = "?";
    }
    // Vorlage als Importnummer (fuer die Blueprint-Vererbung)
    for (auto& ex : pk.exports) {
        if (ex.tmpl == ~0ull || (ex.tmpl >> 62) != 2) continue;
        for (size_t k = 0; k < pk.imports.size(); k++)
            if (pk.imports[k] == ex.tmpl) { ex.tmplImport = (int)k; break; }
    }
    // Klassen aus anderen Paketen (Blueprints, "BP_Harr_C") ueber die Schnellaufloesung benennen
    for (auto& ex : pk.exports) {
        if (ex.className != "?" || (ex.cls >> 62) != 2) continue;
        for (size_t k = 0; k < pk.imports.size(); k++)
            if (pk.imports[k] == ex.cls) {
                std::string pn, on, cn;
                if (ResolveImport(pk, (int)k, pn, on, cn, false)) ex.className = on;
                break;
            }
    }
    // Export-Bundles: Kopfzeilen, dann Eintraege; Daten liegen in Serialize-Reihenfolge hinter dem Kopf
    size_t nTotal = (size_t)(grOff - bunOff) / 8, nh = 0, sum = 0;
    std::vector<std::pair<uint32_t, uint32_t>> heads;
    while (nh + sum < nTotal) {
        uint32_t first, cnt; memcpy(&first, d.data() + bunOff + nh * 8, 4); memcpy(&cnt, d.data() + bunOff + nh * 8 + 4, 4);
        heads.push_back({ first, cnt }); nh++; sum += cnt;
        if (nh > nTotal) break;
    }
    uint64_t pos = (uint64_t)grOff + grSize;
    for (auto& h : heads)
        for (uint32_t k = 0; k < h.second; k++) {
            size_t eo = bunOff + (nh + h.first + k) * 8;
            if (eo + 8 > (size_t)grOff) break;
            uint32_t li, cmd; memcpy(&li, d.data() + eo, 4); memcpy(&cmd, d.data() + eo + 4, 4);
            if (cmd == 1 && li < nexp) { pk.exports[li].dataOffset = pos; pos += pk.exports[li].serialSize; }
        }
    return true;
}

// ---------------------------------------------------------------- klassische Pakete (Fallen Order, UE 4.21)
// .uasset = FPackageFileSummary + Namen/Importe/Exporte, .uexp = Exportdaten. SerialOffset zaehlt so,
// als stuende die .uexp direkt hinter der .uasset - also beide hintereinander in pk.data.
bool Game::LoadLegacyPackage(const std::string& file, Package& pk, std::string& err) {
    pk = Package();
    pk.legacy = true;
    pk.file = file;
    pk.name = FileToPackageName(file);
    pk.id = PackageIdFromName(pk.name);
    if (!ar_.ReadFile(file, pk.data, err)) return false;
    const auto& d = pk.data;
    Reader r(d.data(), d.size());
    if (r.u32() != 0x9E2A83C1u) { err = "kein UE-Paket"; return false; }
    const int32_t legacyVer = r.i32();
    if (legacyVer > -4 || legacyVer < -7) { err = "Paketversion " + std::to_string(legacyVer) + " nicht unterstuetzt"; return false; }
    if (legacyVer != -4) r.i32();                  // LegacyUE3Version
    r.i32(); r.i32();                              // FileVersionUE4, Licensee (0 = unversioniert)
    const int32_t ncv = r.i32();
    if (ncv < 0 || ncv > 1000) { err = "CustomVersions kaputt"; return false; }
    r.skip((size_t)ncv * 20);
    const int32_t totalHeader = r.i32();
    r.fstr();                                      // FolderName
    pk.flags = r.u32();
    const int32_t nameCount = r.i32(), nameOff = r.i32();
    r.i32(); r.i32();                              // GatherableTextData
    const int32_t expCount = r.i32(), expOff = r.i32(), impCount = r.i32(), impOff = r.i32();
    r.i32();                                       // DependsOffset
    r.i32(); r.i32();                              // SoftPackageReferences
    r.i32();                                       // SearchableNamesOffset
    r.i32();                                       // ThumbnailTableOffset
    r.skip(16);                                    // Guid
    const int32_t ngen = r.i32();
    if (ngen < 0 || ngen > 100000) { err = "Generations kaputt"; return false; }
    r.skip((size_t)ngen * 8);
    for (int k = 0; k < 2; k++) { r.skip(10); r.fstr(); }   // Engine-Versionen
    r.u32();                                       // CompressionFlags
    const int32_t ncc = r.i32();
    if (ncc != 0) { err = "komprimiertes Paket (nicht unterstuetzt)"; return false; }
    r.u32();                                       // PackageSource
    const int32_t nadd = r.i32();
    for (int32_t k = 0; k < nadd && !r.bad && k < 10000; k++) r.fstr();
    r.i32();                                       // AssetRegistryDataOffset
    pk.bulkStart = (uint64_t)r.i64();
    if (r.bad || nameOff < 0 || nameCount < 0 || impOff < 0 || expOff < 0 || totalHeader < 0 ||
        (size_t)totalHeader > d.size() || (size_t)impOff + (size_t)impCount * 28 > d.size() ||
        (size_t)expOff + (size_t)expCount * 104 > d.size()) { err = "Paketkopf kaputt"; return false; }
    // Namen: FString + 2 x uint16 Hash
    Reader nr(d.data(), d.size());
    nr.o = (size_t)nameOff;
    pk.names.reserve((size_t)nameCount);
    for (int32_t i = 0; i < nameCount && !nr.bad; i++) { pk.names.push_back(nr.fstr()); nr.skip(4); }
    if (nr.bad) { err = "Namensliste kaputt"; return false; }
    // Exportdaten aus der .uexp anhaengen
    if (file.size() > 7 && _stricmp(file.c_str() + file.size() - 7, ".uasset") == 0) {
        std::vector<uint8_t> uexp;
        std::string e2;
        if (ar_.ReadFile(file.substr(0, file.size() - 7) + ".uexp", uexp, e2)) pk.data.insert(pk.data.end(), uexp.begin(), uexp.end());
    } else if (file.size() > 5 && _stricmp(file.c_str() + file.size() - 5, ".umap") == 0) {
        std::vector<uint8_t> uexp;
        std::string e2;
        if (ar_.ReadFile(file.substr(0, file.size() - 5) + ".uexp", uexp, e2)) pk.data.insert(pk.data.end(), uexp.begin(), uexp.end());
    }
    Reader ir(pk.data.data(), pk.data.size(), &pk);
    ir.o = (size_t)impOff;
    pk.limports.resize((size_t)impCount);
    for (auto& im : pk.limports) {
        im.classPackage = ir.fname(); im.className = ir.fname();
        im.outer = ir.i32(); im.objectName = ir.fname();
    }
    Reader er(pk.data.data(), pk.data.size(), &pk);
    er.o = (size_t)expOff;
    pk.exports.resize((size_t)expCount);
    for (auto& ex : pk.exports) {
        const size_t st = er.o;
        ex.lClass = er.i32(); ex.lSuper = er.i32(); ex.lTmpl = er.i32(); ex.lOuter = er.i32();
        ex.name = er.fname();
        ex.flags = er.u32();
        ex.serialSize = (uint64_t)er.i64();
        ex.dataOffset = (uint64_t)er.i64();
        er.o = st + 104;
        if (ex.dataOffset + ex.serialSize > pk.data.size()) { ex.serialSize = 0; ex.dataOffset = 0; }
        if (ex.lTmpl < 0 && -ex.lTmpl - 1 < impCount) ex.tmplImport = -ex.lTmpl - 1;
    }
    for (auto& ex : pk.exports) {
        if (ex.lClass < 0 && -ex.lClass - 1 < impCount) ex.className = pk.limports[(size_t)(-ex.lClass - 1)].objectName;
        else if (ex.lClass > 0 && ex.lClass - 1 < expCount) ex.className = pk.exports[(size_t)(ex.lClass - 1)].name;
        else ex.className = "Class";
    }
    return true;
}

bool Game::ResolveLegacyImport(const Package& pk, int k, std::string& pkgName, std::string& objName, std::string& className) const {
    if (k < 0 || k >= (int)pk.limports.size()) return false;
    const LImport& im = pk.limports[(size_t)k];
    className = im.className;
    // Kette bis zum Paket: Objekt, Unterobjekt ...
    std::vector<std::string> kette;
    int i = k;
    for (int t = 0; t < 16; t++) {
        const LImport& x = pk.limports[(size_t)i];
        if (x.outer >= 0) { pkgName = x.objectName; break; }
        kette.push_back(x.objectName);
        const int o = -x.outer - 1;
        if (o < 0 || o >= (int)pk.limports.size()) return false;
        i = o;
    }
    if (pkgName.empty()) return false;
    if (kette.empty()) {   // das Paket selbst
        const size_t sl = pkgName.find_last_of('/');
        objName = sl == std::string::npos ? pkgName : pkgName.substr(sl + 1);
        return true;
    }
    if (pkgName.rfind("/Script/", 0) == 0) {
        objName = pkgName.substr(8) + "." + kette.front();
        pkgName = "/Script";
        return true;
    }
    objName = kette.back();
    for (int j = (int)kette.size() - 2; j >= 0; j--) objName += (j == (int)kette.size() - 2 ? ":" : ".") + kette[(size_t)j];
    return true;
}

std::string Game::PaketNachName(const std::string& nameKlein, const std::string& naheBei) {
    std::lock_guard<std::mutex> sperre(blattMutex_);
    if (blatt_.empty())
        for (const auto& fr : ar_.AllFiles()) {
            const std::string& p = fr.path;
            if (p.size() < 8 || _stricmp(p.c_str() + p.size() - 7, ".uasset") != 0) continue;
            const size_t sl = p.find_last_of('/');
            const size_t a = sl == std::string::npos ? 0 : sl + 1;
            blatt_.emplace(Lower(p.substr(a, p.size() - 7 - a)), p);
        }
    std::string beste;
    size_t besteLaenge = 0;
    const auto [von, bis] = blatt_.equal_range(nameKlein);
    for (auto it = von; it != bis; ++it) {
        std::string pn = it->second.substr(0, it->second.size() - 7);   // ohne .uasset
        if (pn.rfind("SwGame/Content/", 0) == 0) pn = "/Game/" + pn.substr(15);
        else if (pn.rfind("Engine/Content/", 0) == 0) pn = "/Engine/" + pn.substr(15);
        else continue;
        size_t n = 0;
        while (n < pn.size() && n < naheBei.size() && tolower((unsigned char)pn[n]) == tolower((unsigned char)naheBei[n])) n++;
        if (beste.empty() || n > besteLaenge) { beste = pn; besteLaenge = n; }
    }
    return beste;
}

bool Game::ReadBulk(const Package& pk, uint32_t flags, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err) {
    if (!pk.legacy) return ReadBulk(pk.id, (flags & 0x800) ? CT_OptionalBulkData : CT_BulkData, off, len, out, err);
    // Fallen Order: eigene Datei neben dem Paket (.ubulk bzw. .uptnl). Der Versatz zaehlt ab dem
    // Ende der Exportdaten (BulkDataStartOffset) - die erste Mip steht mit -BulkDataStartOffset drin.
    off += pk.bulkStart;
    std::string stamm = pk.file;
    const size_t dot = stamm.find_last_of('.');
    if (dot != std::string::npos) stamm = stamm.substr(0, dot);
    return ar_.ReadFile(stamm + ((flags & 0x800) ? ".uptnl" : ".ubulk"), out, err, off, len) && out.size() == len;
}

bool Game::ResolveImport(const Package& pk, int importIdx, std::string& pkgName, std::string& objName, std::string& className, bool laden) {
    if (pk.legacy) return ResolveLegacyImport(pk, importIdx, pkgName, objName, className);
    if (importIdx < 0 || importIdx >= (int)pk.imports.size()) return false;
    uint64_t v = pk.imports[importIdx];
    if (v == ~0ull) return false;
    uint64_t type = v >> 62;
    if (type == 1) { pkgName = "/Script"; objName = ScriptObjectName(v); className = "Class"; return true; }
    if (type != 2) return false;
    uint64_t h = v & ~(3ull << 62);
    // schneller Weg: Hauptobjekt eines Pakets heisst wie das Paket ("/Game/A/B.B")
    for (auto& n : pk.names) {
        if (n.size() < 2 || n[0] != '/' || n.rfind("/Script/", 0) == 0) continue;
        size_t sl = n.find_last_of('/');
        std::string leaf = n.substr(sl + 1);
        if (ObjectPathHash(n + "." + leaf) == h) { pkgName = n; objName = leaf; className.clear(); return true; }
        // Blueprint: Klasse "X_C" und ihr CDO "Default__X_C"
        if (ObjectPathHash(n + "." + leaf + "_C") == h) { pkgName = n; objName = leaf + "_C"; className = "BlueprintGeneratedClass"; return true; }
        if (ObjectPathHash(n + ".Default__" + leaf + "_C") == h) { pkgName = n; objName = "Default__" + leaf + "_C"; className.clear(); return true; }
    }
    // Paketnamen mit Zahlanhang ("..._Inst_2"): die Namensliste fuehrt nur den Stamm, die Zahl
    // steckt im FName. Also Stamm + "_0".."_20" probieren.
    for (auto& n : pk.names) {
        if (n.size() < 2 || n[0] != '/' || n.rfind("/Script/", 0) == 0) continue;
        for (int k = 0; k <= 20; k++) {
            const std::string pn = n + "_" + std::to_string(k);
            const std::string leaf = pn.substr(pn.find_last_of('/') + 1);
            if (ObjectPathHash(pn + "." + leaf) == h) { pkgName = pn; objName = leaf; className.clear(); return true; }
        }
    }
    if (!laden) return false;
    // Kandidaten: alle Pakete, deren Name in der Namensliste steht
    for (auto& n : pk.names) {
        if (n.size() < 2 || n[0] != '/' || n.rfind("/Script/", 0) == 0) continue;
        uint64_t pid = PackageIdFromName(n);
        auto it = expCache_.find(pid);
        if (it == expCache_.end()) {
            Package other; std::string err;
            std::vector<std::pair<uint64_t, std::pair<std::string, std::string>>> lst;
            if (LoadPackageById(pid, other, err))
                for (auto& ex : other.exports) lst.push_back({ ex.globalImport & ~(3ull << 62), { ex.name, ex.className } });
            it = expCache_.emplace(pid, std::move(lst)).first;
        }
        for (auto& p : it->second)
            if (p.first == h) { pkgName = n; objName = p.second.first; className = p.second.second; return true; }
    }
    return false;
}

std::string Game::IndexToPath(const Package& pk, int32_t idx, bool laden) {
    if (idx == 0) return "None";
    if (idx > 0) return idx - 1 < (int)pk.exports.size() ? pk.name + "." + pk.exports[idx - 1].name : "?";
    std::string pn, on, cn;
    if (ResolveImport(pk, -idx - 1, pn, on, cn, laden)) return pn + "." + on;
    char b[32]; snprintf(b, sizeof b, "Import#%d", -idx - 1); return b;
}

bool Game::ReadBulk(uint64_t pkgId, uint8_t chunkType, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err) {
    ChunkId cid{ pkgId, 0, chunkType };
    for (auto& c : ar_.Containers()) {
        int e = c->Find(cid);
        if (e >= 0) return c->ReadRange((uint32_t)e, off, len, out, err);
    }
    err = "Bulk-Chunk fehlt"; return false;
}

// ---------------------------------------------------------------- Eigenschaften
static int NativeStructSize(const std::string& s) {
    static const std::map<std::string, int> m = {
        {"Vector", 12}, {"Vector4", 16}, {"Vector2D", 8}, {"Rotator", 12}, {"Quat", 16}, {"Guid", 16},
        {"Color", 4}, {"LinearColor", 16}, {"IntPoint", 8}, {"IntVector", 12}, {"Box", 25}, {"Box2D", 17},
        {"Plane", 16}, {"Matrix", 64}, {"BoxSphereBounds", 28}, {"FrameNumber", 4}, {"DateTime", 8},
        {"Timespan", 8}, {"Vector_NetQuantize", 12}, {"Vector_NetQuantizeNormal", 12}, {"Vector_NetQuantize10", 12},
        {"Vector_NetQuantize100", 12}, {"TwoVectors", 24}, {"SphericalPoint", 0} };
    auto it = m.find(s);
    return it == m.end() ? -1 : it->second;
}

static void ReadNativeStruct(Reader& r, Prop& p, int size) {
    int nf = size / 4;
    if (p.structName == "Color") { for (int i = 0; i < 4; i++) p.vec.push_back(r.u8()); return; }
    if (p.structName == "Guid") { for (int i = 0; i < 4; i++) p.vec.push_back(r.u32()); return; }
    if (p.structName == "Box" || p.structName == "Box2D") { for (int i = 0; i < nf; i++) p.vec.push_back(r.f32()); r.u8(); return; }
    if (p.structName == "FrameNumber") { p.vec.push_back(r.i32()); return; }
    if (p.structName == "DateTime" || p.structName == "Timespan") { p.vec.push_back((double)r.i64()); return; }
    for (int i = 0; i < nf; i++) p.vec.push_back(r.f32());
}

// Wert lesen (ohne Tag). size = Bytes laut Tag (nur fuer Unbekanntes noetig)
static void ReadValue(Reader& r, Prop& p, const std::string& type, size_t size, bool inArray, int depth) {
    size_t start = r.o;
    if (type == "IntProperty" || type == "UInt32Property") p.num = type[0] == 'I' ? r.i32() : r.u32();
    else if (type == "Int8Property") p.num = (int8_t)r.u8();
    else if (type == "Int16Property" || type == "UInt16Property") p.num = type[0] == 'I' ? (int16_t)r.u16() : r.u16();
    else if (type == "Int64Property" || type == "UInt64Property") p.num = (double)r.i64();
    else if (type == "FloatProperty") p.num = r.f32();
    else if (type == "DoubleProperty") p.num = r.get<double>();
    else if (type == "BoolProperty") { if (inArray) p.num = r.u8(); }
    else if (type == "NameProperty") p.str = r.fname();
    else if (type == "StrProperty") p.str = r.fstr();
    else if (type == "ObjectProperty" || type == "ClassProperty" || type == "WeakObjectProperty" ||
             type == "InterfaceProperty" || type == "LazyObjectProperty") p.obj = r.i32();
    else if (type == "SoftObjectProperty" || type == "SoftClassProperty") { p.str = r.fname(); std::string sub = r.fstr(); if (!sub.empty()) p.str += ":" + sub; }
    else if (type == "EnumProperty") p.str = r.fname();
    else if (type == "ByteProperty") {
        if (inArray) { if (size == 8) p.str = r.fname(); else p.num = r.u8(); }
        else if (p.structName.empty() || p.structName == "None") p.num = r.u8();   // structName haelt hier den EnumName
        else p.str = r.fname();
    }
    else if (type == "TextProperty") { r.skip(size); }
    else if (type == "StructProperty") {
        int ns = NativeStructSize(p.structName);
        if (ns > 0) ReadNativeStruct(r, p, ns);
        else if (!inArray && (p.structName == "SoftObjectPath" || p.structName == "SoftClassPath")) { p.str = r.fname(); r.fstr(); }
        else if (!inArray && size > 0) {
            Reader sub(r.p + r.o, size, r.pkg);
            if (!ReadProps(sub, p.kids, depth + 1) || sub.o != size) p.kids.clear();
            r.skip(size);
        } else if (inArray) {
            if (p.structName == "SoftObjectPath") { p.str = r.fname(); r.fstr(); }
            else ReadProps(r, p.kids, depth + 1);
        }
    }
    else if (type == "ArrayProperty" || type == "SetProperty") {
        Reader sub(r.p + r.o, size, r.pkg);
        if (type == "SetProperty") sub.i32();   // zu entfernende Elemente
        int32_t cnt = sub.i32();
        std::string it = p.inner;
        Prop tmpl;
        if (it == "StructProperty" && type == "ArrayProperty") {
            tmpl.name = sub.fname(); sub.fname(); sub.i32(); sub.i32();
            tmpl.structName = sub.fname(); sub.skip(16); if (sub.u8()) sub.skip(16);
        }
        size_t elemSize = cnt > 0 ? (size - sub.o) / cnt : 0;
        for (int32_t i = 0; i < cnt && !sub.bad && i < 1000000; i++) {
            Prop e; e.name = std::to_string(i); e.type = it; e.structName = tmpl.structName;
            ReadValue(sub, e, it, elemSize, true, depth + 1);
            p.kids.push_back(std::move(e));
        }
        r.skip(size);
    }
    else r.skip(size);   // MapProperty, Delegates usw.
    if (type != "ArrayProperty" && type != "SetProperty" && type != "StructProperty" && !inArray && type != "TextProperty" && type != "BoolProperty")
        if (r.o - start != size) r.o = start + size;   // Sicherheitsnetz
    p.valOffset = start; p.valSize = r.o - start;
}

bool ReadProps(Reader& r, std::vector<Prop>& out, int depth) {
    if (depth > 32) return false;
    while (!r.bad) {
        Prop p;
        p.name = r.fname();
        if (r.bad) return false;
        if (p.name == "None") return true;
        p.type = r.fname();
        int32_t size = r.i32();
        p.arrayIndex = r.i32();
        if (p.type == "StructProperty") { p.structName = r.fname(); r.skip(16); }
        else if (p.type == "BoolProperty") { p.num = r.u8(); }
        else if (p.type == "ByteProperty" || p.type == "EnumProperty") { p.structName = r.fname(); }
        else if (p.type == "ArrayProperty" || p.type == "SetProperty") { p.inner = r.fname(); }
        else if (p.type == "MapProperty") { p.inner = r.fname(); r.fname(); }
        if (r.u8()) r.skip(16);
        if (size < 0 || !r.ok((size_t)size)) { r.bad = true; return false; }
        size_t end = r.o + size;
        ReadValue(r, p, p.type, (size_t)size, false, depth);
        r.o = end;
        out.push_back(std::move(p));
    }
    return false;
}

const Prop* FindProp(const std::vector<Prop>& ps, const std::string& n) {
    for (auto& p : ps) if (p.name == n) return &p;
    return nullptr;
}

void DumpProps(const std::vector<Prop>& ps, std::string& out, int ind) {
    char b[256];
    for (auto& p : ps) {
        out.append(ind * 2, ' ');
        out += p.name;
        if (p.arrayIndex) out += "[" + std::to_string(p.arrayIndex) + "]";
        out += " (" + p.type + (p.structName.empty() ? "" : " " + p.structName) + (p.inner.empty() ? "" : " of " + p.inner) + ")";
        if (!p.str.empty()) out += " = " + p.str;
        else if (p.type == "ObjectProperty") out += " = obj " + std::to_string(p.obj);
        else if (!p.vec.empty()) { out += " ="; for (double v : p.vec) { snprintf(b, sizeof b, " %g", v); out += b; } }
        else if (p.kids.empty()) { snprintf(b, sizeof b, " = %g", p.num); out += b; }
        if ((p.type == "ArrayProperty" || p.type == "SetProperty") && p.kids.size() > 0) out += " [" + std::to_string(p.kids.size()) + "]";
        out += "\n";
        if (!p.kids.empty()) {
            size_t lim = std::min<size_t>(p.kids.size(), 40);
            std::vector<Prop> sub(p.kids.begin(), p.kids.begin() + lim);
            DumpProps(sub, out, ind + 1);
            if (lim < p.kids.size()) { out.append(ind * 2 + 2, ' '); out += "...\n"; }
        }
    }
}

} // namespace js
