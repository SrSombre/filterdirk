// Where things sit on a panel, in millimetres. Shared by every module so a
// tower lines up. tools/build_panels.py reads the values it needs from this
// file to draw the panel backgrounds, so the two cannot drift apart.
#pragma once
#include "dsp/FilterBankEngine.hpp"

namespace fd {
namespace layout {

static const float PANEL_WIDTH = 172.72f;   // 34 HP, every module
static const float PANEL_HEIGHT = 128.5f;
static const float EDGE_INSET = 1.6f;   // text that starts at a panel's edge

// ── header and footer ─────────────────────────────────────────────────────────
static const float HEADER_Y = 6.2f;           // module name, what it is, link light
static const float HEADER_INSET = 8.f;        // the name and the description start this far in
static const float BRAND_Y = 126.2f;          // dirk.works, centred
static const float LINK_LIGHT_INSET = 4.3f;   // from the right edge

// ── the bottom row: inputs left, the output plate right ───────────────────────
static const float JACK_Y = 119.f;
static const float JACK_LABEL_Y = 111.5f;

// ── satellites ────────────────────────────────────────────────────────────────
// Sixteen band columns across the full width.
inline float bandX(int band) { return (band + 0.5f) * PANEL_WIDTH / NUM_BANDS; }
static const float BAND_CONTROL_WIDTH = 7.6f;   // the widest thing that fits a column
static const float BAND_NUMBER_Y = 14.5f;       // the row of band numbers under the header
static const float SATELLITE_INPUT_X[3] = {10.8f, 27.f, 43.2f};
static const float SATELLITE_OUTPUT_X = 162.5f;
static const float SATELLITE_KNOB_X[5] = {21.6f, 54.f, 86.36f, 118.7f, 151.1f};

// ── the core ──────────────────────────────────────────────────────────────────
static const float CORE_DISPLAY_X = 6.f, CORE_DISPLAY_Y = 12.f, CORE_DISPLAY_WIDTH = 114.f, CORE_DISPLAY_HEIGHT = 58.f;
static const float CORE_PAD_X = 126.f, CORE_PAD_Y = 12.f, CORE_PAD_SIZE = 40.f;
static const float CORE_MAIN_ROW_Y = 85.f;   // eight large knobs
static const float CORE_MAIN_KNOB_X[8] = {14.f, 33.f, 52.f, 71.f, 90.f, 109.f, 136.f, 156.f};
static const float CORE_SECOND_ROW_Y = 103.f;   // LFO, output stage, carrier, freeze
static const float CORE_LFO_KNOB_X[4] = {14.f, 30.f, 46.f, 62.f};
static const float CORE_LFO_SHAPE_X = 77.5f;
static const float CORE_OUTPUT_KNOB_X[2] = {95.f, 111.f};
static const float CORE_CARRIER_X = 133.f;
static const float CORE_FREEZE_X = 156.f;
static const float CORE_AUDIO_INPUT_X[3] = {10.f, 22.f, 34.f};
static const float CORE_CONTROL_INPUT_X[7] = {50.f, 62.f, 74.f, 86.f, 98.f, 110.f, 122.f};
static const float CORE_OUTPUT_X[3] = {138.f, 152.f, 164.f};

// ── text ──────────────────────────────────────────────────────────────────────
// Sizes in pixels at 100% zoom. TINY is the smallest that stays readable on a
// non-retina display with the label typeface.
static const float TEXT_NAME = 13.5f;
static const float TEXT_LABEL = 9.5f;
static const float TEXT_SMALL = 8.5f;
static const float TEXT_TINY = 7.5f;

// A label sits this far above the centre of its control.
static const float LARGE_KNOB_LABEL_RISE = 9.f;
static const float SMALL_KNOB_LABEL_RISE = 7.5f;
static const float HINT_DROP = 8.5f;   // a hint under a large knob

}   // namespace layout
}   // namespace fd
