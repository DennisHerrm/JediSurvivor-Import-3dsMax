// js_tex.cpp - Texturen und Materialien
#include "js_tex.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#pragma warning(push, 0)
#define BCDEC_IMPLEMENTATION
#include "bcdec.h"
#include "miniz.h"
#pragma warning(pop)

namespace js {

namespace {

float Half(uint16_t h) {
    uint32_t s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
    float v;
    if (e == 0) v = std::ldexp((float)m, -24);
    else if (e == 31) v = m ? 0.f : 65504.f;
    else v = std::ldexp((float)(m | 1024), (int)e - 25);
    return s ? -v : v;
}

uint8_t Byte(float f) { return (uint8_t)std::lround(std::min(1.f, std::max(0.f, f)) * 255.f); }

struct Mip { uint32_t flags = 0; int64_t count = 0, size = 0, offset = 0; size_t inlineAt = 0; int w = 0, h = 0; };

// Blockformate: Bytes je 4x4-Block, 0 = unkomprimiert
int BlockBytes(const std::string& f) {
    if (f == "PF_DXT1" || f == "PF_BC4") return 8;
    if (f == "PF_DXT3" || f == "PF_DXT5" || f == "PF_BC5" || f == "PF_BC6H" || f == "PF_BC7") return 16;
    return 0;
}
int PixelBytes(const std::string& f) {
    if (f == "PF_B8G8R8A8" || f == "PF_R8G8B8A8") return 4;
    if (f == "PF_G8" || f == "PF_A8" || f == "PF_L8") return 1;
    if (f == "PF_FloatRGBA") return 8;
    if (f == "PF_G16") return 2;
    return 0;
}

bool Dekodiere(const std::string& f, const uint8_t* d, size_t n, int w, int h, std::vector<uint8_t>& rgba, std::string& err) {
    rgba.assign((size_t)w * h * 4, 255);
    int bb = BlockBytes(f);
    if (bb) {
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        if ((size_t)bw * bh * bb > n) { err = "Mip zu kurz"; return false; }
        uint8_t blk[4 * 4 * 4];
        float fblk[4 * 4 * 3];
        for (int by = 0; by < bh; by++)
            for (int bx = 0; bx < bw; bx++) {
                const uint8_t* q = d + ((size_t)by * bw + bx) * bb;
                if (f == "PF_DXT1") bcdec_bc1(q, blk, 16);
                else if (f == "PF_DXT3") bcdec_bc2(q, blk, 16);
                else if (f == "PF_DXT5") bcdec_bc3(q, blk, 16);
                else if (f == "PF_BC7") bcdec_bc7(q, blk, 16);
                else if (f == "PF_BC4") {
                    uint8_t r[16]; bcdec_bc4(q, r, 4);
                    for (int i = 0; i < 16; i++) { blk[i * 4] = blk[i * 4 + 1] = blk[i * 4 + 2] = r[i]; blk[i * 4 + 3] = 255; }
                } else if (f == "PF_BC5") {
                    uint8_t rg[32]; bcdec_bc5(q, rg, 8);
                    for (int i = 0; i < 16; i++) {
                        float x = rg[i * 2] / 127.5f - 1.f, y = rg[i * 2 + 1] / 127.5f - 1.f;
                        float z = std::sqrt(std::max(0.f, 1.f - x * x - y * y));
                        blk[i * 4] = rg[i * 2]; blk[i * 4 + 1] = rg[i * 2 + 1]; blk[i * 4 + 2] = Byte(z * 0.5f + 0.5f); blk[i * 4 + 3] = 255;
                    }
                } else if (f == "PF_BC6H") {
                    bcdec_bc6h_float(q, fblk, 12, 0);
                    for (int i = 0; i < 16; i++) {
                        for (int c = 0; c < 3; c++) { float v = fblk[i * 3 + c]; blk[i * 4 + c] = Byte(v / (1.f + v)); }
                        blk[i * 4 + 3] = 255;
                    }
                }
                for (int y = 0; y < 4; y++) {
                    int py = by * 4 + y; if (py >= h) break;
                    for (int x = 0; x < 4; x++) {
                        int px = bx * 4 + x; if (px >= w) break;
                        memcpy(&rgba[((size_t)py * w + px) * 4], &blk[(y * 4 + x) * 4], 4);
                    }
                }
            }
        return true;
    }
    int pb = PixelBytes(f);
    if (!pb) { err = "Pixelformat " + f + " nicht unterstuetzt"; return false; }
    if ((size_t)w * h * pb > n) { err = "Mip zu kurz"; return false; }
    for (size_t i = 0; i < (size_t)w * h; i++) {
        uint8_t* o = &rgba[i * 4];
        const uint8_t* s = d + i * pb;
        if (f == "PF_B8G8R8A8") { o[0] = s[2]; o[1] = s[1]; o[2] = s[0]; o[3] = s[3]; }
        else if (f == "PF_R8G8B8A8") memcpy(o, s, 4);
        else if (pb == 1) { o[0] = o[1] = o[2] = s[0]; }
        else if (f == "PF_G16") { o[0] = o[1] = o[2] = s[1]; }
        else if (f == "PF_FloatRGBA") {
            for (int c = 0; c < 4; c++) { uint16_t hv; memcpy(&hv, s + c * 2, 2); o[c] = Byte(Half(hv)); }
        }
    }
    return true;
}

std::string OhnePunkt(const std::string& p) {
    size_t d = p.find('.');
    return d == std::string::npos ? p : p.substr(0, d);
}

bool Enthaelt(const std::string& s, const char* w) { return Lower(s).find(w) != std::string::npos; }

bool EndetMit(const std::string& s, const char* e) {
    std::string l = Lower(s);
    size_t n = strlen(e);
    return l.size() >= n && l.compare(l.size() - n, n, e) == 0;
}

} // namespace

bool LiesTextur(Game& g, const std::string& texPfad, int maxGroesse, std::vector<uint8_t>& rgba, int& w, int& h,
                std::string& format, std::string& err) {
    Package pk;
    if (!g.LoadPackage(texPfad, pk, err)) return false;
    int e = pk.FindExport("Texture2D");
    if (e < 0) {
        for (size_t i = 0; i < pk.exports.size(); i++)
            if (pk.exports[i].className.find("Texture") != std::string::npos) { e = (int)i; break; }
    }
    if (e < 0) { err = "kein Texture2D-Export"; return false; }
    const Export& ex = pk.exports[e];
    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
    std::vector<Prop> ps;
    if (!ReadProps(r, ps)) { err = "Textur-Eigenschaften kaputt"; return false; }
    if (r.b32()) r.skip(16);
    r.u16(); r.u16();                 // StripFlags UTexture + UTexture2D
    if (!r.b32()) { err = "Textur nicht gekocht"; return false; }
    std::string pf = r.fname();
    if (pf == "None" || r.bad) { err = "keine Plattformdaten"; return false; }
    r.i64();                          // SkipOffset
    int sx = r.i32(), sy = r.i32();
    uint32_t packed = r.u32();
    format = r.fstr();
    if (packed & (1u << 30)) r.skip(8);   // OptData
    r.i32();                          // FirstMipToSerialize
    int nmips = r.i32();
    if (nmips <= 0 || nmips > 20 || r.bad) { err = "Mip-Anzahl kaputt"; return false; }
    std::vector<Mip> mips(nmips);
    for (auto& m : mips) {
        r.b32();                      // bCooked
        m.flags = r.u32();
        if (m.flags & 0x2000) { m.count = r.i64(); m.size = r.i64(); }
        else { m.count = r.i32(); m.size = r.i32(); }
        m.offset = r.i64();
        if (m.flags & 0x40) { m.inlineAt = r.o; r.skip((size_t)m.size); }
        m.w = r.i32(); m.h = r.i32(); r.i32();
        if (r.bad) { err = "Mip-Kopf kaputt"; return false; }
    }
    (void)sx; (void)sy;
    // groesste Stufe bis maxGroesse, deren Daten lesbar sind
    for (const Mip& m : mips) {
        if (maxGroesse > 0 && std::max(m.w, m.h) > maxGroesse) continue;
        if (m.flags & 0x20) continue;             // unbenutzt
        std::vector<uint8_t> d;
        std::string e2;
        if (m.flags & 0x40) d.assign(r.p + m.inlineAt, r.p + m.inlineAt + (size_t)m.size);
        else if (m.flags & 0x100) {
            uint8_t ct = (m.flags & 0x800) ? CT_OptionalBulkData : CT_BulkData;
            if (!g.ReadBulk(pk.id, ct, (uint64_t)m.offset, (uint64_t)m.size, d, e2)) continue;
        } else continue;
        if (d.size() < (size_t)m.size) continue;
        if (!Dekodiere(format, d.data(), d.size(), m.w, m.h, rgba, err)) return false;
        w = m.w; h = m.h;
        return true;
    }
    err = "keine lesbare Mip-Stufe";
    return false;
}

std::wstring TexturAlsPng(Game& g, const std::string& texPfad, const std::wstring& cacheOrdner, bool normal, int maxGroesse, std::string& err) {
    std::string rel = OhnePunkt(texPfad);
    if (!rel.empty() && rel[0] == '/') rel = rel.substr(1);
    std::replace(rel.begin(), rel.end(), '/', '\\');
    std::wstring ziel = cacheOrdner + L"\\" + Widen(rel) + (maxGroesse > 0 ? L"_" + std::to_wstring(maxGroesse) : L"") + L".png";
    if (GetFileAttributesW(ziel.c_str()) != INVALID_FILE_ATTRIBUTES) return ziel;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    std::string fmt;
    if (!LiesTextur(g, texPfad, maxGroesse, rgba, w, h, fmt, err)) return std::wstring();
    for (size_t i = 3; i < ziel.size(); ++i)
        if (ziel[i] == L'\\') CreateDirectoryW(ziel.substr(0, i).c_str(), nullptr);
    bool mitAlpha = false;
    if (!normal) for (size_t i = 3; i < rgba.size(); i += 4 * 97) if (rgba[i] < 250) { mitAlpha = true; break; }
    std::vector<uint8_t> px;
    int kan = mitAlpha ? 4 : 3;
    if (mitAlpha) px.swap(rgba);
    else {
        px.resize((size_t)w * h * 3);
        for (size_t i = 0; i < (size_t)w * h; i++) memcpy(&px[i * 3], &rgba[i * 4], 3);
    }
    size_t laenge = 0;
    void* png = tdefl_write_image_to_png_file_in_memory_ex(px.data(), w, h, kan, &laenge, 1, MZ_FALSE);
    if (png == nullptr) { err = "PNG-Kodierung fehlgeschlagen"; return std::wstring(); }
    HANDLE f = CreateFileW(ziel.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = false;
    if (f != INVALID_HANDLE_VALUE) {
        DWORD n = 0;
        ok = WriteFile(f, png, (DWORD)laenge, &n, nullptr) && n == laenge;
        CloseHandle(f);
    }
    mz_free(png);
    if (!ok) { DeleteFileW(ziel.c_str()); err = "PNG nicht schreibbar"; return std::wstring(); }
    return ziel;
}

bool SchreibePng(const std::wstring& datei, const uint8_t* px, int w, int h, int kanaele) {
    for (size_t i = 3; i < datei.size(); ++i)
        if (datei[i] == L'\\') CreateDirectoryW(datei.substr(0, i).c_str(), nullptr);
    size_t laenge = 0;
    void* png = tdefl_write_image_to_png_file_in_memory_ex(px, w, h, kanaele, &laenge, 6, MZ_FALSE);
    if (png == nullptr) return false;
    bool ok = false;
    HANDLE f = CreateFileW(datei.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD n = 0;
        ok = WriteFile(f, png, (DWORD)laenge, &n, nullptr) && n == laenge;
        CloseHandle(f);
    }
    mz_free(png);
    return ok;
}

bool LoeseMaterial(Game& g,const std::string& matPfad, const std::wstring& cacheOrdner, TexturSatz& ts, std::vector<std::string>* prot) {
    std::string farbe, normal, quelle = matPfad;
    bool alpha = false, alphaGesetzt = false;
    std::vector<std::string> alleTex;
    std::string pfad = matPfad;
    for (int tiefe = 0; tiefe < 6 && !pfad.empty() && (farbe.empty() || normal.empty()); tiefe++) {
        Package pk; std::string e;
        if (!g.LoadPackage(pfad, pk, e)) { if (prot) prot->push_back("Material " + pfad + ": " + e); break; }
        if (pk.exports.empty()) break;
        int ei = 0;
        for (size_t i = 0; i < pk.exports.size(); i++)
            if (pk.exports[i].className.find("Material") != std::string::npos) { ei = (int)i; break; }
        const Export& ex = pk.exports[ei];
        Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
        std::vector<Prop> ps;
        ReadProps(r, ps);
        if (const Prop* tp = FindProp(ps, "TextureParameterValues")) {
            for (const Prop& k : tp->kids) {
                const Prop* info = k.Get("ParameterInfo");
                const Prop* nm = info ? info->Get("Name") : nullptr;
                const Prop* val = k.Get("ParameterValue");
                if (!nm || !val || val->obj == 0) continue;
                std::string tex = OhnePunkt(g.IndexToPath(pk, val->obj));
                if (tex.empty() || tex[0] != '/') continue;
                alleTex.push_back(tex);
                std::string n = Lower(nm->str);
                bool nebensache = Enthaelt(n, "detail") || Enthaelt(n, "damage") || Enthaelt(n, "wrinkle") || Enthaelt(n, "mask") ||
                                  Enthaelt(n, "id map") || Enthaelt(n, "dirt") || Enthaelt(n, "blood") || Enthaelt(n, "wet");
                if (nebensache) continue;
                if (farbe.empty() && (Enthaelt(n, "base color") || Enthaelt(n, "basecolor") || Enthaelt(n, "diffuse") ||
                                      Enthaelt(n, "albedo") || n == "color" || Enthaelt(n, "colour")))
                    farbe = tex;
                else if (normal.empty() && Enthaelt(n, "normal")) normal = tex;
            }
        }
        if (!alphaGesetzt) {
            if (const Prop* bo = FindProp(ps, "BasePropertyOverrides")) {
                const Prop* ob = bo->Get("bOverride_BlendMode");
                const Prop* bm = bo->Get("BlendMode");
                if (ob && ob->num != 0 && bm) { alpha = bm->str.find("Masked") != std::string::npos || bm->str.find("Translucent") != std::string::npos; alphaGesetzt = true; }
            }
            if (const Prop* bm = FindProp(ps, "BlendMode")) {
                alpha = bm->str.find("Masked") != std::string::npos || bm->str.find("Translucent") != std::string::npos; alphaGesetzt = true;
            }
        }
        // Namensregel ueber alle referenzierten Texturen des Pakets
        if (farbe.empty() || normal.empty()) {
            for (size_t i = 0; i < pk.imports.size(); i++) {
                std::string pn, on, cn;
                if (!g.ResolveImport(pk, (int)i, pn, on, cn, false) || pn.empty() || pn[0] != '/') continue;
                std::string b = Lower(on);
                if (Enthaelt(b, "detail") || Enthaelt(b, "flat") || Enthaelt(b, "default") || Enthaelt(b, "noise")) continue;
                if (farbe.empty() && (EndetMit(b, "_c") || EndetMit(b, "_d") || EndetMit(b, "_bc") || EndetMit(b, "_dif") ||
                                      EndetMit(b, "_diffuse") || EndetMit(b, "_albedo") || EndetMit(b, "_basecolor") || EndetMit(b, "_col")))
                    farbe = pn;
                else if (normal.empty() && (EndetMit(b, "_n") || EndetMit(b, "_nrm") || EndetMit(b, "_normal") || EndetMit(b, "_nml")))
                    normal = pn;
            }
        }
        std::string parent;
        if (const Prop* p = FindProp(ps, "Parent")) parent = OhnePunkt(g.IndexToPath(pk, p->obj));
        pfad = (!parent.empty() && parent[0] == '/') ? parent : std::string();
    }
    ts.alpha = alpha;
    int maxG = 4096;
    std::string e;
    if (!farbe.empty()) {
        ts.farbe = TexturAlsPng(g, farbe, cacheOrdner, false, maxG, e);
        if (ts.farbe.empty() && prot) prot->push_back("Textur " + farbe + ": " + e);
    }
    if (!normal.empty()) {
        ts.normal = TexturAlsPng(g, normal, cacheOrdner, true, maxG, e);
        if (ts.normal.empty() && prot) prot->push_back("Textur " + normal + ": " + e);
    }
    if (prot) prot->push_back("Material " + quelle + ": Farbe " + (farbe.empty() ? "-" : farbe) + ", Normal " + (normal.empty() ? "-" : normal) +
                              (alpha ? ", maskiert" : ""));
    return !ts.farbe.empty() || !ts.normal.empty();
}

} // namespace js
