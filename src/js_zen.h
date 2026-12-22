// js_zen.h - Zen-Pakete (UE 4.26 IoStore): Namen, Exporte, Importe, Eigenschaften
#pragma once
#include "js_io.h"
#include <map>
#include <cstring>

namespace js {

uint64_t CityHash64(const void* data, size_t len);
// FPackageId aus "/Game/..." (klein, UTF-16 gehasht wie die Engine)
uint64_t PackageIdFromName(const std::string& pkgName);
// FPackageObjectIndex-Hash aus "/Game/A/B.C" (ohne Typbits)
uint64_t ObjectPathHash(const std::string& path);

// Spielpfad "SwGame/Content/X.uasset" -> Paketname "/Game/X"
std::string FileToPackageName(const std::string& file);

struct Export {
    std::string name;
    uint64_t outer = ~0ull, cls = ~0ull, super = ~0ull, tmpl = ~0ull, globalImport = ~0ull;   // Zen (Survivor)
    int32_t lOuter = 0, lClass = 0, lSuper = 0, lTmpl = 0;   // FPackageIndex (Fallen Order)
    int tmplImport = -1;            // Importnummer der Vorlage (beide Spiele), -1 = keine
    uint64_t serialSize = 0;
    uint64_t dataOffset = 0;        // im Paketpuffer
    std::string className;          // "SkeletalMesh" usw.
    uint32_t flags = 0;
};

// Import eines klassischen Pakets (Fallen Order)
struct LImport {
    std::string classPackage, className, objectName;
    int32_t outer = 0;
};

struct Package {
    std::string name;               // /Game/...
    std::string file;               // SwGame/Content/...uasset
    uint64_t id = 0;
    uint32_t flags = 0;
    bool legacy = false;            // klassisches Paket (.uasset + .uexp, UE 4.21)
    uint64_t bulkStart = 0;         // FPackageFileSummary::BulkDataStartOffset (legacy)
    std::vector<std::string> names;
    std::vector<uint64_t> imports;  // Zen
    std::vector<LImport> limports;  // legacy
    std::vector<Export> exports;
    std::vector<uint8_t> data;      // legacy: .uasset und .uexp hintereinander
    std::string Name(int32_t idx, int32_t num) const;
    int FindExport(const std::string& cls) const;   // erster Export dieser Klasse
    size_t ImportCount() const { return legacy ? limports.size() : imports.size(); }
};

// Leser fuer serialisierte Daten mit FName-Aufloesung ueber das Paket
struct Reader {
    const uint8_t* p; size_t n; size_t o = 0; bool bad = false;
    const Package* pkg = nullptr;
    Reader(const uint8_t* d, size_t s, const Package* k = nullptr) : p(d), n(s), pkg(k) {}
    template<class T> T get() { T v{}; if (o + sizeof(T) > n) { bad = true; o = n; return v; } memcpy(&v, p + o, sizeof(T)); o += sizeof(T); return v; }
    uint8_t u8() { return get<uint8_t>(); }
    uint16_t u16() { return get<uint16_t>(); }
    uint32_t u32() { return get<uint32_t>(); }
    int32_t i32() { return get<int32_t>(); }
    int64_t i64() { return get<int64_t>(); }
    float f32() { return get<float>(); }
    bool b32() { return u32() != 0; }
    void skip(size_t k) { if (o + k > n) { bad = true; o = n; } else o += k; }
    std::string fname() { int32_t i = i32(); int32_t m = i32(); return pkg ? pkg->Name(i, m) : std::string(); }
    std::string fstr();
    bool ok(size_t need) { if (o + need > n) { bad = true; return false; } return true; }
};

// --- Eigenschaften (getaggt) als Baum, fuer Dump und gezieltes Auslesen ---
struct Prop {
    std::string name, type, structName, inner;
    int32_t arrayIndex = 0;
    // Werte
    double num = 0;              // Int/Float/Bool/Byte-Zahl
    std::string str;             // Name/Str/Enum/Objektpfad
    int32_t obj = 0;             // FPackageIndex bei ObjectProperty
    std::vector<Prop> kids;      // Struct-Felder oder Array-Elemente
    std::vector<double> vec;     // Vector/Rotator/Quat/... Komponenten
    size_t valOffset = 0, valSize = 0;
    const Prop* Get(const std::string& n) const { for (auto& k : kids) if (k.name == n) return &k; return nullptr; }
};
bool ReadProps(Reader& r, std::vector<Prop>& out, int depth = 0);
const Prop* FindProp(const std::vector<Prop>& ps, const std::string& n);
void DumpProps(const std::vector<Prop>& ps, std::string& out, int ind = 0);

// Welches Spiel ein Ordner ist: 1 = Jedi: Fallen Order (.pak), 2 = Jedi: Survivor (IoStore), 0 = keins
int SpielImOrdner(const std::wstring& gameDir);

class Game {
public:
    bool Open(const std::wstring& gameDir, std::string& err);
    Archive& Ar() { return ar_; }
    int Spiel() const { return spiel_; }           // 1 = Fallen Order, 2 = Survivor
    bool Alt() const { return spiel_ == 1; }       // UE 4.21-Formate
    bool LoadPackage(const std::string& fileOrName, Package& pk, std::string& err);
    bool LoadPackageById(uint64_t id, Package& pk, std::string& err);
    std::string ScriptObjectName(uint64_t idx) const;  // "Engine.SkeletalMesh" bzw. leer
    // Import eines Pakets aufloesen -> Paketname + Exportnummer
    bool ResolveImport(const Package& pk, int importIdx, std::string& pkgName, std::string& objName, std::string& className, bool laden = true);
    // FPackageIndex (neg = Import, pos = Export+1) als lesbarer Pfad
    std::string IndexToPath(const Package& pk, int32_t idx, bool laden = true);
    std::string FileOfPackageId(uint64_t id) const { auto it = idToFile_.find(id); return it == idToFile_.end() ? std::string() : it->second; }
    bool ReadBulk(uint64_t pkgId, uint8_t chunkType, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err);
    // Bulkdaten eines Pakets nach den Flags des FByteBulkData-Kopfs (0x100 eigene Datei, 0x800 optional)
    bool ReadBulk(const Package& pk, uint32_t flags, uint64_t off, uint64_t len, std::vector<uint8_t>& out, std::string& err);
    // Paketname ("/Game/...") einer .uasset mit diesem Namen (ohne Endung, klein). Gibt es mehrere,
    // gewinnt die mit dem laengsten gemeinsamen Pfadanfang zu naheBei. Leer = keine. Threadsicher.
    std::string PaketNachName(const std::string& nameKlein, const std::string& naheBei);

private:
    bool LoadLegacyPackage(const std::string& file, Package& pk, std::string& err);
    bool ResolveLegacyImport(const Package& pk, int importIdx, std::string& pkgName, std::string& objName, std::string& className) const;
    int spiel_ = 2;
    std::mutex blattMutex_;
    std::unordered_multimap<std::string, std::string> blatt_;   // Name klein -> Datei (fuer PaketNachName)
    Archive ar_;
    std::vector<std::string> gnames_;
    struct ScriptObj { std::string name; uint64_t outer; };
    std::unordered_map<uint64_t, ScriptObj> script_;
    std::unordered_map<uint64_t, std::string> idToFile_;
    // je Paket: GlobalImportIndex der Exporte (Cache)
    std::unordered_map<uint64_t, std::vector<std::pair<uint64_t, std::pair<std::string, std::string>>>> expCache_;
};

} // namespace js
