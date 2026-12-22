// js_misch.h - additive Clips und Posenmischung wie im Spiel (beide Spiele)
#pragma once
#include "js_anim.h"

namespace js {

// Ein additiver Clip enthaelt nur die Differenz zu einer Bezugspose (RefPoseType/RefPoseSeq). Hier wird
// er auf genau diese Bezugspose gelegt - heraus kommt die Animation, wie sie der Animator gebaut hat.
// Danach ist a.additive leer und a.aufgeloest nennt die Bezugspose. Nicht additive Clips bleiben gleich.
//   AAT_LocalSpaceBase:          Drehung = Delta * Basis je Knochen im Elternraum
//   AAT_RotationOffsetMeshSpace: Drehung = Delta * Basis im Koerperraum, danach zurueck in den Elternraum
//   Verschiebung addiert, Skalierung * (1 + Delta)
bool LoeseAdditiv(Game& g, AnimClip& a, const RefSkeleton& sk, std::string& err);

// "basis|..._ADD": Schwerthaltung ueber einen Laufzyklus. Fuer Cals Schwert-/Doppelschwert-/Blasterschwert-
// Haltungen mischt sie wie AB_Hero: Definition DA_Hero_LB_<Haltung> mit Knochenmasken aus den Spieldaten
// (Schicht "Torso" = additive Pose, Schicht "Arms" = fertige Pose), danach die Griffhaltung der Finger.
// Andere additive Clips liegen mit vollem Gewicht auf dem ganzen Koerper.
bool MischeUeberlagerung(Game& g, AnimClip& basis, const std::string& addPfad, const RefSkeleton& sk, std::string& err);

// Retarget-Art und Skelett-Ruhelage an die Spuren schreiben: einige Skelette (Sturmtruppen in Fallen Order,
// auch fuer Malicos und Klontruppen) nehmen die Knochenlaengen von der Figur statt aus dem Clip.
void MerkeRetarget(AnimClip& a, const RefSkeleton& sk);

} // namespace js
