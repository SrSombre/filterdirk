// Observation points for the self-test build (make SELFTEST=1, see test/).
// In a normal build both expand to nothing and no test code is compiled in.
#pragma once
#ifdef FD_SELFTEST
#include <rack.hpp>
struct Filterdirk;
void fdSelfTestAudio(Filterdirk& core);                     // once per sample, on the audio thread
void fdSelfTestPanel(rack::app::ModuleWidget* corePanel);   // once per frame, on the UI thread
struct Weft;
void fdSelfTestWeft(Weft& weft);                            // once per sample, after its outputs are written
#define FD_SELFTEST_AUDIO(core) fdSelfTestAudio(core)
#define FD_SELFTEST_PANEL(panel) fdSelfTestPanel(panel)
#define FD_SELFTEST_WEFT(weft) fdSelfTestWeft(weft)
#else
#define FD_SELFTEST_AUDIO(core)
#define FD_SELFTEST_PANEL(panel)
#define FD_SELFTEST_WEFT(weft)
#endif
