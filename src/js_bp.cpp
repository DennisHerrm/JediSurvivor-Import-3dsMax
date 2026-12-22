// js_bp.cpp - Figuren-Blueprints aufloesen
#include "js_bp.h"
#include <map>
#include <set>
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace js {

void RotatorZuQuat(const double pyr[3], float q[4]) {
    // Wie FRotator::Quaternion: Pitch um Y, Yaw um Z, Roll um X
    const double d = 3.14159265358979323846 / 360.0;
    const double sp = std::sin(pyr[0] * d), cp = std::cos(pyr[0] * d);
    const double sy = std::sin(pyr[1] * d), cy = std::cos(pyr[1] * d);
    const double sr = std::sin(pyr[2] * d), cr = std::cos(pyr[2] * d);
    q[0] = (float)(cr * sp * sy - sr * cp * cy);
    q[1] = (float)(-cr * sp * cy - sr * cp * sy);
    q[2] = (float)(cr * cp * sy - sr * sp * cy);
    q[3] = (float)(cr * cp * cy + sr * sp * sy);
}

namespace {

std::string OhneObjekt(const std::string& p) {
    size_t d = p.find('.');
    std::string s = d == std::string::npos ? p : p.substr(0, d);
    size_t c = s.find(':');
    return c == std::string::npos ? s : s.substr(0, c);
}

bool IstMeshKomponente(const std::string& cls) {
    return cls == "SkeletalMeshComponent" || cls == "RsActorSkeletalMeshComponent" || cls == "PoseableMeshComponent";
}

std::string OhneGen(std::string name) {
    const std::string gv = "_GEN_VARIABLE";
    if (name.size() > gv.size() && name.compare(name.size() - gv.size(), gv.size(), gv) == 0) name = name.substr(0, name.size() - gv.size());
    return name;
}

struct Komponente {
    std::string mesh;
    std::vector<std::string> mats;
    bool hatMesh = false, versteckt = false, hatVersteckt = false, haupt = false;
    std::string socket, eltern;        // aus SCS_Node bzw. AttachSocketName
    bool hatRel = false;
    float relRot[4] = { 0, 0, 0, 1 }, relPos[3] = { 0, 0, 0 }, relScale[3] = { 1, 1, 1 };
};

// Ein Paket der Kette lesen: Komponenten nach Name, Customizations, Eltern-Blueprint
void LiesStufe(Game& g, const Package& pk, std::map<std::string, Komponente>& komp, std::vector<std::string>& custom,
               bool& customGesetzt, std::string& eltern, bool laden) {
    // SCS-Knoten: Vorlage (Exportnummer) -> Socket und Eltern-Komponente
    struct Scs { std::string socket, eltern, name; };
    std::map<size_t, Scs> scs;
    for (size_t i = 0; i < pk.exports.size(); i++) {
        const Export& ex = pk.exports[i];
        if (ex.className != "SCS_Node") continue;
        Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
        std::vector<Prop> ps;
        if (!ReadProps(r, ps)) continue;
        const Prop* t = FindProp(ps, "ComponentTemplate");
        if (!t || t->obj <= 0) continue;
        Scs s;
        if (const Prop* p = FindProp(ps, "AttachToName")) if (p->str != "None") s.socket = p->str;
        if (const Prop* p = FindProp(ps, "ParentComponentOrVariableName")) if (p->str != "None") s.eltern = p->str;
        if (const Prop* p = FindProp(ps, "InternalVariableName")) s.name = p->str;
        scs[(size_t)t->obj - 1] = s;
    }
    for (size_t i = 0; i < pk.exports.size(); i++) {
        const Export& ex = pk.exports[i];
        // Eltern: Vorlage des CDO "Default__X_C" ist das CDO des Eltern-Blueprints
        if (ex.name.rfind("Default__", 0) == 0 && eltern.empty() && ex.tmplImport >= 0) {
            std::string pn, on, cn;
            if (g.ResolveImport(pk, ex.tmplImport, pn, on, cn, laden) && pn.rfind("/Game/", 0) == 0) eltern = pn;
        }
        if (!IstMeshKomponente(ex.className)) continue;
        Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
        std::vector<Prop> ps;
        if (!ReadProps(r, ps)) continue;
        // Name ohne _GEN_VARIABLE: Kind und Eltern sprechen ueber denselben Namen
        const std::string name = OhneGen(ex.name);
        Komponente& k = komp[name];
        if (ex.className == "RsActorSkeletalMeshComponent" || name == "CharacterMesh0") k.haupt = true;
        if (const Prop* p = FindProp(ps, "SkeletalMesh")) {
            k.mesh = p->obj ? OhneObjekt(g.IndexToPath(pk, p->obj, laden)) : std::string();
            k.hatMesh = true;
        }
        if (const Prop* p = FindProp(ps, "bHiddenInGame")) { k.versteckt = p->num != 0; k.hatVersteckt = true; }
        if (const Prop* p = FindProp(ps, "bVisible")) if (p->num == 0) { k.versteckt = true; k.hatVersteckt = true; }
        if (const Prop* p = FindProp(ps, "AttachSocketName")) if (!p->str.empty() && p->str != "None") k.socket = p->str;
        auto it = scs.find(i);
        if (it != scs.end()) {
            if (!it->second.socket.empty()) k.socket = it->second.socket;
            if (!it->second.eltern.empty()) k.eltern = it->second.eltern;
        }
        if (const Prop* p = FindProp(ps, "RelativeLocation")) if (p->vec.size() >= 3) { for (int c = 0; c < 3; c++) k.relPos[c] = (float)p->vec[c]; k.hatRel = true; }
        if (const Prop* p = FindProp(ps, "RelativeRotation")) if (p->vec.size() >= 3) { RotatorZuQuat(p->vec.data(), k.relRot); k.hatRel = true; }
        if (const Prop* p = FindProp(ps, "RelativeScale3D")) if (p->vec.size() >= 3) { for (int c = 0; c < 3; c++) k.relScale[c] = (float)p->vec[c]; k.hatRel = true; }
        if (const Prop* p = FindProp(ps, "OverrideMaterials")) {
            k.mats.clear();
            for (const Prop& m : p->kids) k.mats.push_back(m.obj ? OhneObjekt(g.IndexToPath(pk, m.obj, laden)) : std::string());
        }
        if (const Prop* p = FindProp(ps, "DefaultCustomizationsAssets")) {
            if (!customGesetzt) {
                for (const Prop& c : p->kids) if (c.obj) custom.push_back(OhneObjekt(g.IndexToPath(pk, c.obj, laden)));
                customGesetzt = true;
            }
        }
    }
}

bool Unerwuenscht(const std::string& name, const std::string& mesh) {
    const std::string n = Lower(name), m = Lower(mesh);
    if (n.rfind("node_", 0) == 0) return true;                       // zur Laufzeit angehaengt (Fernglas ...)
    if (n.find("ikrig") != std::string::npos || n.find("camera") != std::string::npos) return true;
    // Fallen Order: Cals Kletterkrallen (BP_Hero "climbingClaws") zeigt das Spiel nur beim Klettern
    // (SetClimbingClawsVisible), die Komponente selbst ist nicht als versteckt markiert.
    if (n.find("climbingclaws") != std::string::npos) return true;
    if (m.find("/camera/") != std::string::npos || m.find("cam_rig") != std::string::npos) return true;
    return false;
}

} // namespace

bool LiesCustomization(Game& g, const std::string& da, FigurTeil& t, bool laden, std::vector<std::string>* slots, std::vector<std::string>* altTags) {
    Package pk;
    std::string e;
    if (!g.LoadPackage(da, pk, e) || pk.exports.empty()) return false;
    const Export& ex = pk.exports[0];
    if (ex.className != "RsCustomizationPiece") return false;
    Reader r(pk.data.data() + ex.dataOffset, (size_t)ex.serialSize, &pk);
    std::vector<Prop> ps;
    if (!ReadProps(r, ps)) return false;
    const Prop* rig = FindProp(ps, "CustomizationRig");
    if (!rig || rig->str.empty()) return false;
    t = FigurTeil();
    t.mesh = OhneObjekt(rig->str);
    t.quelle = pk.name;
    if (const Prop* sl = FindProp(ps, "Slots"))
        for (const Prop& k : sl->kids) {
            // "ECustomizationSlot::EHeadSlot" -> "Head"
            std::string s = k.str;
            const size_t c = s.find("::E");
            if (c != std::string::npos) s = s.substr(c + 3);
            if (s.size() > 4 && s.compare(s.size() - 4, 4, "Slot") == 0) s = s.substr(0, s.size() - 4);
            if (t.slot.empty()) t.slot = s;
            if (slots) slots->push_back(s);
        }
    if (altTags)
        if (const Prop* at = FindProp(ps, "AltMeshTags"))
            for (const Prop& k : at->kids)
                if (const Prop* n = k.Get("TagName")) altTags->push_back(n->str);
    // Erste Farbvariante: OverrideMaterials (Struct mit Slotnummer/-name und Material)
    if (const Prop* sw = FindProp(ps, "MaterialsSwatches"))
        if (!sw->kids.empty())
            if (const Prop* om = sw->kids[0].Get("OverrideMaterials"))
                for (const Prop& o : om->kids) {
                    const Prop* m = o.Get("Material");
                    const Prop* idx = o.Get("MaterialIndex");
                    if (!m) for (const Prop& f : o.kids) if (f.type == "ObjectProperty" || f.type == "SoftObjectProperty") { m = &f; break; }
                    std::string mp = m ? (m->type == "SoftObjectProperty" ? OhneObjekt(m->str) : (m->obj ? OhneObjekt(g.IndexToPath(pk, m->obj, laden)) : "")) : "";
                    size_t slot = idx ? (size_t)idx->num : t.materialien.size();
                    if (slot < 64) { if (t.materialien.size() <= slot) t.materialien.resize(slot + 1); t.materialien[slot] = mp; }
                }
    return !t.mesh.empty() && t.mesh[0] == '/';
}

bool LoeseBlueprint(Game& g, const std::string& bp, std::vector<FigurTeil>& teile, std::string* log, bool laden) {
    teile.clear();
    // Kette Kind -> Eltern laden
    std::string pfad = bp;
    std::set<std::string> gesehen;
    std::vector<std::map<std::string, Komponente>> kompJe;
    std::vector<std::string> custom;
    bool customGesetzt = false;
    for (int t = 0; t < 8 && !pfad.empty() && !gesehen.count(Lower(pfad)); t++) {
        gesehen.insert(Lower(pfad));
        Package pk;
        std::string e;
        if (!g.LoadPackage(pfad, pk, e)) { if (log) *log += "Blueprint " + pfad + ": " + e + "\n"; break; }
        std::map<std::string, Komponente> komp;
        std::string eltern;
        LiesStufe(g, pk, komp, custom, customGesetzt, eltern, laden);
        if (log) *log += "Stufe " + pk.name + ": " + std::to_string(komp.size()) + " Mesh-Komponenten" + (eltern.empty() ? "" : ", Eltern " + eltern) + "\n";
        kompJe.push_back(std::move(komp));
        pfad = eltern;
    }
    if (kompJe.empty()) return false;
    // Von der Wurzel zum Kind zusammenfuehren: was das Kind setzt, gilt
    std::map<std::string, Komponente> alle;
    for (auto it = kompJe.rbegin(); it != kompJe.rend(); ++it)
        for (auto& kv : *it) {
            Komponente& z = alle[kv.first];
            const Komponente& q = kv.second;
            if (q.hatMesh) { z.mesh = q.mesh; z.hatMesh = true; }
            if (q.hatVersteckt) { z.versteckt = q.versteckt; z.hatVersteckt = true; }
            if (!q.socket.empty()) z.socket = q.socket;
            if (!q.eltern.empty()) z.eltern = q.eltern;
            if (q.haupt) z.haupt = true;
            if (q.hatRel) { memcpy(z.relRot, q.relRot, sizeof z.relRot); memcpy(z.relPos, q.relPos, sizeof z.relPos); memcpy(z.relScale, q.relScale, sizeof z.relScale); z.hatRel = true; }
            if (!q.mats.empty()) z.mats = q.mats;
        }
    std::string hauptName;
    for (auto& kv : alle) if (kv.second.haupt) { hauptName = kv.first; break; }
    std::set<std::string> drin;
    auto dazu = [&](const std::string& mesh, const std::vector<std::string>& mats, const std::string& quelle, const Komponente* k) {
        if (mesh.empty() || mesh[0] != '/' || drin.count(Lower(mesh))) return;
        drin.insert(Lower(mesh));
        FigurTeil t{ mesh, mats, quelle };
        if (k != nullptr && !k->socket.empty()) {
            t.socket = k->socket;
            memcpy(t.relRot, k->relRot, sizeof t.relRot);
            memcpy(t.relPos, k->relPos, sizeof t.relPos);
            memcpy(t.relScale, k->relScale, sizeof t.relScale);
        }
        teile.push_back(t);
    };
    // 1. Hauptmesh
    for (auto& kv : alle)
        if (kv.second.haupt && !kv.second.versteckt && !Unerwuenscht(kv.first, kv.second.mesh)) dazu(kv.second.mesh, kv.second.mats, kv.first, nullptr);
    // 2. Customizations (Haare, Kopf, Kleidung). Ein Teil im Kopf-Slot ersetzt die face-Komponente.
    bool kopfSlot = false;
    for (const std::string& da : custom) {
        FigurTeil t;
        if (!LiesCustomization(g, da, t, laden)) { if (log) *log += "Customization " + da + ": nicht lesbar\n"; continue; }
        if (t.slot == "Head") kopfSlot = true;
        const size_t vorher = teile.size();
        dazu(t.mesh, t.materialien, t.quelle, nullptr);
        if (teile.size() > vorher) teile.back().slot = t.slot;
    }
    // 3. Weitere sichtbare Komponenten: per Leader-Pose (ohne Socket) oder am Socket des Hauptmeshes
    for (auto& kv : alle) {
        const Komponente& k = kv.second;
        if (k.haupt || k.versteckt || Unerwuenscht(kv.first, k.mesh)) continue;
        const bool gesicht = Lower(kv.first).find("face") != std::string::npos;
        if (kopfSlot && gesicht) continue;
        if (!k.socket.empty() && !k.eltern.empty() && k.eltern != hauptName) continue;   // haengt an etwas anderem
        const size_t vorher = teile.size();
        dazu(k.mesh, k.mats, kv.first, &k);
        if (gesicht && teile.size() > vorher) teile.back().slot = "Head";
    }
    if (log) for (auto& t : teile) *log += "Teil " + t.mesh + "  (" + t.quelle + (t.socket.empty() ? "" : ", Socket " + t.socket) + ")\n";
    return !teile.empty();
}

} // namespace js
