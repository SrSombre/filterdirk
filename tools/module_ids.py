"""Reads parameter, input and output numbers straight from the module headers.

Patches refer to controls by number. Reading the numbers from the enums in
src/*.hpp means a patch generator or a test can use names, and stays right
when a control is added.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def constant(header, name):
    """The value of `static const int NAME = value;` in a header under src/."""
    text = (ROOT / "src" / header).read_text()
    return int(re.search(r"static const int %s = (\d+);" % name, text).group(1))


NUM_BANDS = constant("dsp/FilterBankEngine.hpp", "NUM_BANDS")
NUM_SHAPES = constant("dsp/FilterBankEngine.hpp", "NUM_SHAPES")
COUNTS = {"fd::NUM_BANDS": NUM_BANDS, "fd::NUM_SHAPES": NUM_SHAPES}


def _enum(header_text, enum_name):
    body = re.search(r"enum %s\s*\{(.*?)\};" % enum_name, header_text, re.S)
    if not body:
        raise ValueError("no enum %s" % enum_name)
    ids, index = {}, 0
    names = re.sub(r"//[^\n]*", "", body.group(1))   # a comment between the names is not a name
    for item in re.findall(r"ENUMS\(\s*\w+\s*,\s*[\w:]+\s*\)|\w+", names):
        many = re.match(r"ENUMS\(\s*(\w+)\s*,\s*([\w:]+)\s*\)", item)
        if many:
            ids[many.group(1)] = index
            index += COUNTS[many.group(2)]
        else:
            ids[item] = index
            index += 1
    return ids


class Module:
    """ids of one module: module.param['SCAN_PARAM'], module.input[...], module.output[...]"""

    def __init__(self, header):
        text = (ROOT / "src" / header).read_text()
        self.param = _enum(text, "ParamId")
        self.input = _enum(text, "InputId")
        self.output = _enum(text, "OutputId")


CORE = Module("Filterdirk.hpp")
BANDS = Module("FilterdirkBands.hpp")
SEQ = Module("FilterdirkSeq.hpp")
PAN = Module("FilterdirkPan.hpp")
MOD = Module("FilterdirkMod.hpp")
IO = Module("FilterdirkIO.hpp")
WEFT = Module("Weft.hpp")
