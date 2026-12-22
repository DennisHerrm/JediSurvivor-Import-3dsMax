// js_tex.cpp - Texturen und Materialien
#include "js_tex.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <cstdio>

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
            if (!g.ReadBulk(pk, m.flags, (uint64_t)m.offset, (uint64_t)m.size, d, e2)) continue;
        } else continue;
        if (d.size() < (size_t)m.size) continue;
        if (!Dekodiere(format, d.data(), d.size(), m.w, m.h, rgba, err)) return false;
        w = m.w; h = m.h;
        return true;
    }
    err = "keine lesbare Mip-Stufe";
    return false;
}

std::wstring TexturAlsPng(Game& g, const std::string& texPfad, const std::wstring& cacheOrdner, bool normal, int maxGroesse, std::string& err,
                          int kanal) {
    std::string rel = OhnePunkt(texPfad);
    if (!rel.empty() && rel[0] == '/') rel = rel.substr(1);
    std::replace(rel.begin(), rel.end(), '/', '\\');
    std::wstring ziel = cacheOrdner + L"\\" + Widen(rel) + (maxGroesse > 0 ? L"_" + std::to_wstring(maxGroesse) : L"") +
                        (kanal >= 0 ? std::wstring(L"_") + L"RGBA"[kanal & 3] : L"") + L".png";
    if (GetFileAttributesW(ziel.c_str()) != INVALID_FILE_ATTRIBUTES) return ziel;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    std::string fmt;
    if (!LiesTextur(g, texPfad, maxGroesse, rgba, w, h, fmt, err)) return std::wstring();
    if (normal) {
        // UE rekonstruiert Z aus X/Y; Blau enthaelt bei BC7-Normalen etwas anderes (Cere: Mittel 126).
        // Max liest Blau als Z - also Z hier neu berechnen. DXT5nm (X im Alpha, Rot ~255) erkennen.
        const size_t n = (size_t)w * h;
        double sumR = 0, sumA = 0, sumA2 = 0;
        for (size_t i = 0; i < n; i += 61) { sumR += rgba[i * 4]; sumA += rgba[i * 4 + 3]; sumA2 += (double)rgba[i * 4 + 3] * rgba[i * 4 + 3]; }
        const double cnt = (double)((n + 60) / 61);
        const double mA = sumA / cnt, sdA = std::sqrt(std::max(0.0, sumA2 / cnt - mA * mA));
        const bool xImAlpha = sumR / cnt > 240 && sdA > 4;
        for (size_t i = 0; i < n; i++) {
            uint8_t* p = &rgba[i * 4];
            if (xImAlpha) p[0] = p[3];
            const float x = p[0] / 127.5f - 1.f, y = p[1] / 127.5f - 1.f;
            const float z = std::sqrt(std::max(0.f, 1.f - x * x - y * y));
            p[2] = (uint8_t)std::lround((z * 0.5f + 0.5f) * 255.f);
            p[3] = 255;
        }
    }
    for (size_t i = 3; i < ziel.size(); ++i)
        if (ziel[i] == L'\\') CreateDirectoryW(ziel.substr(0, i).c_str(), nullptr);
    bool mitAlpha = false;
    if (!normal && kanal < 0) for (size_t i = 3; i < rgba.size(); i += 4 * 97) if (rgba[i] < 250) { mitAlpha = true; break; }
    std::vector<uint8_t> px;
    int kan = mitAlpha ? 4 : 3;
    if (kanal >= 0) {
        // Ein Kanal als Graustufen (PNG mit 1 Kanal)
        kan = 1;
        px.resize((size_t)w * h);
        for (size_t i = 0; i < (size_t)w * h; i++) px[i] = rgba[i * 4 + (kanal & 3)];
    } else if (mitAlpha) px.swap(rgba);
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

namespace {

// Wie gut passt ein Parametername zur Farbe / Normal-Map / Deckkraft? 0 = gar nicht.
bool Nebensache(const std::string& n) {
    static const char* const w[] = { "detail", "damage", "wrinkle", "dirt", "blood", "wet", "id map", "overlay", "backlit", "veins",
                                     "vessels", "sclera", "cauter", "burn", "frost", "snow", "mud", "flow", "tangent", "depth",
                                     "position", "x-vector", "roughness", "specular", "occlusion", "emissive", "subsurface" };
    for (const char* s : w) if (n.find(s) != std::string::npos) return true;
    return false;
}

int FarbWert(const std::string& n) {
    if (Nebensache(n) || n.find("normal") != std::string::npos || n.find("opacity") != std::string::npos) return 0;
    if (n.find("base color") != std::string::npos || n.find("basecolor") != std::string::npos || n.find("albedo") != std::string::npos) return 10;
    if (n.find("root diffuse") != std::string::npos) return 9;
    if (n.find("tip diffuse") != std::string::npos) return 8;
    if (n.find("diffuse") != std::string::npos) return 7;
    if (n == "color" || n == "colour" || n.find("color map") != std::string::npos) return 6;
    if (n.find("iris") != std::string::npos && n.find("color") != std::string::npos) return 5;
    if (n.find("mask") != std::string::npos) return 0;
    if (n.find("color") != std::string::npos || n.find("colour") != std::string::npos) return 3;
    return 0;
}

int NormalWert(const std::string& n) {
    if (Nebensache(n) || n.find("normal") == std::string::npos) return 0;
    if (n.find("flat") != std::string::npos) return 0;
    if (n == "normal" || n == "normalmap" || n == "normal map" || n.find("hair normal") != std::string::npos) return 10;
    return 5;
}

int OpazitaetWert(const std::string& n) {
    if (n.find("detail") != std::string::npos || n.find("dirt") != std::string::npos) return 0;
    if (n.find("opacity") != std::string::npos) return 10;
    if (n.find("alpha") != std::string::npos) return 6;
    return 0;
}

int VektorFarbWert(const std::string& n) {
    if (n.find("channel") != std::string::npos || n.find("tangent") != std::string::npos || n.find("emissive") != std::string::npos ||
        n.find("specular") != std::string::npos || n.find("sss") != std::string::npos || n.find("subsurface") != std::string::npos)
        return 0;
    if (n.find("base color") != std::string::npos || n.find("basecolor") != std::string::npos) return 10;
    if (n.find("root diffuse color") != std::string::npos || n.find("hair color") != std::string::npos) return 9;
    if (n.find("diffuse color") != std::string::npos) return 8;
    if (n.find("tint") != std::string::npos) return 5;
    if (n == "color" || n == "colour") return 6;
    return 0;
}

uint8_t ZuSrgb(float lin) {
    lin = std::min(1.f, std::max(0.f, lin));
    float s = lin <= 0.0031308f ? lin * 12.92f : 1.055f * std::pow(lin, 1.f / 2.4f) - 0.055f;
    return (uint8_t)std::lround(s * 255.f);
}

} // namespace

bool LoeseMaterial(Game& g, const std::string& matPfad, const std::wstring& cacheOrdner, TexturSatz& ts, std::vector<std::string>* prot) {
    // Parameter der ganzen Kette sammeln; was das Kind setzt, gilt (erster Fund)
    std::map<std::string, std::string> texturen;          // Parametername (klein) -> Texturpfad
    std::map<std::string, std::vector<double>> vektoren;  // Parametername (klein) -> RGBA linear
    std::map<std::string, double> skalare;                // Parametername (klein) -> Wert
    std::vector<std::string> reihenfolge;
    std::string blend, shading;
    std::vector<std::string> fallback;                    // Texturen nach Namensregel (letzter Ausweg)
    // Fallen Order (UE 4.21): Texturen stecken oft nur im Master; die Instanz nennt in
    // TextureStreamingData die Namen der wirklich benutzten. Dann die Namensregel ueber die
    // ganze Kette, aber nur fuer Texturen aus dieser Liste.
    bool alt = false;
    std::set<std::string> strom;                          // TextureStreamingData-Namen (klein)
    std::vector<std::string> stromListe;                  // dieselben in ihrer Reihenfolge
    std::string pfad = matPfad;
    for (int tiefe = 0; tiefe < 8 && !pfad.empty(); tiefe++) {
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
        if (const Prop* tp = FindProp(ps, "TextureParameterValues"))
            for (const Prop& k : tp->kids) {
                const Prop* info = k.Get("ParameterInfo");
                const Prop* nm = info ? info->Get("Name") : nullptr;
                const Prop* val = k.Get("ParameterValue");
                if (!nm || !val || val->obj == 0) continue;
                std::string tex = OhnePunkt(g.IndexToPath(pk, val->obj));
                if (tex.empty() || tex[0] != '/') continue;
                std::string n = Lower(nm->str);
                while (n.find("  ") != std::string::npos) n.erase(n.find("  "), 1);
                if (!texturen.count(n)) { texturen[n] = tex; reihenfolge.push_back(n); }
            }
        if (const Prop* vp = FindProp(ps, "VectorParameterValues"))
            for (const Prop& k : vp->kids) {
                const Prop* info = k.Get("ParameterInfo");
                const Prop* nm = info ? info->Get("Name") : nullptr;
                const Prop* val = k.Get("ParameterValue");
                if (!nm || !val || val->vec.size() < 3) continue;
                std::string n = Lower(nm->str);
                if (!vektoren.count(n)) vektoren[n] = val->vec;
            }
        if (const Prop* sp = FindProp(ps, "ScalarParameterValues"))
            for (const Prop& k : sp->kids) {
                const Prop* info = k.Get("ParameterInfo");
                const Prop* nm = info ? info->Get("Name") : nullptr;
                const Prop* val = k.Get("ParameterValue");
                if (!nm || !val) continue;
                std::string n = Lower(nm->str);
                if (!skalare.count(n)) skalare[n] = val->num;
            }
        if (blend.empty()) {
            if (const Prop* bo = FindProp(ps, "BasePropertyOverrides")) {
                const Prop* ob = bo->Get("bOverride_BlendMode");
                const Prop* bm = bo->Get("BlendMode");
                if (ob && ob->num != 0 && bm) blend = bm->str;
            }
            if (blend.empty()) if (const Prop* bm = FindProp(ps, "BlendMode")) blend = bm->str;
        }
        if (shading.empty()) {
            if (const Prop* bo = FindProp(ps, "BasePropertyOverrides")) {
                const Prop* ob = bo->Get("bOverride_ShadingModel");
                const Prop* sm = bo->Get("ShadingModel");
                if (ob && ob->num != 0 && sm) shading = sm->str;
            }
            if (shading.empty()) if (const Prop* sm = FindProp(ps, "ShadingModel")) shading = sm->str;
        }
        if (tiefe == 0) alt = pk.legacy;
        if (alt)
            if (const Prop* sd = FindProp(ps, "TextureStreamingData"))
                for (const Prop& k : sd->kids)
                    if (const Prop* tn = k.Get("TextureName"))
                        if (strom.insert(Lower(tn->str)).second) stromListe.push_back(Lower(tn->str));
        if (tiefe == 0 || alt)
            for (size_t i = 0; i < pk.ImportCount(); i++) {   // auch Fallen Order (limports)
                std::string pn, on, cn;
                if (!g.ResolveImport(pk, (int)i, pn, on, cn, false) || pn.empty() || pn[0] != '/') continue;
                fallback.push_back(pn);
            }
        std::string parent;
        if (const Prop* p = FindProp(ps, "Parent")) parent = OhnePunkt(g.IndexToPath(pk, p->obj));
        pfad = (!parent.empty() && parent[0] == '/') ? parent : std::string();
    }
    // Beste Treffer nach Gewicht
    auto beste = [&](int (*wert)(const std::string&), std::string& wahl, std::string& name) {
        int b = 0;
        for (const std::string& n : reihenfolge) {
            const int w = wert(n);
            if (w > b) { b = w; wahl = texturen[n]; name = n; }
        }
    };
    std::string farbe, normal, opaz, nF, nN, nO;
    beste(&FarbWert, farbe, nF);
    beste(&NormalWert, normal, nN);
    beste(&OpazitaetWert, opaz, nO);
    // Haarkarten mit gepackter ROD-Textur (Root/Opacity/Depth) in "Hair Mask Texture": die gilt.
    // "Hair Opacity" haelt dort oft noch die Vorgabe des Master-Materials (Cals Haar).
    for (const std::string& n : reihenfolge)
        if (n.find("hair mask") != std::string::npos && EndetMit(texturen[n], "_rod")) { opaz = texturen[n]; nO = n; break; }
    // Keine Farbtextur als Parameter? Namensregel ueber die Texturen des Materialpakets
    // (Nightbrother: Night_body_C steckt fest im Master, der Vektor "Base Color" ist nur eine Toenung)
    auto nebenTextur = [](const std::string& b) {
        return Enthaelt(b, "detail") || Enthaelt(b, "flat") || Enthaelt(b, "default") || Enthaelt(b, "noise");
    };
    auto farbName = [](const std::string& b) {
        return EndetMit(b, "_c") || EndetMit(b, "_d") || EndetMit(b, "_bc") || EndetMit(b, "_dif") || EndetMit(b, "_diffuse") ||
               EndetMit(b, "_albedo") || EndetMit(b, "_basecolor") || EndetMit(b, "_col");
    };
    auto normalName = [](const std::string& b) {
        return EndetMit(b, "_n") || EndetMit(b, "_nrm") || EndetMit(b, "_normal") || EndetMit(b, "_nml");
    };
    if (farbe.empty() || texturen.empty())
        for (const std::string& pn : fallback) {
            std::string b = Lower(pn.substr(pn.find_last_of('/') + 1));
            if (!strom.empty() && !strom.count(b)) continue;
            if (nebenTextur(b)) continue;
            if (farbe.empty() && farbName(b)) farbe = pn;
            else if (normal.empty() && normalName(b)) normal = pn;
        }
    // Fallen Order: steckt die Textur noch tiefer (Material-Ebenen wie ML_Night_Skin), nennt sie nur
    // noch TextureStreamingData - dann ueber den Dateinamen im Spiel, naechstgelegener Ordner.
    if (alt && (farbe.empty() || normal.empty()))
        for (const std::string& b : stromListe) {
            if (nebenTextur(b)) continue;
            const bool f = farbe.empty() && farbName(b), n = normal.empty() && normalName(b);
            if (!f && !n) continue;
            const std::string pn = g.PaketNachName(b, matPfad);
            if (pn.empty()) continue;
            if (f) farbe = pn;
            else normal = pn;
        }
    // Farbe als Wert, wenn es keine Farbtextur gibt (Haarkappe: "Root Diffuse Color")
    if (farbe.empty()) {
        int b = 0;
        for (auto& kv : vektoren) {
            const int w = VektorFarbWert(kv.first);
            if (w > b) { b = w; ts.farbWert[0] = ZuSrgb((float)kv.second[0]); ts.farbWert[1] = ZuSrgb((float)kv.second[1]); ts.farbWert[2] = ZuSrgb((float)kv.second[2]); ts.hatFarbWert = true; }
        }
        // Haar-Modell von UE (Brauen, Wimpern): Farbe aus Melanin und Roetung, wie
        // GetHairColorFromMelanin - Absorption von Eu-/Phaeomelanin; Faktor 5 fuer die Mehrfachstreuung
        // (mit 2 wirkten die Brauen gelb, im Spiel sind sie dunkel).
        auto mel = skalare.find("hairmelanin");
        if (!ts.hatFarbWert && mel != skalare.end()) {
            const auto rot = skalare.find("hairredness");
            const double m = std::min(0.9999, std::max(0.0, mel->second)), rd = rot == skalare.end() ? 0.0 : std::min(1.0, std::max(0.0, rot->second));
            const double melanin = -std::log(std::max(1.0 - m, 0.0001));
            const double eu = melanin * (1.0 - rd), pheo = melanin * rd;
            const double ab[3] = { eu * 0.506 + pheo * 0.343, eu * 0.841 + pheo * 0.733, eu * 1.653 + pheo * 1.924 };
            double lin[3];
            for (int c = 0; c < 3; c++) lin[c] = std::exp(-5.0 * ab[c]);
            // Streuung im Haar entsaettigt: 40 % zur Helligkeit hin (sonst orange statt braun)
            const double hell = 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2];
            for (int c = 0; c < 3; c++) ts.farbWert[c] = ZuSrgb((float)(lin[c] * 0.6 + hell * 0.4));
            ts.hatFarbWert = true;
        }
        // Maskiert (Wimpern, Brauen) ganz ohne Farbe: dunkles Haarbraun statt Weiss
        if (!ts.hatFarbWert && blend.find("Masked") != std::string::npos) {
            ts.farbWert[0] = 58; ts.farbWert[1] = 44; ts.farbWert[2] = 34;
            ts.hatFarbWert = true;
        }
    }
    // Augen (Shading-Modell Eye): die Iris-Textur liegt im Spiel nur in der Mitte des Augapfels
    // (Iris UV Radius), der Rest ist Lederhaut. Diese Zusammensetzung als eigene Textur.
    const bool auge = shading.find("Eye") != std::string::npos && Lower(nF).find("iris") != std::string::npos;
    const bool maskiert = blend.find("Masked") != std::string::npos;
    const bool durchsichtig = blend.find("Translucent") != std::string::npos || blend.find("Additive") != std::string::npos ||
                              blend.find("Modulate") != std::string::npos;
    ts.alpha = maskiert || durchsichtig;
    // Nur ueberlagernde, durchsichtige Schichten ohne Farbe (Augenschatten, Traenenfilm, Augenhuelle) ausblenden
    ts.unsichtbar = durchsichtig && farbe.empty();
    int maxG = 4096;
    std::string e;
    if (!farbe.empty() && auge) {
        auto rIt = skalare.find("iris uv radius");
        const double radius = rIt != skalare.end() && rIt->second > 0.01 && rIt->second < 0.5 ? rIt->second : 0.15;
        std::string rel = OhnePunkt(farbe);
        if (!rel.empty() && rel[0] == '/') rel = rel.substr(1);
        std::replace(rel.begin(), rel.end(), '/', '\\');
        char rs[32];
        snprintf(rs, sizeof rs, "_auge%03d.png", (int)std::lround(radius * 1000));
        const std::wstring ziel = cacheOrdner + L"\\" + Widen(rel) + Widen(rs);
        if (GetFileAttributesW(ziel.c_str()) != INVALID_FILE_ATTRIBUTES) ts.farbe = ziel;
        else {
            std::vector<uint8_t> iris;
            int iw = 0, ih = 0;
            std::string fmt;
            if (LiesTextur(g, farbe, 1024, iris, iw, ih, fmt, e)) {
                const int n = 1024;
                std::vector<uint8_t> px((size_t)n * n * 3);
                const double lederhaut[3] = { 232, 226, 220 };
                for (int y = 0; y < n; y++)
                    for (int x = 0; x < n; x++) {
                        const double u = (x + 0.5) / n - 0.5, v = (y + 0.5) / n - 0.5;
                        const double r = std::sqrt(u * u + v * v);
                        // weicher Rand (Limbus) ueber 8 % des Radius
                        const double t = std::min(1.0, std::max(0.0, (radius - r) / (radius * 0.08)));
                        const int sx = std::min(iw - 1, std::max(0, (int)((u / radius * 0.5 + 0.5) * iw)));
                        const int sy = std::min(ih - 1, std::max(0, (int)((v / radius * 0.5 + 0.5) * ih)));
                        const uint8_t* s = &iris[((size_t)sy * iw + sx) * 4];
                        for (int c = 0; c < 3; c++) px[((size_t)y * n + x) * 3 + c] = (uint8_t)std::lround(s[c] * t + lederhaut[c] * (1 - t) * (0.85 + 0.15 * (1 - r)));
                    }
                if (SchreibePng(ziel, px.data(), n, n, 3)) ts.farbe = ziel;
            }
        }
        if (ts.farbe.empty() && prot) prot->push_back("Augentextur " + farbe + ": " + e);
    } else if (!farbe.empty()) {
        ts.farbe = TexturAlsPng(g, farbe, cacheOrdner, false, maxG, e);
        if (ts.farbe.empty() && prot) prot->push_back("Textur " + farbe + ": " + e);
    }
    if (!normal.empty()) {
        ts.normal = TexturAlsPng(g, normal, cacheOrdner, true, maxG, e);
        if (ts.normal.empty() && prot) prot->push_back("Textur " + normal + ": " + e);
    }
    if (!opaz.empty() && (maskiert || durchsichtig)) {
        // Kanal aus "Opacity Channel" (Cal: Gruen), sonst Rot (Graustufen-Texturen haben ueberall denselben Wert)
        int kanal = 0;
        for (auto& kv : vektoren)
            if (kv.first.find("opacity channel") != std::string::npos)
                for (int c = 0; c < 4 && c < (int)kv.second.size(); c++) if (kv.second[c] > 0.5) { kanal = c; break; }
        ts.opazitaet = TexturAlsPng(g, opaz, cacheOrdner, false, maxG, e, kanal);
        if (ts.opazitaet.empty() && prot) prot->push_back("Textur " + opaz + ": " + e);
    }
    if (prot) {
        char fw[64] = "";
        if (ts.hatFarbWert) snprintf(fw, sizeof fw, ", Farbwert %d %d %d", ts.farbWert[0], ts.farbWert[1], ts.farbWert[2]);
        prot->push_back("Material " + matPfad + ": Farbe " + (farbe.empty() ? "-" : farbe + " (" + nF + ")") + ", Normal " +
                        (normal.empty() ? "-" : normal) + ", Deckkraft " + (opaz.empty() ? "-" : opaz) + fw + ", " +
                        (blend.empty() ? "Opaque" : blend) + (ts.unsichtbar ? " -> ausgeblendet" : ""));
    }
    return !ts.farbe.empty() || !ts.normal.empty() || ts.hatFarbWert || ts.unsichtbar;
}

} // namespace js
