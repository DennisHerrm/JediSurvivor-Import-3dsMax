// js_io.h - Jedi Survivor: IoStore-Container (.utoc/.ucas, UE 4.26, Version 2)
//           Jedi Fallen Order: klassische .pak (UE 4.21, Version 7)
// Oodle kommt aus dem Spielordner (oo2core_*_win64.dll), wird nicht mitgeliefert.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <mutex>

namespace js {

// EIoChunkType in 4.26
enum ChunkType : uint8_t {
    CT_Invalid = 0, CT_InstallManifest = 1, CT_ExportBundleData = 2, CT_BulkData = 3,
    CT_OptionalBulkData = 4, CT_MemoryMappedBulkData = 5, CT_LoaderGlobalMeta = 6,
    CT_LoaderInitialLoadMeta = 7, CT_LoaderGlobalNames = 8, CT_LoaderGlobalNameHashes = 9,
    CT_ContainerHeader = 10
};

struct ChunkId {
    uint64_t id = 0;
    uint16_t index = 0;
    uint8_t  type = 0;
    bool operator==(const ChunkId& o) const { return id == o.id && index == o.index && type == o.type; }
};
struct ChunkIdHash { size_t operator()(const ChunkId& c) const { return std::hash<uint64_t>()(c.id * 31 + c.index * 7 + c.type); } };

bool LoadOodle(const std::wstring& gameDir, std::string& err);
bool OodleDecompress(const uint8_t* src, size_t srcLen, uint8_t* dst, size_t dstLen);

class Container {
public:
    bool Open(const std::wstring& utocPath, std::string& err);
    const std::wstring& Name() const { return name_; }

    struct Entry { ChunkId cid; uint64_t offset; uint64_t length; };
    const std::vector<Entry>& Entries() const { return entries_; }
    // Datei-Pfade aus dem Directory-Index: Pfad -> Eintragsnummer
    const std::vector<std::pair<std::string, uint32_t>>& Files() const { return files_; }

    int Find(const ChunkId& c) const { auto it = byId_.find(c); return it == byId_.end() ? -1 : (int)it->second; }
    bool Read(uint32_t entry, std::vector<uint8_t>& out, std::string& err);
    // nur einen Ausschnitt lesen (offset/len relativ zum Chunk)
    bool ReadRange(uint32_t entry, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err);

private:
    struct Block { uint64_t offset; uint32_t csize; uint32_t usize; uint8_t method; };
    std::wstring name_, ucasPath_;
    uint32_t blockSize_ = 0;
    std::vector<Entry> entries_;
    std::vector<Block> blocks_;
    std::vector<std::string> methods_;
    std::vector<std::pair<std::string, uint32_t>> files_;
    std::unordered_map<ChunkId, uint32_t, ChunkIdHash> byId_;
    std::mutex mtx_;
    void* fh_ = nullptr;
};

// Klassische .pak (Fallen Order, UE 4.21): Version 7, Index unverschluesselt,
// Kompression "Custom" (Flag 4) = Oodle. Blockgrenzen relativ zum Eintrag.
class PakDatei {
public:
    ~PakDatei();
    bool Open(const std::wstring& pfad, std::string& err);
    const std::wstring& Name() const { return name_; }
    struct Eintrag {
        std::string pfad;                 // "SwGame/Content/...uasset" (Mountpunkt ohne "../../../")
        uint64_t offset = 0, size = 0, usize = 0;
        uint32_t methode = 0, blockGroesse = 0;
        uint32_t ersterBlock = 0, blockZahl = 0;
        uint32_t kopf = 0;                // Groesse des Eintragskopfs vor den Daten (unkomprimiert)
    };
    const std::vector<Eintrag>& Eintraege() const { return eintraege_; }
    bool ReadRange(uint32_t e, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err);

private:
    std::wstring name_;
    std::vector<Eintrag> eintraege_;
    std::vector<std::pair<uint64_t, uint64_t>> bloecke_;   // Start/Ende relativ zum Eintrag
    void* fh_ = nullptr;
};

// Alle Container eines Spiels (Survivor: IoStore, Fallen Order: .pak)
class Archive {
public:
    bool Open(const std::wstring& gameDir, std::string& err);
    std::wstring GameDir() const { return gameDir_; }
    std::vector<std::unique_ptr<Container>>& Containers() { return cont_; }
    std::vector<std::unique_ptr<PakDatei>>& Paks() { return paks_; }
    bool IstPak() const { return !paks_.empty(); }
    size_t ContainerZahl() const { return IstPak() ? paks_.size() : cont_.size(); }

    // Pfad wie "SwGame/Content/Characters/.../Foo.uasset" (ohne fuehrendes "../../../")
    bool FindFile(const std::string& path, int& cont, uint32_t& entry) const;
    bool ReadChunk(const ChunkId& c, std::vector<uint8_t>& out, std::string& err);
    bool HasChunk(const ChunkId& c) const;
    // Datei ganz oder einen Ausschnitt lesen (beide Containerarten)
    bool ReadFile(const std::string& path, std::vector<uint8_t>& out, std::string& err,
                  uint64_t off = 0, uint64_t len = ~0ull);
    // alle Paketpfade (.uasset/.umap) mit Container
    struct FileRef { std::string path; int cont; uint32_t entry; };
    const std::vector<FileRef>& AllFiles() const { return all_; }

private:
    bool OpenPaks(const std::wstring& paks, std::string& err);
    std::wstring gameDir_;
    std::vector<std::unique_ptr<Container>> cont_;
    std::vector<std::unique_ptr<PakDatei>> paks_;
    std::vector<FileRef> all_;
    std::unordered_map<std::string, size_t> byPath_;   // kleingeschrieben
};

std::string Lower(std::string s);
std::string Narrow(const std::wstring& w);
std::wstring Widen(const std::string& s);

} // namespace js
