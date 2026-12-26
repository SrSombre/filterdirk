#!/usr/bin/env python3
"""Runs every check there is and writes docs/VERIFICATION.md with the numbers.

  1. unit tests of the engine, the sequencer and the pan logic (make test)
  2. the link between core and satellites, in a Rack without panels
  3. the panels played through Rack's mouse-event path, in three arrangements
  4. two cores side by side, each with its own satellites
  5. Mod and I/O: what they do to the bands, linked and through cables
  6. pan, and every example patch, measured inside a running Rack

Steps 2 to 6 need VCV Rack 2 on macOS and a self-test build; this script makes
one and always restores the normal build afterwards. Rack opens in the
background and makes no sound.

    python3 test/verify.py
"""
import json
import math
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLUGIN_SLUG = json.load(open(os.path.join(ROOT, "plugin.json")))["slug"]
RACK_APP = os.environ.get("RACK_APP", "/Applications/VCV Rack 2 Free.app")
PLUGIN_FOLDER = "plugins-mac-arm64" if platform.machine() == "arm64" else "plugins-mac-x64"
INSTALLED_PLUGINS = os.path.expanduser(os.path.join("~/Library/Application Support/Rack2", PLUGIN_FOLDER))
SELFTEST_LINE = re.compile(
    r"FD_SELFTEST core (\d+) linked=(\d) g0=([\d.]+) g1=([\d.]+) g3=([\d.]+) g4=\[([\d.]+)\.\.([\d.]+)\] "
    r"g8=([\d.]+) peak=([\d.]+) rmsL=(-?[\d.]+) rmsR=(-?[\d.]+) pan=(\d)")
WEFT_LINE = re.compile(
    r"FD_SELFTEST weft (\d+) linked=(\d) tick=(-?\d+) highest=(-?\d+) gates=([0-9a-f]+) rises=(\d+) high_ms=([\d.]+) "
    r"v1=(-?[\d.]+) v2=(-?[\d.]+) v3=(-?[\d.]+) v15=(-?[\d.]+) v16=(-?[\d.]+)")
wefts = {}   # what every Weft of the last run reported, a list of reports per module, one a second
FACT_NAMES = ("linked", "gain1", "gain2", "gain4", "envelope5_min", "envelope5_max", "gain9", "peak", "left_db", "right_db", "pan")

results = []   # (group, what, measured, passed)


def sh(command, **kwargs):
    return subprocess.run(command, shell=True, cwd=ROOT, capture_output=True, text=True, **kwargs)


def record(group, what, measured, passed):
    results.append((group, what, measured, bool(passed)))
    print("  [%s] %s: %s" % ("ok" if passed else "FAIL", what, measured))


def rack_user_folder(patch_path):
    """A throwaway Rack user folder holding only this plugin and one patch."""
    user = tempfile.mkdtemp(prefix="filterdirk-test-")
    plugin = os.path.join(user, PLUGIN_FOLDER, PLUGIN_SLUG)
    os.makedirs(plugin)
    os.makedirs(os.path.join(user, "autosave"))
    for item in ("plugin.dylib", "plugin.json", "res", "presets"):
        source = os.path.join(ROOT, item)
        (shutil.copytree if os.path.isdir(source) else shutil.copy)(source, os.path.join(plugin, item))
    # One example patch takes its sound from VCV's Fundamental; borrow the installed copy.
    fundamental = os.path.join(INSTALLED_PLUGINS, "Fundamental")
    if '"Fundamental"' in open(patch_path).read() and os.path.isdir(fundamental):
        shutil.copytree(fundamental, os.path.join(user, PLUGIN_FOLDER, "Fundamental"))
    shutil.copy(patch_path, os.path.join(user, "autosave", "patch.json"))
    with open(os.path.join(user, "settings.json"), "w") as f:
        json.dump({"showTipsOnLaunch": False, "autoCheckUpdates": False, "windowSize": [1200.0, 800.0]}, f)
    return user


