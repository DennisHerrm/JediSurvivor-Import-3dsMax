// js_acl12.h - ACL 1.2 (Clip-Version 4) dekodieren - Jedi: Fallen Order
//
// Fallen Order hat 2019 mit dem ACL-Plugin auf ACL 1.2 gespeichert, Survivor mit ACL 1.3
// (Version 5). Die Formate unterscheiden sich im Segmentkopf; ACL 1.3 lehnt Version 4 ab.
// ACL 1.2.1 liegt deshalb unter vendor/acl12 und wird nur in js_acl12.cpp uebersetzt
// (eigener Namensraum acl12, eigene Bibliothek ohne die 1.3-Header).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace js {

struct Acl12Clip {
    uint32_t knochen = 0, bilder = 0;
    float rate = 30.f;
    bool hatSkalierung = false;
    // je Bild, je Knochen: rot 4 (x y z w), pos 3, scl 3
    std::vector<float> rot, pos, scl;
};

// Liefert die Kopfdaten der Version (0 = kein ACL-Clip)
uint16_t Acl12Version(const void* daten, size_t groesse);
// daten muss 16-Byte-ausgerichtet sein
bool Acl12Dekodiere(const void* daten, size_t groesse, Acl12Clip& aus, std::string& err);

} // namespace js
