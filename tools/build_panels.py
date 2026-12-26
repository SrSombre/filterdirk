#!/usr/bin/env python3
"""Writes the panel backgrounds (res/*.svg) in the house style.

Colour roles, the same on every dirk.works module:
    amber   sound and value        violet   control (CV) inputs
    red     mute                   white    outputs

Text is drawn by the plugin (nanosvg ignores <text>), so these files hold only
shapes. Positions shared with the code are read from src/Layout.hpp, so the
artwork cannot drift away from where the controls are.

    python3 tools/build_panels.py
"""
import re
from pathlib import Path

from module_ids import NUM_BANDS, ROOT

RES = ROOT / "res"
LAYOUT = (ROOT / "src" / "Layout.hpp").read_text()


def layout(name):
    """A number, or a tuple of numbers for an array, from src/Layout.hpp."""
    values = re.search(r"\b%s(?:\[\d+\])? = \{?([^;}]+)\}?;" % name, LAYOUT).group(1)
    numbers = tuple(float(v.strip().rstrip("f")) for v in values.split(","))
    return numbers if len(numbers) > 1 else numbers[0]


PANEL_WIDTH, PANEL_HEIGHT = layout("PANEL_WIDTH"), layout("PANEL_HEIGHT")
JACK_Y, OUTPUT_X = layout("JACK_Y"), layout("SATELLITE_OUTPUT_X")
SATELLITE_INPUT_X = layout("SATELLITE_INPUT_X")

# From src/ui.hpp
PANEL, TILE, LINE, TICK = "#0b0b0d", "#15151a", "#2a2a31", "#4a4a55"
AMBER, VIOLET, PLATE = "#ffa21f", "#7a5cff", "#f2f0ea"

HEADER_RULE_Y = 10
CONTROL_RING_RADIUS = 5        # a violet ring just outside a jack
BAND_TOP = 12                  # where the band columns start, under the tick rail


def band_x(band):
    return (band + 0.5) * PANEL_WIDTH / NUM_BANDS


def rect(x, y, width, height, fill, radius=0):
    rounded = ' rx="%s"' % radius if radius else ""
    return '  <rect x="%.3f" y="%.3f" width="%.3f" height="%.3f"%s fill="%s"/>\n' % (x, y, width, height, rounded, fill)


def rule(y):
    """A thin line across the panel that separates two sections."""
    return rect(5, y, PANEL_WIDTH - 10, 0.25, LINE)


def output_plate(x, y, width, height):
    return rect(x, y, width, height, PLATE, radius=1.5)


def control_ring(x, y=JACK_Y, radius=CONTROL_RING_RADIUS):
    return '  <circle cx="%.3f" cy="%s" r="%s" fill="none" stroke="%s" stroke-width="0.4"/>\n' % (x, y, radius, VIOLET)


def satellite_output_plate():
    return output_plate(OUTPUT_X - 9.7, 110, 19.4, 15.5)


def band_columns(height):
    """Bands 1-4 and 9-12 tinted for counting at a glance, and a tick per band
    under the header that lines up through a tower."""
    column = PANEL_WIDTH / NUM_BANDS
    shapes = ""
    for band in range(NUM_BANDS):
        if (band // 4) % 2 == 0:
            shapes += rect(band * column, BAND_TOP, column, height, TILE)
    for band in range(NUM_BANDS):
        shapes += rect(band_x(band) - 0.15, HEADER_RULE_Y + 0.6, 0.3, 1.4, AMBER if band % 4 == 0 else TICK)
    return shapes


def panel(shapes):
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="%smm" height="%smm" viewBox="0 0 %s %s">\n'
            % (PANEL_WIDTH, PANEL_HEIGHT, PANEL_WIDTH, PANEL_HEIGHT)
            + rect(0, 0, PANEL_WIDTH, PANEL_HEIGHT, PANEL)
            + shapes
            + rect(6, HEADER_RULE_Y, PANEL_WIDTH - 12, 0.3, LINE)
            + rect(0, PANEL_HEIGHT - 0.35, PANEL_WIDTH, 0.35, "#000000")   # seam to the module below
            + "</svg>\n")


def core():
    control_inputs = layout("CORE_CONTROL_INPUT_X")
    outputs = layout("CORE_OUTPUT_X")
    plate_margin = 7            # around the first and last output jack
    return (rect(5, 92, 80, 17.5, TILE, radius=1.5)          # the LFO tile
            + rule(72.4)
            + rect(124.6, 76, 0.25, 32, LINE)                # between the bank's knobs and the morph knobs
            + rect(42, 111, 0.25, 13.5, LINE)                # between audio and control inputs
            + output_plate(outputs[0] - plate_margin, 108.3, outputs[-1] - outputs[0] + 2 * plate_margin - 1.3, 17.2)
            + "".join(control_ring(x) for x in control_inputs))


def bands():
    return band_columns(92) + rule(108.6) + satellite_output_plate() + control_ring(SATELLITE_INPUT_X[0]) + control_ring(SATELLITE_INPUT_X[1])


def seq():
    return band_columns(42) + rule(68) + rule(108.6) + satellite_output_plate() + control_ring(SATELLITE_INPUT_X[2])


def pan():
    return band_columns(48) + rule(72) + rule(108.6) + satellite_output_plate() + control_ring(SATELLITE_INPUT_X[0]) + control_ring(SATELLITE_INPUT_X[1])


def mod():
    trigger_y, master_y = 78.5, 97        # as in src/FilterdirkMod.cpp
    tight_ring = 4.7                      # sixteen in a row: a little room between them
    rings = "".join(control_ring(band_x(band), trigger_y, tight_ring) for band in range(NUM_BANDS))
    return (band_columns(73.5) + rule(85.5) + rule(108.6) + rings
            + output_plate(1.2, 110, PANEL_WIDTH - 2.4, 14.2)          # sixteen channel outputs
            + output_plate(151, master_y - 8.6, 17, 14.8))             # all channels


def io():
    send_y, master_y = 56, 93             # as in src/FilterdirkIO.cpp
    return (band_columns(66) + rule(81)
            + output_plate(1.2, send_y - 9, PANEL_WIDTH - 2.4, 14.2)   # sixteen sends
            + output_plate(1.2, 110, PANEL_WIDTH - 2.4, 14.2)          # sixteen gates
            + output_plate(131, master_y - 8.6, 37.5, 14.8))           # all sends, all gates


def weft():
    master_y, cv_y = 85, 101              # as in src/Weft.cpp
    cv_x = (11, 31, 51, 87, 107)          # the five knobs that take a control voltage; the jack sits 4.5 to the left
    rings = "".join(control_ring(x - 4.5, cv_y) for x in cv_x)
    return (band_columns(58.5) + rule(74) + rings
            + output_plate(1.2, 110, PANEL_WIDTH - 2.4, 14.2)          # sixteen gates
            + output_plate(145.5, cv_y - 8.6, 25.6, 14.8))             # all gates, all values


def main():
    panels = {"Filterdirk": core(), "FilterdirkBands": bands(), "FilterdirkSeq": seq(), "FilterdirkPan": pan(), "FilterdirkMod": mod(),
              "FilterdirkIO": io(), "Weft": weft()}
    for name, shapes in panels.items():
        (RES / (name + ".svg")).write_text(panel(shapes))
    print("wrote %d panels" % len(panels))


if __name__ == "__main__":
    main()