def read_log(user):
    """The last self-test line of every core, the panel test's lines, and anything that looks like trouble."""
    cores, panel, problems = {}, [], []
    wefts.clear()
    log = os.path.join(user, "log.txt")
    if not os.path.exists(log):
        return cores, panel, ["Rack wrote no log"]
    for line in open(log, errors="replace"):
        match = SELFTEST_LINE.search(line)
        if match:
            now = dict(zip(FACT_NAMES, (float(x) for x in match.groups()[1:])))
            now["loudest_db"] = max(now["left_db"], now["right_db"])
            before = cores.get(int(match.group(1)))
            if before:
                # Levels are of the last second; a patch that plays in bursts is
                # judged by its loudest second.
                now["loudest_db"] = max(now["loudest_db"], before["loudest_db"])
                # A core reports once a second. The envelope range and the peak are
                # kept over the whole run: a slow sequence may skip a band for a second.
                now["envelope5_min"] = min(now["envelope5_min"], before["envelope5_min"])
                now["envelope5_max"] = max(now["envelope5_max"], before["envelope5_max"])
                now["peak"] = max(now["peak"], before["peak"])
            cores[int(match.group(1))] = now
        weft = WEFT_LINE.search(line)
        if weft:
            g = weft.groups()
            wefts.setdefault(int(g[0]), []).append({
                "linked": int(g[1]), "tick": int(g[2]), "highest": int(g[3]), "gates": int(g[4], 16), "rises": int(g[5]), "high_ms": float(g[6]),
                "v1": float(g[7]), "v2": float(g[8]), "v3": float(g[9]), "v15": float(g[10]), "v16": float(g[11])})
        if "UITEST" in line:
            panel.append(line.split("UITEST", 1)[1].strip())
        # Signal 15 is this script closing Rack, not a crash.
        if "Could not" in line or (" fatal " in line and "Fatal signal 15" not in line):
            problems.append(line.strip())
    return cores, panel, problems


