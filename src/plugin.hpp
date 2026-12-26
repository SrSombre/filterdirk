#pragma once
#include <rack.hpp>

using namespace rack;

// How the source is laid out: every module is a header (ModuleName.hpp) with its
// knobs, jacks, state and audio, and a .cpp with its panel. Everything shared is
// in namespace fd; the README has the map.
extern Plugin* pluginInstance;

extern Model* modelFilterdirk;
extern Model* modelFilterdirkBands;
extern Model* modelFilterdirkSeq;
extern Model* modelFilterdirkPan;
extern Model* modelFilterdirkMod;
extern Model* modelFilterdirkIO;
extern Model* modelWeft;
