// js_io.cpp - IoStore-Container lesen (UE 4.26, TOC-Version 2 "DirectoryIndex")
//             und klassische .pak (Fallen Order, Version 7)
#include "js_io.h"
#include <windows.h>
#include <algorithm>
#include <cstring>

namespace js {

std::string Lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

// ---------------------------------------------------------------- Oodle
typedef intptr_t (WINAPI *OodleLZ_Decompress_t)(const void*, intptr_t, void*, intptr_t, int, int, int,
                                                void*, intptr_t, void*, void*, void*, intptr_t, int);
static OodleLZ_Decompress_t g_oodle = nullptr;

bool LoadOodle(const std::wstring& gameDir, std::string& err) {
    if (g_oodle) return true;
    const wchar_t* names[] = { L"oo2core_9_win64.dll", L"oo2core_8_win64.dll", L"oo2core_7_win64.dll" };
    const wchar_t* subs[] = { L"\\Engine\\Binaries\\ThirdParty\\Oodle\\Win64\\", L"\\SwGame\\Binaries\\Win64\\", L"\\" };
    for (auto sub : subs) for (auto n : names) {
        std::wstring p = gameDir + sub + n;
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        HMODULE h = LoadLibraryW(p.c_str());
        if (!h) continue;
        g_oodle = (OodleLZ_Decompress_t)GetProcAddress(h, "OodleLZ_Decompress");
        if (g_oodle) return true;
    }
    err = "Oodle (oo2core_*_win64.dll) nicht im Spielordner gefunden";
    return false;
}

bool OodleDecompress(const uint8_t* src, size_t srcLen, uint8_t* dst, size_t dstLen) {
    if (!g_oodle) return false;
    intptr_t r = g_oodle(src, (intptr_t)srcLen, dst, (intptr_t)dstLen, 1, 0, 0, nullptr, 0, nullptr, nullptr, nullptr, 0, 3);
    return r == (intptr_t)dstLen;
}

// ---------------------------------------------------------------- Lesehilfen
namespace {
struct Rd {
    const uint8_t* p; size_t n; size_t o = 0; bool bad = false;
    Rd(const uint8_t* d, size_t s) : p(d), n(s) {}
    template<class T> T get() { T v{}; if (o + sizeof(T) > n) { bad = true; o = n; return v; } memcpy(&v, p + o, sizeof(T)); o += sizeof(T); return v; }
    uint32_t u32() { return get<uint32_t>(); }
    int32_t i32() { return get<int32_t>(); }
    std::string fstr() {
        int32_t len = i32();
        if (len == 0) return {};
        if (len > 0) {
            if ((size_t)len > n - o) { bad = true; return {}; }
            std::string s((const char*)p + o, len - 1); o += len; return s;
        }
        size_t cnt = (size_t)(-len);
        if (cnt * 2 > n - o) { bad = true; return {}; }
        std::wstring w((const wchar_t*)(p + o), cnt - 1); o += cnt * 2; return Narrow(w);
    }
};
uint64_t be40(const uint8_t* b) { uint64_t v = 0; for (int i = 0; i < 5; i++) v = (v << 8) | b[i]; return v; }
}

bool Container::Open(const std::wstring& utocPath, std::string& err) {
    HANDLE h = CreateFileW(utocPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = "utoc nicht lesbar"; return false; }
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    std::vector<uint8_t> d((size_t)sz.QuadPart);
    DWORD got = 0; BOOL ok = ReadFile(h, d.data(), (DWORD)d.size(), &got, nullptr);
    CloseHandle(h);
    if (!ok || got != d.size() || d.size() < 0x90) { err = "utoc zu kurz"; return false; }
    if (memcmp(d.data(), "-==--==--==--==-", 16) != 0) { err = "utoc: falsche Kennung"; return false; }
    Rd r(d.data(), d.size()); r.o = 16;
    uint8_t ver = r.get<uint8_t>(); r.o = 20;
    uint32_t hdrSize = r.u32(), entryCount = r.u32(), blockCount = r.u32(), blockEntrySize = r.u32();
    uint32_t methodCount = r.u32(), methodLen = r.u32();
    blockSize_ = r.u32();
    uint32_t dirIndexSize = r.u32();
    r.o = 0x50; uint8_t flags = r.get<uint8_t>();
    if (ver < 2 || blockEntrySize != 12) { err = "utoc: unbekannte Version"; return false; }
    if (flags & 2) { err = "utoc: verschluesselt"; return false; }
    r.o = hdrSize;
    entries_.resize(entryCount);
    for (uint32_t i = 0; i < entryCount; i++) {
        const uint8_t* b = d.data() + r.o; r.o += 12;
        memcpy(&entries_[i].cid.id, b, 8);
        memcpy(&entries_[i].cid.index, b + 8, 2);
        entries_[i].cid.type = b[11];
    }
    for (uint32_t i = 0; i < entryCount; i++) {
        const uint8_t* b = d.data() + r.o; r.o += 10;
        entries_[i].offset = be40(b);
        entries_[i].length = be40(b + 5);
    }
    blocks_.resize(blockCount);
    for (uint32_t i = 0; i < blockCount; i++) {
        const uint8_t* b = d.data() + r.o; r.o += 12;
        uint64_t off = 0; memcpy(&off, b, 5);
        uint32_t cs = 0, us = 0; memcpy(&cs, b + 5, 3); memcpy(&us, b + 8, 3);
        blocks_[i] = { off, cs, us, b[11] };
    }
    methods_.push_back("None");
    for (uint32_t i = 0; i < methodCount; i++) {
        methods_.push_back(std::string((const char*)d.data() + r.o, strnlen((const char*)d.data() + r.o, methodLen)));
        r.o += methodLen;
    }
    if (flags & 4) { err = "utoc: signiert (nicht unterstuetzt)"; return false; }
    if ((flags & 8) && dirIndexSize > 0 && r.o + dirIndexSize <= d.size()) {
        Rd di(d.data() + r.o, dirIndexSize);
        std::string mount = di.fstr();
        struct DirE { uint32_t name, firstChild, nextSib, firstFile; };
        struct FileE { uint32_t name, next, user; };
        uint32_t nd = di.u32(); std::vector<DirE> dirs(nd);
        for (auto& e : dirs) { e.name = di.u32(); e.firstChild = di.u32(); e.nextSib = di.u32(); e.firstFile = di.u32(); }
        uint32_t nf = di.u32(); std::vector<FileE> fl(nf);
        for (auto& e : fl) { e.name = di.u32(); e.next = di.u32(); e.user = di.u32(); }
        uint32_t ns = di.u32(); std::vector<std::string> strs(ns);
        for (auto& s : strs) s = di.fstr();
        if (!di.bad) {
            if (mount.rfind("../../../", 0) == 0) mount = mount.substr(9);
            // iterativ durch den Baum
            struct St { uint32_t dir; std::string path; };
            std::vector<St> stack;
            if (nd) stack.push_back({ 0, mount });
            while (!stack.empty()) {
                St s = stack.back(); stack.pop_back();
                const DirE& de = dirs[s.dir];
                for (uint32_t f = de.firstFile; f != 0xFFFFFFFFu && f < nf; f = fl[f].next)
                    if (fl[f].name < ns) files_.push_back({ s.path + strs[fl[f].name], fl[f].user });
                for (uint32_t c = de.firstChild; c != 0xFFFFFFFFu && c < nd; c = dirs[c].nextSib) {
                    std::string p = s.path;
                    if (dirs[c].name < ns) p += strs[dirs[c].name] + "/";
                    stack.push_back({ c, p });
                }
            }
        }
    }
    for (uint32_t i = 0; i < entryCount; i++) byId_[entries_[i].cid] = i;

    ucasPath_ = utocPath.substr(0, utocPath.size() - 5) + L".ucas";
    fh_ = CreateFileW(ucasPath_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (fh_ == INVALID_HANDLE_VALUE) { fh_ = nullptr; err = "ucas nicht lesbar"; return false; }
    size_t sl = utocPath.find_last_of(L"\\/");
    name_ = utocPath.substr(sl + 1);
    return true;
}

bool Container::Read(uint32_t entry, std::vector<uint8_t>& out, std::string& err) {
    if (entry >= entries_.size()) { err = "Eintrag ausserhalb"; return false; }
    return ReadRange(entry, 0, entries_[entry].length, out, err);
}

bool Container::ReadRange(uint32_t entry, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err) {
    if (entry >= entries_.size()) { err = "Eintrag ausserhalb"; return false; }
    const Entry& e = entries_[entry];
    if (off > e.length) off = e.length;
    if (len > e.length - off) len = e.length - off;
    out.resize((size_t)len);
    if (!len) return true;
    uint64_t start = e.offset + off, end = start + len;
    uint64_t b0 = start / blockSize_, b1 = (end - 1) / blockSize_;
    std::vector<uint8_t> cbuf, ubuf;
    for (uint64_t b = b0; b <= b1; b++) {
        if (b >= blocks_.size()) { err = "Block ausserhalb"; return false; }
        const Block& bl = blocks_[b];
        uint32_t rawSize = bl.csize;
        cbuf.resize(rawSize);
        // Lesen mit Offset im OVERLAPPED: kein gemeinsamer Dateizeiger, also threadsicher
        OVERLAPPED ov{};
        ov.Offset = (DWORD)(bl.offset & 0xFFFFFFFFu);
        ov.OffsetHigh = (DWORD)(bl.offset >> 32);
        DWORD got = 0;
        if (!ReadFile(fh_, cbuf.data(), rawSize, &got, &ov) || got < bl.csize) {
            err = "ucas-Lesefehler"; return false;
        }
        const uint8_t* src;
        if (bl.method == 0) src = cbuf.data();
        else {
            ubuf.resize(bl.usize);
            const std::string& m = bl.method < methods_.size() ? methods_[bl.method] : std::string("?");
            if (_stricmp(m.c_str(), "Oodle") != 0) { err = "Kompression " + m + " nicht unterstuetzt"; return false; }
            if (!OodleDecompress(cbuf.data(), bl.csize, ubuf.data(), bl.usize)) { err = "Oodle-Entpacken fehlgeschlagen"; return false; }
            src = ubuf.data();
        }
        uint64_t bStart = b * blockSize_;
        uint64_t s = std::max(start, bStart), t = std::min(end, bStart + bl.usize);
        if (t > s) memcpy(out.data() + (s - start), src + (s - bStart), (size_t)(t - s));
    }
    return true;
}

// ---------------------------------------------------------------- .pak (Fallen Order)
PakDatei::~PakDatei() { if (fh_) CloseHandle(fh_); }

static bool LiesAb(void* fh, uint64_t off, void* ziel, uint32_t n) {
    OVERLAPPED ov{};
    ov.Offset = (DWORD)(off & 0xFFFFFFFFu);
    ov.OffsetHigh = (DWORD)(off >> 32);
    DWORD got = 0;
    return ReadFile(fh, ziel, n, &got, &ov) && got == n;
}

bool PakDatei::Open(const std::wstring& pfad, std::string& err) {
    fh_ = CreateFileW(pfad.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (fh_ == INVALID_HANDLE_VALUE) { fh_ = nullptr; err = "pak nicht lesbar"; return false; }
    LARGE_INTEGER sz; GetFileSizeEx(fh_, &sz);
    if (sz.QuadPart < 64) { err = "pak zu kurz"; return false; }
    // Fuss (Version 7): Guid 16, bEncryptedIndex 1, Magic 4, Version 4, IndexOffset 8, IndexSize 8, Hash 20
    uint8_t fuss[61];
    if (!LiesAb(fh_, (uint64_t)sz.QuadPart - 61, fuss, 61)) { err = "pak-Fuss nicht lesbar"; return false; }
    uint32_t magic, ver; uint64_t ioff, isz;
    memcpy(&magic, fuss + 17, 4); memcpy(&ver, fuss + 21, 4); memcpy(&ioff, fuss + 25, 8); memcpy(&isz, fuss + 33, 8);
    if (magic != 0x5A6F12E1u) { err = "pak: falsche Kennung (nur Version 4-7)"; return false; }
    if (ver < 4 || ver > 7) { err = "pak: Version " + std::to_string(ver) + " nicht unterstuetzt"; return false; }
    if (fuss[16]) { err = "pak: Index verschluesselt"; return false; }
    if (isz == 0 || isz > 0x40000000ull || ioff + isz > (uint64_t)sz.QuadPart) { err = "pak: Index kaputt"; return false; }
    std::vector<uint8_t> d((size_t)isz);
    if (!LiesAb(fh_, ioff, d.data(), (uint32_t)isz)) { err = "pak: Index nicht lesbar"; return false; }
    Rd r(d.data(), d.size());
    std::string mount = r.fstr();
    if (mount.rfind("../../../", 0) == 0) mount = mount.substr(9);
    const int32_t n = r.i32();
    if (n < 0 || n > 10000000) { err = "pak: Eintragszahl kaputt"; return false; }
    eintraege_.reserve((size_t)n);
    for (int32_t i = 0; i < n && !r.bad; i++) {
        Eintrag e;
        e.pfad = mount + r.fstr();
        e.offset = r.get<uint64_t>(); e.size = r.get<uint64_t>(); e.usize = r.get<uint64_t>();
        e.methode = r.u32();
        r.o += 20;                                   // SHA1
        e.kopf = 8 + 8 + 8 + 4 + 20 + 1 + 4;
        if (e.methode != 0) {
            const int32_t nb = r.i32();
            if (nb < 0 || (size_t)nb * 16 > r.n - r.o) { r.bad = true; break; }
            e.ersterBlock = (uint32_t)bloecke_.size(); e.blockZahl = (uint32_t)nb;
            for (int32_t k = 0; k < nb; k++) { uint64_t a = r.get<uint64_t>(), z = r.get<uint64_t>(); bloecke_.push_back({ a, z }); }
            e.kopf += 4 + 16 * (uint32_t)nb;
        }
        const uint8_t verschl = r.get<uint8_t>();
        e.blockGroesse = r.u32();
        if (verschl) continue;                       // verschluesselte Eintraege kann niemand lesen
        eintraege_.push_back(std::move(e));
    }
    if (r.bad) { err = "pak: Index abgeschnitten"; return false; }
    size_t sl = pfad.find_last_of(L"\\/");
    name_ = pfad.substr(sl + 1);
    return true;
}

bool PakDatei::ReadRange(uint32_t ei, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err) {
    if (ei >= eintraege_.size()) { err = "Eintrag ausserhalb"; return false; }
    const Eintrag& e = eintraege_[ei];
    if (off > e.usize) off = e.usize;
    if (len > e.usize - off) len = e.usize - off;
    out.resize((size_t)len);
    if (!len) return true;
    if (e.methode == 0) {
        if (!LiesAb(fh_, e.offset + e.kopf + off, out.data(), (uint32_t)len)) { err = "pak-Lesefehler"; return false; }
        return true;
    }
    if (!(e.methode & 4)) { err = "pak: Kompression " + std::to_string(e.methode) + " nicht unterstuetzt"; return false; }
    if (e.blockGroesse == 0) { err = "pak: Blockgroesse 0"; return false; }
    const uint64_t start = off, end = off + len;
    const uint64_t b0 = start / e.blockGroesse, b1 = (end - 1) / e.blockGroesse;
    std::vector<uint8_t> cbuf, ubuf;
    for (uint64_t b = b0; b <= b1; b++) {
        if (b >= e.blockZahl) { err = "pak: Block ausserhalb"; return false; }
        const auto& bl = bloecke_[e.ersterBlock + b];
        if (bl.second < bl.first || bl.second - bl.first > 0x10000000ull) { err = "pak: Block kaputt"; return false; }
        const uint32_t csize = (uint32_t)(bl.second - bl.first);
        const uint64_t bStart = b * e.blockGroesse;
        const uint32_t usize = (uint32_t)std::min<uint64_t>(e.blockGroesse, e.usize - bStart);
        cbuf.resize(csize);
        if (!LiesAb(fh_, e.offset + bl.first, cbuf.data(), csize)) { err = "pak-Lesefehler"; return false; }
        ubuf.resize(usize);
        if (!OodleDecompress(cbuf.data(), csize, ubuf.data(), usize)) { err = "Oodle-Entpacken fehlgeschlagen"; return false; }
        const uint8_t* src = ubuf.data();
        const uint64_t s = std::max(start, bStart), t = std::min(end, bStart + usize);
        if (t > s) memcpy(out.data() + (s - start), src + (s - bStart), (size_t)(t - s));
    }
    return true;
}

// Ladereihenfolge: Patch-Paks (_<n>_P) ueberschreiben die Grundpaks, hoehere Nummer gewinnt.
static int PakRang(const std::wstring& name) {
    const size_t p = name.rfind(L"_P.pak");
    if (p == std::wstring::npos || p + 6 != name.size()) return 0;
    size_t u = name.rfind(L'_', p - 1);
    if (u == std::wstring::npos) return 1;
    return 1 + _wtoi(name.c_str() + u + 1);
}

bool Archive::OpenPaks(const std::wstring& paks, std::string& err) {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((paks + L"*.pak").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) { err = "Keine .utoc/.pak in " + Narrow(paks); return false; }
    std::vector<std::wstring> names;
    do names.push_back(fd.cFileName); while (FindNextFileW(f, &fd));
    FindClose(f);
    // hoechster Rang zuerst (erster Fund gewinnt)
    std::sort(names.begin(), names.end(), [](const std::wstring& a, const std::wstring& b) {
        const int ra = PakRang(a), rb = PakRang(b);
        return ra != rb ? ra > rb : _wcsicmp(a.c_str(), b.c_str()) < 0;
    });
    for (auto& n : names) {
        auto p = std::make_unique<PakDatei>();
        std::string e;
        if (!p->Open(paks + n, e)) { err += Narrow(n) + ": " + e + "\n"; continue; }
        paks_.push_back(std::move(p));
    }
    for (int pi = 0; pi < (int)paks_.size(); pi++) {
        const auto& ein = paks_[pi]->Eintraege();
        for (uint32_t i = 0; i < (uint32_t)ein.size(); i++) {
            std::string k = Lower(ein[i].pfad);
            if (byPath_.count(k)) continue;
            byPath_[k] = all_.size();
            all_.push_back({ ein[i].pfad, pi, i });
        }
    }
    if (paks_.empty()) return false;
    err.clear();
    return true;
}

bool Archive::ReadFile(const std::string& path, std::vector<uint8_t>& out, std::string& err, uint64_t off, uint64_t len) {
    int c; uint32_t e;
    if (!FindFile(path, c, e)) { err = "Datei nicht gefunden: " + path; return false; }
    if (IstPak()) return paks_[c]->ReadRange(e, off, len, out, err);
    if (off == 0 && len == ~0ull) return cont_[c]->Read(e, out, err);
    return cont_[c]->ReadRange(e, off, len, out, err);
}

// ---------------------------------------------------------------- Archive
bool Archive::Open(const std::wstring& gameDir, std::string& err) {
    gameDir_ = gameDir;
    if (!LoadOodle(gameDir, err)) return false;
    std::wstring paks = gameDir + L"\\SwGame\\Content\\Paks\\";
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((paks + L"*.utoc").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return OpenPaks(paks, err);   // Fallen Order
    std::vector<std::wstring> names;
    do names.push_back(fd.cFileName); while (FindNextFileW(f, &fd));
    FindClose(f);
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        auto c = std::make_unique<Container>();
        std::string e;
        if (!c->Open(paks + n, e)) { err += Narrow(n) + ": " + e + "\n"; continue; }
        cont_.push_back(std::move(c));
    }
    for (int ci = 0; ci < (int)cont_.size(); ci++)
        for (auto& fe : cont_[ci]->Files()) {
            std::string k = Lower(fe.first);
            if (byPath_.count(k)) continue;   // erster Fund gewinnt
            byPath_[k] = all_.size();
            all_.push_back({ fe.first, ci, fe.second });
        }
    return !cont_.empty();
}

bool Archive::FindFile(const std::string& path, int& cont, uint32_t& entry) const {
    auto it = byPath_.find(Lower(path));
    if (it == byPath_.end()) return false;
    cont = all_[it->second].cont; entry = all_[it->second].entry;
    return true;
}

bool Archive::HasChunk(const ChunkId& c) const {
    for (auto& ct : cont_) if (ct->Find(c) >= 0) return true;
    return false;
}

bool Archive::ReadChunk(const ChunkId& c, std::vector<uint8_t>& out, std::string& err) {
    for (auto& ct : cont_) {
        int e = ct->Find(c);
        if (e >= 0) return ct->Read((uint32_t)e, out, err);
    }
    err = "Chunk nicht gefunden";
    return false;
}

} // namespace js
