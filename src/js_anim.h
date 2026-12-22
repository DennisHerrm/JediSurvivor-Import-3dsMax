// js_anim.h - AnimSequence aus Jedi Survivor (UE 4.26 + ACL-Plugin 1.x, ACL 1.3)
// Werte sind lokale Knochentransformationen in UE-Koordinaten.
#pragma once
#include "js_mesh.h"

namespace js {

struct AnimTrack {
    std::string bone;        // Knochenname aus dem Skelett
    int skelIndex = -1;      // Index im Skelett
    bool wurzel = false;     // Wurzel im Skelett des Clips (z. B. spineC beim Gesichtsskelett)
    std::vector<float> rot;  // 4 je Frame (x y z w)
    std::vector<float> pos;  // 3 je Frame
    std::vector<float> scl;  // 3 je Frame
    uint8_t retarget = RT_Animation;   // von MerkeRetarget (js_misch.h) gesetzt
    Bone bezug;                        // dazu die Ruhelage im Skelett des Clips
};

struct AnimClip {
    std::string name, packageName, skeletonPath;
    int numFrames = 0;
    float rate = 30.f;
    float length = 0.f;
    bool rootMotion = false;
    std::string additive;    // leer = nicht additiv, sonst AAT_*
    int bezugArt = 0;        // Bezugspose additiver Clips: 1 = Grundpose, 2 = Clip gestreckt, 3 = ein Bild daraus
    std::string bezugClip;   // RefPoseSeq (nur aus ReadAnimSequence)
    int bezugBild = 0;       // RefFrameIndex
    int bilderAsset = 0;     // NumFrames laut Asset (numFrames ist nach dem Lesen die dekodierte Bildzahl)
    std::string aufgeloest;  // von LoeseAdditiv gesetzt: Name der Bezugspose
    std::vector<AnimTrack> tracks;
};

// skel: Skelett zur Namensaufloesung (sonst wird skeletonPath geladen)
bool ReadAnimSequence(Game& g, const std::string& file, AnimClip& a, std::string& err,
                      const RefSkeleton* skel = nullptr, std::string* trace = nullptr);
// Nur Kopfdaten (Skelett, Frames) - schnell, fuer Listen
bool ReadAnimInfo(Game& g, const Package& pk, int exportIndex, AnimClip& a, bool laden = true);

} // namespace js
