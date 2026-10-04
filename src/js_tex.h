// js_tex.h - Materialien und Texturen (UE 4.26): MaterialInstanceConstant -> Texture2D -> PNG
#pragma once
#include "js_zen.h"

namespace js {

struct TexturSatz {
    std::wstring farbe, normal;   // PNG-Dateien im Cache (leer = keine)
    bool alpha = false;           // Material maskiert/durchsichtig
};

// matPfad "/Game/.../M_x". prot: Protokollzeilen.
bool LoeseMaterial(Game& g, const std::string& matPfad, const std::wstring& cacheOrdner, TexturSatz& ts,
                   std::vector<std::string>* prot = nullptr);

// Texture2D als PNG schreiben (groesste Mip-Stufe bis maxGroesse). Liefert den Pfad.
std::wstring TexturAlsPng(Game& g, const std::string& texPfad, const std::wstring& cacheOrdner, bool normal,
                          int maxGroesse, std::string& err);

// PNG schreiben (kanaele 3 oder 4), Ordner werden angelegt
bool SchreibePng(const std::wstring& datei, const uint8_t* px, int w, int h, int kanaele);

// Rohdekodierung (fuer Tests): RGBA8, oberste brauchbare Mip
bool LiesTextur(Game& g, const std::string& texPfad, int maxGroesse, std::vector<uint8_t>& rgba, int& w, int& h,
                std::string& format, std::string& err);

} // namespace js