def run_patch(name, seconds=7, with_panels=True):
    """Runs one patch from build/testpatches or patches/ and returns what the cores measured."""
    for folder in ("build/testpatches", "patches"):
        path = os.path.join(ROOT, folder, name + ".vcv")
        if os.path.exists(path):
            break
    user = rack_user_folder(path)
    try:
        if with_panels:
            subprocess.run(["open", "-g", "-n", "-a", RACK_APP, "--args", "-u", user])
            time.sleep(seconds)
            subprocess.run(["pkill", "-f", "Rack -u " + user])
            time.sleep(1)
        else:
            # Headless Rack runs until it reads a line from standard input. Now and
            # then macOS keeps it waiting for the MIDI server before it has started;
            # that run is stopped and tried once more.
            for attempt in range(2):
                rack = subprocess.Popen([os.path.join(RACK_APP, "Contents/MacOS/Rack"), "-u", user, "-h"],
                                        stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                time.sleep(seconds)
                try:
                    rack.communicate(b"\n", timeout=20)
                    break
                except subprocess.TimeoutExpired:
                    rack.kill()
                    rack.wait()
        return read_log(user)
    finally:
        shutil.rmtree(user, ignore_errors=True)


def run_panel_test(layout):
    """Lets the self-test build play the panels with the mouse; it closes Rack itself when done."""
    user = rack_user_folder(os.path.join(ROOT, "build", "testpatches", "panel_%s.vcv" % layout))
    shots = os.path.join(ROOT, "build", "uitest_" + layout)
    os.makedirs(shots, exist_ok=True)
    try:
        subprocess.run(["open", "-g", "-n", "-W", "--env", "FD_UITEST=" + shots, "-a", RACK_APP, "--args", "-u", user], timeout=180)
        return read_log(user)
    finally:
        shutil.rmtree(user, ignore_errors=True)


def facts(core):
    return "peak %.2f, L %.0f dB, R %.0f dB, loudest second %.0f dB" % (core["peak"], core["left_db"], core["right_db"], core["loudest_db"])


def check_engine():
    print("1. Unit tests")
    run = sh("make test")
    for line in run.stdout.splitlines():
        match = re.match(r"\s+\[(ok|FAIL)\] (.*)", line)
        if match:
            results.append(("Unit tests", match.group(2), "", match.group(1) == "ok"))
    count = sum(1 for r in results if r[0] == "Unit tests")
    print("  [%s] %d checks" % ("ok" if run.returncode == 0 else "FAIL", count))
    if run.returncode != 0 and count == 0:
        results.append(("Unit tests", "the tests build and run", run.stderr[-200:], False))


def check_link():
    print("2. Link, without panels")
    cores, _, problems = run_patch("link_row", with_panels=False)
    c = cores.get(1)
    ok = c and c["linked"] == 1 and c["gain1"] == 0 and c["gain2"] == 2 and c["gain4"] == 0 and c["gain9"] == 1 \
        and c["envelope5_min"] < 0.05 and c["envelope5_max"] > 0.95
    record("Link", "a fader down, a fader up, a mute and the sequencer all arrive at the core",
           "band 1 x%.0f, band 2 x%.0f, band 4 x%.0f, band 5 swings %.2f to %.2f, band 9 x%.0f" % (
               c["gain1"], c["gain2"], c["gain4"], c["envelope5_min"], c["envelope5_max"], c["gain9"]) if c else "no data " + " ".join(problems),
           ok and not problems)


def check_panels():
    print("3. Panels, played with the mouse")
    expected = ("bands linked, seq linked, pan linked, mod linked, io linked, weft linked", "each 1 ", "triggers 1 ", "seq modes: 0000000001211000 ", "mute 5 = 1", "X 0.50 Y 0.50",
                "carrier 1", "after two clicks: 2", "channel 3 mode 1 ", "FM 5 = 1 ", "chain 1 ", "cut 4 = 1 ", "gates as 1 ")
    for layout in ("row", "stack", "mixed"):
        _, panel, problems = run_panel_test(layout)
        text = "\n".join(panel)
        fader = re.search(r"fader 3 0.71 > ([\d.]+)", text)
        pan = re.search(r"band 1 knob -0.50 > (-?[\d.]+)", text)
        knob = re.search(r"its knob 0.50 > ([\d.]+)", text)
        threshold = re.search(r"threshold 0.54 > ([\d.]+)", text)
        modulo = re.search(r"modulo 8 > (\d+)", text)
        ok = all(e in text for e in expected) and fader and float(fader.group(1)) < 0.5 and pan and float(pan.group(1)) > -0.2 \
            and knob and float(knob.group(1)) > 0.55 and threshold and float(threshold.group(1)) > 0.59 \
            and modulo and int(modulo.group(1)) > 8
        missing = [e for e in expected if e not in text]
        record("Panels", "arrangement '%s': draw, morph pad, knobs, switch, faders, mute, steps, pan, modulators, cut, threshold and Weft" % layout,
               "all seven linked; fader 0.71 to %s over 80 px; pan knob -0.50 to %s over 200 px; Mod knob 0.50 to %s over 60 px; "
               "I/O threshold 0.54 to %s over 60 px; Weft modulo 8 to %s over 60 px" % (
                   fader.group(1) if fader else "?", pan.group(1) if pan else "?", knob.group(1) if knob else "?",
                   threshold.group(1) if threshold else "?", modulo.group(1) if modulo else "?")
               if not missing else "missing: " + "; ".join(missing), ok and not problems)


def check_two_cores():
    print("4. Two cores")
    cores, _, problems = run_patch("two_cores")
    a, b = cores.get(1), cores.get(11)
    ok = a and b and a["gain1"] == 0 and a["gain2"] == 1 and a["gain4"] == 0 and a["envelope5_min"] == 1 \
        and b["gain1"] == 1 and b["gain2"] == 2 and b["gain4"] == 1 and b["envelope5_min"] < 0.05
    record("Link", "two cores each take only their own satellites",
           "first: only its Bands (band 1 x%.0f, band 2 x%.0f); second: only its Seq and Bands (band 1 x%.0f, band 2 x%.0f, band 5 plucked)" % (
               a["gain1"], a["gain2"], b["gain1"], b["gain2"]) if a and b else "no data", ok and not problems)


def check_mod():
    print("5. Mod")
    cores, _, problems = run_patch("mod_wave")
    c = cores.get(1)
    # Reports come a second apart and the LFOs run at 1 Hz, so every report sees
    # the same moment of the wave: channel 1 at the bottom, 4 at 31%, 9 at the top.
    ok = c and c["linked"] == 1 and c["gain1"] < 0.05 and abs(c["gain4"] - 0.31) < 0.06 and c["gain9"] > 0.95
    record("Mod", "untouched, its sixteen LFOs lay one wave across the bands",
           "band 1 x%.2f, band 4 x%.2f, band 9 x%.2f" % (c["gain1"], c["gain4"], c["gain9"]) if c else "no data", ok and not problems)
    cores, _, problems = run_patch("mod_all_cable")
    c = cores.get(1)
    ok = c and c["linked"] == 1 and c["gain1"] < 0.05 and abs(c["gain4"] - 0.31) < 0.06 and c["gain9"] > 0.95
    record("Mod", "standing apart, the same wave arrives through a cable from ALL into Bands",
           "band 1 x%.2f, band 4 x%.2f, band 9 x%.2f" % (c["gain1"], c["gain4"], c["gain9"]) if c else "no data", ok and not problems)
    cores, _, problems = run_patch("mod_trigger_cable")
    c = cores.get(1)
    # A report comes 15/16 s after each trigger: a 2 s decay stands at 9% there.
    ok = c and all(abs(c[g] - 0.09) < 0.03 for g in ("gain1", "gain2", "gain4", "gain9"))
    record("Mod", "one Mod's output triggers another's envelope, and its single output drives the bands",
           "every band x%.3f, 0.09 expected 15/16 s into a 2 s decay" % c["gain1"] if c else "no data", ok and not problems)
    cores, _, problems = run_patch("mod_once")
    c = cores.get(1)
    ok = c and c["linked"] == 1 and c["gain1"] == 0 and c["gain2"] == 0 and c["gain4"] == 0 and c["gain9"] == 0 and c["left_db"] < -80
    record("Mod", "CHAIN on ONCE plays the channels one after another and leaves every band closed",
           "bands 1, 2, 4 and 9 x%.0f, output %.0f dB" % (c["gain1"], c["left_db"]) if c else "no data", ok and not problems)


def check_io():
    print("6. I/O")
    level = lambda c: 0.5 * (c["left_db"] + c["right_db"])
    cores, _, problems = run_patch("io_untouched")
    reference = cores.get(1)
    record("I/O", "nothing patched: linked, and the bank plays as it does without it", facts(reference) if reference else "no data",
           reference and reference["linked"] == 1 and reference["left_db"] > -30 and not problems)

    def against_reference(name, what, passes, describe):
        cores, _, problems = run_patch(name)
        c = cores.get(1)
        if not (c and reference):
            record("I/O", what, "no data", False)
            return
        record("I/O", what, describe(c, level(c) - level(reference)), passes(c, level(c) - level(reference)) and not problems)

    against_reference("io_loop", "all sixteen bands out through SENDS and back into RETURNS on one cable: the same sound",
                      lambda c, change: c["linked"] == 1 and abs(change) < 1,
                      lambda c, change: "%+.2f dB against nothing patched" % change)
    against_reference("io_silent_returns", "silence into RETURNS replaces every band: silence out",
                      lambda c, change: c["linked"] == 1 and c["left_db"] < -80 and c["right_db"] < -80,
                      lambda c, change: "L %.0f dB, R %.0f dB" % (c["left_db"], c["right_db"]))
    against_reference("io_dry_returns", "the same with RETURN at zero: the bands themselves stay",
                      lambda c, change: abs(change) < 0.5, lambda c, change: "%+.2f dB against nothing patched" % change)
    against_reference("io_one_band", "fifteen bands cut, band 9 through its own send and return jacks: one band is left",
                      lambda c, change: -22 < change < -6, lambda c, change: "%+.1f dB against all sixteen" % change)
    against_reference("io_all_cut", "every band cut: the mix is silent",
                      lambda c, change: c["linked"] == 1 and c["left_db"] < -80 and c["right_db"] < -80,
                      lambda c, change: "L %.0f dB, R %.0f dB" % (c["left_db"], c["right_db"]))

    def gates(name, what, expected_gain):
        cores, _, problems = run_patch(name)
        c = cores.get(1)
        ok = c and all(c[g] == expected_gain for g in ("gain1", "gain2", "gain4", "gain9"))
        record("I/O", what, "bands 1, 2, 4 and 9 x%.0f, x%.0f, x%.0f, x%.0f" % (c["gain1"], c["gain2"], c["gain4"], c["gain9"]) if c else "no data",
               ok and not problems)

    gates("io_gates_mute", "GATES into the mutes of Bands, threshold under the noise: every gate is high and mutes its band", 0)
    gates("io_gates_closed", "the same with the threshold above the noise: no gate, no mute", 1)
    gates("io_gate_jack", "band 9's own gate jack into the mutes: one gate mutes all", 0)


def check_weft():
    print("7. Weft")
    def bands(c):
        return "bands 1, 2, 4 and 9 x%.0f, x%.0f, x%.0f, x%.0f" % (c["gain1"], c["gain2"], c["gain4"], c["gain9"]) if c else "no data"

    def gains(name, what, expected, linked=1):
        cores, _, problems = run_patch(name)
        c = cores.get(1)
        ok = c and c["linked"] == linked and [c["gain1"], c["gain2"], c["gain4"], c["gain9"]] == expected
        record("Weft", what, bands(c), ok and not problems)

    gains("weft_comb", "below a core, every fourth channel open and standing still: bands 1 and 9 play, 2 and 4 are shut", [1, 0, 0, 1])
    gains("weft_each", "the same with EACH on and channel 2 counting to 6: band 2 opens as well", [1, 1, 0, 1])
    gains("weft_cable", "standing apart, the comb through a cable from GATES into the mutes of Bands: the open channels mute", [0, 1, 1, 0])
    level = lambda c: 0.5 * (c["left_db"] + c["right_db"])
    cores, _, problems = run_patch("weft_open")
    reference = cores.get(1)
    record("Weft", "WIDTH at 1: every band open, the bank plays", facts(reference) if reference else "no data",
           reference and reference["linked"] == 1 and reference["left_db"] > -30 and reference["gain1"] == 1 and not problems)
    cores, _, problems = run_patch("weft_pulse")
    c = cores.get(1)
    change = level(c) - level(reference) if c and reference else None
    record("Weft", "all sixteen open on every other tick of the core's LFO: the bank plays half the time",
           "%+.1f dB against all open (-3 dB is half the power)" % change if change is not None else "no data",
           change is not None and -6 < change < -1.5 and not problems)
    cores, _, problems = run_patch("weft_depth")
    c = cores.get(1)
    record("Weft", "the comb with DEPTH at half: the shut bands are half open",
           "bands 1, 2, 4 and 9 x%.2f, x%.2f, x%.2f, x%.2f" % (c["gain1"], c["gain2"], c["gain4"], c["gain9"]) if c else "no data",
           c and [c["gain1"], c["gain2"], c["gain4"], c["gain9"]] == [1, 0.5, 0.5, 1] and not problems)

    # From here on Weft stands alone and is read from its own output jacks, once a second.
    def alone(name, what, passes, describe):
        _, _, problems = run_patch(name)
        reports = wefts.get(2, [])
        try:
            ok, measured = bool(len(reports) >= 3 and passes(reports)), describe(reports) if reports else "no data"
        except (KeyError, IndexError, ZeroDivisionError):
            ok, measured = False, "no data"
        record("Weft by itself", what, measured, ok and not any(r["linked"] for r in reports) and not problems)

    last = lambda reports: reports[-1]
    alone("weft_alone_clock", "no core, a Mod at 8 Hz into CLOCK, outputs as triggers: 8 ticks a second, 8 pulses of 1 ms on gate 1",
          lambda r: r[-1]["tick"] - r[-2]["tick"] == 8 and r[-1]["rises"] == 8 and abs(r[-1]["high_ms"] - 1.0) < 0.05,
          lambda r: "%d ticks and %d pulses in the last second, %.2f ms each" % (r[-1]["tick"] - r[-2]["tick"], r[-1]["rises"], r[-1]["high_ms"]))
    alone("weft_alone_reset", "the same clock with a 1 Hz reset: the count starts again every second",
          lambda r: all(5 <= x["highest"] <= 8 for x in r[1:]),
          lambda r: "highest tick reached in each second: " + ", ".join(str(x["highest"]) for x in r[1:]))
    alone("weft_alone_cv", "a steady 10 V into MODULO with its amount at half: 8 becomes 15, read from VALUES",
          lambda r: abs(last(r)["v2"] - 10 / 14) < 0.01 and abs(last(r)["v15"] - 10) < 0.01 and abs(last(r)["v16"]) < 0.01,
          lambda r: "channel 2 at %.2f V (10/14 expected), channel 15 at %.1f V, channel 16 back at %.1f V" % (
              last(r)["v2"], last(r)["v15"], last(r)["v16"]))
    alone("weft_alone_cv_inverted", "the amount at minus a half: 8 becomes 1, held at the least of 2",
          lambda r: [last(r)["v1"], last(r)["v2"], last(r)["v3"], last(r)["v16"]] == [0, 10, 0, 10],
          lambda r: "channels 1, 2, 3 and 16 at %.0f, %.0f, %.0f and %.0f V" % (last(r)["v1"], last(r)["v2"], last(r)["v3"], last(r)["v16"]))
    alone("weft_alone_width", "10 V into WIDTH with its amount fully the other way: a width of 1 becomes 0 and every gate is low",
          lambda r: last(r)["gates"] == 0, lambda r: "gates %04x" % last(r)["gates"])
    band_1, band_4 = math.log2(61.74 / 261.6256), math.log2(164.81 / 261.6256)   # B1 and E3, as pitch voltages
    alone("weft_alone_notes", "NOTES, standing still with a modulo of 4: channels 1 to 3 play band 1 of Filterdirk, channels 15 and 16 band 4",
          lambda r: all(abs(last(r)[v] - band_1) < 0.02 for v in ("v1", "v2", "v3")) and all(abs(last(r)[v] - band_4) < 0.02 for v in ("v15", "v16")),
          lambda r: "channel 1 at %.2f V (B1 is %.2f), channel 16 at %.2f V (E3 is %.2f)" % (last(r)["v1"], band_1, last(r)["v16"], band_4))
    cores, _, problems = run_patch("weft_alone_voice")
    c, reports = cores.get(1), wefts.get(2, [])
    ok = c and len(reports) >= 3 and reports[-1]["tick"] - reports[-2]["tick"] == 4 and 0.05 < c["peak"] < 1.9 and c["loudest_db"] > -40
    record("Weft by itself", "the listening patch: an LFO of Fundamental clocks it, its notes and gates play sixteen voices, and sound arrives",
           "%d ticks a second; into a core for measuring: %s" % (reports[-1]["tick"] - reports[-2]["tick"], facts(c)) if c and len(reports) >= 2
           else "no data", ok and not problems)


def check_patches():
    print("8. Pan and the example patches, in a running Rack")
    cores, _, problems = run_patch("pan_hard_left")
    c = cores.get(1)
    record("Pan", "all bands hard left: the right channel is silent", facts(c) if c else "no data",
           c and c["pan"] == 1 and c["right_db"] < -80 and c["left_db"] > -30 and not problems)
    cores, _, problems = run_patch("pan_bypassed")
    c = cores.get(1)
    record("Pan", "Pan bypassed: the core's own stereo spread is back", facts(c) if c else "no data",
           c and c["pan"] == 0 and abs(c["left_db"] - c["right_db"]) < 3 and not problems)

    def example(name, check, describe):
        cores, _, problems = run_patch(name)
        try:
            ok, measured = bool(check(cores)), describe(cores)
        except KeyError:
            ok, measured = False, "a core reported nothing"
        record("Example patches", name, measured + ("; " + problems[0] if problems else ""), ok and not problems)

    audible = lambda c: 0.05 < c["peak"] < 1.9 and c["loudest_db"] > -30
    example("01 Fifths arpeggio",
            lambda c: c[1]["linked"] and c[1]["pan"] and c[1]["envelope5_min"] < 0.2 and c[1]["envelope5_max"] > 0.8 and audible(c[1]),
            lambda c: "linked, panned, the sequencer opens and closes band 5, " + facts(c[1]))
    example("02 Resonator rain", lambda c: c[1]["linked"] and c[1]["pan"] and audible(c[1]), lambda c: "linked, panned, " + facts(c[1]))
    example("03 Scanner drone", lambda c: not c[1]["linked"] and audible(c[1]), lambda c: "the core alone, " + facts(c[1]))
    example("04 Rhythm vocoder", lambda c: c[1]["linked"] and c[11]["linked"] and c[1]["peak"] > 0.05 and audible(c[11]),
            lambda c: "both towers linked; bursts " + facts(c[1]) + "; vocoded chord " + facts(c[11]))
    example("05 Saw through the bank",
            lambda c: c[1]["linked"] and c[1]["pan"] and c[1]["envelope5_min"] < 0.2 and c[1]["envelope5_max"] > 0.8 and audible(c[1]),
            lambda c: "an oscillator from Fundamental into IN; linked, panned, the sequencer opens and closes band 5, " + facts(c[1]))
    example("06 Wave through the chord", lambda c: c[1]["linked"] and c[1]["pan"] and audible(c[1]), lambda c: "Mod and Pan linked, " + facts(c[1]))
    example("07 Sixteen envelopes", lambda c: c[1]["linked"] and audible(c[1]), lambda c: "Mod linked, envelopes fired by the core, " + facts(c[1]))
    example("08 Gated chord",
            lambda c: c[1]["linked"] and c[11]["linked"] and c[1]["peak"] > 0.05 and audible(c[11])
            and all(c[11][g] in (0, 1) for g in ("gain1", "gain2", "gain4", "gain9")),
            lambda c: "both towers linked; bursts " + facts(c[1]) + "; the chord, its bands fully open or shut by the gates, " + facts(c[11]))
    example("09 Weave",
            lambda c: c[1]["linked"] and c[1]["pan"] and audible(c[1]) and all(c[1][g] in (0, 1) for g in ("gain1", "gain2", "gain4", "gain9")),
            lambda c: "Weft and Pan linked, the notes fully open or shut by the weave, " + facts(c[1]))


def write_report():
    failed = [r for r in results if not r[3]]
    lines = ["# Verification", "",
             "Written by `python3 test/verify.py`. Every row is measured; none is judged by ear.",
             "Levels are relative to 5 V (0 dB). A peak is linear, where 2.0 is the 10 V ceiling of the output stage.", "",
             "**%d checks, %d failed.**" % (len(results), len(failed))]
    groups = []
    for group, *_ in results:
        if group not in groups:
            groups.append(group)
    for group in groups:
        rows = [r for r in results if r[0] == group]
        lines += ["", "## " + group, ""]
        if any(measured for _, _, measured, _ in rows):
            lines += ["| Check | Measured | Result |", "|---|---|---|"]
            lines += ["| %s | %s | %s |" % (what, measured, "pass" if ok else "**FAIL**") for _, what, measured, ok in rows]
        else:   # the unit tests print their measurement inside the text
            lines += ["| Check, with what was measured | Result |", "|---|---|"]
            lines += ["| %s | %s |" % (what, "pass" if ok else "**FAIL**") for _, what, _, ok in rows]
    with open(os.path.join(ROOT, "docs", "VERIFICATION.md"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n%d checks, %d failed. Report: docs/VERIFICATION.md" % (len(results), len(failed)))
    return not failed


def main():
    check_engine()
    if platform.system() != "Darwin" or not os.path.isdir(RACK_APP):
        print("Skipping the in-Rack checks: they need VCV Rack 2 on macOS (set RACK_APP to its path).")
        sys.exit(0 if write_report() else 1)

    print("building the self-test variant")
    sh("make clean")
    try:
        build = sh("make SELFTEST=1")
        if build.returncode != 0:
            print(build.stderr[-2000:])
            sys.exit(1)
        sh("python3 tools/make_patches.py")
        check_link()
        check_panels()
        check_two_cores()
        check_mod()
        check_io()
        check_weft()
        check_patches()
    finally:
        # Never leave a self-test binary behind for `make dist` to package.
        print("restoring the normal build")
        sh("make clean")
        sh("make")
    sys.exit(0 if write_report() else 1)


if __name__ == "__main__":
    main()
