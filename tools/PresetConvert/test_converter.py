#!/usr/bin/env python3
"""End-to-end tests for NVGXPresetConverter.exe. Standard library only.

    py -3 test_converter.py <exe> [preset folder / archive / file ...]

Always runs the built-in cases; every extra path (real presets, ideally copies) gets the same checks: originals untouched
with --out, every setting accounted for with its value, toml output parses and matches the defaults' types, converting twice is stable.
"""
import collections, hashlib, pathlib, re, shutil, subprocess, sys, tempfile, tomllib, zipfile

HERE = pathlib.Path(__file__).resolve().parent
DEFAULTS = tomllib.loads((HERE.parent.parent / "resource" / "NewVegasReloaded.dll.defaults.toml").read_text("utf-8", "replace"))
EXE = pathlib.Path(sys.argv[1]).resolve()
FAILS, CHECKS = [], 0


def check(ok, what):
    global CHECKS
    CHECKS += 1
    if not ok:
        FAILS.append(what)


def run(*args):
    return subprocess.run([str(EXE), "--cli", *map(str, args)], timeout=600).returncode


def snapshot(root):
    return {p: hashlib.md5(p.read_bytes()).hexdigest() for p in ([root] if root.is_file() else root.rglob("*")) if p.is_file()}


def settings(path):
    """[(section, key, value)] of the live lines, read the same simple way for toml and preset ini."""
    out, section = [], ""
    for line in path.read_bytes().decode("latin-1").splitlines():
        t = line.strip().removeprefix("ï»¿")
        if not t or t[0] in "#;":
            continue
        m = re.match(r"\[\s*([^\]]*?)\s*\]", t)
        if m:
            section = m[1]
        elif "=" in t:
            k, v = t.split("=", 1)
            v = v.strip()
            if path.suffix == ".toml" or ".toml" in path.name:
                v = re.sub(r"""\s+#[^"']*$""", "", v)
            out.append((section, k.strip(), v))
    return out


def flat(d, prefix=""):
    for k, v in d.items():
        name = f"{prefix}.{k}" if prefix else k
        if isinstance(v, dict):
            yield from flat(v, name)
        else:
            yield name, v


KNOWN = dict(flat(DEFAULTS))


def same_number(a, b):
    num = {"true": 1.0, "false": 0.0}
    try:
        return (num[a] if a in num else float(a)) == (num[b] if b in num else float(b))
    except ValueError:
        return a.strip("\"'") == b.strip("\"'")


def compare(src, dst):
    name = dst.name
    text = dst.read_bytes().decode("latin-1")
    removed, section = collections.Counter(), ""
    for line in text.splitlines():
        head = re.match(r"\s*\[\s*([^\]]*?)\s*\]", line.removeprefix("ï»¿"))
        gone = re.match(r"[#;] removed: \s*([^=]+?)\s*=", line)
        if head:
            section = head[1].lower()
        elif gone:
            removed[section, gone[1].lower()] += 1
    live = collections.defaultdict(list)
    for s, k, v in settings(dst):
        live[s.lower(), k.lower()].append(v)
    renamed = ("legacyfog", "daylut", "nightlut", "interiorlut", "basedensity", "morningfogdip", "sunrisesunsetboost",
               "heightfalloff", "maxheight", "heightinfluence", "mindensityfloor", "noisestrength", "noisescale",
               "windangle", "windspeed", "phaseasymmetry", "sunglow", "aerialstrength", "aerialrangestart",
               "aerialdayfadestart", "edgeaa", "densityscale", "nightambientstrength")
    for s, k, v in settings(src):
        kl, at = k.lower(), (s.lower(), k.lower())
        if removed[at]:
            removed[at] -= 1
            continue
        if kl in renamed or "[" in v and "]" not in v:
            continue
        check(any(same_number(v, w) for w in live.get(at, [])), f"{name}: [{s}] {k} = {v} is neither kept nor marked removed")


def valid(dst):
    if dst.suffix != ".toml":
        keys = {k.lower() for k in KNOWN}
        for s, k, v in settings(dst):
            check(f"_{s}.{k}".lower() in keys, f"{dst.name}: live key NVGX does not know: [{s}] {k}")
        return
    try:
        data = tomllib.loads(dst.read_bytes().decode("utf-8", "replace").lstrip("\ufeff"))
    except tomllib.TOMLDecodeError as e:
        return check(False, f"{dst.name}: output is not valid toml: {e}")
    check(True, "")
    for key, value in flat(data):
        k = key.removeprefix("_Preset.Performance.")
        k = k if k == key else "_" + k
        if k not in KNOWN:
            check(False, f"{dst.name}: live key NVGX does not know: {key}")
            continue
        want, got = type(KNOWN[k]), type(value)
        check(want == got or (want in (int, float) and got is bool), f"{dst.name}: {key} is {got.__name__}, NVGX expects {want.__name__}")


def whole(item, work):
    """One dropped item: convert, check every output against its input, then convert the output again."""
    before = snapshot(item)
    out, again = work / "out", work / "again"
    code = run(item, "--out", out)
    check(code == 0, f"{item.name}: exit code {code}")
    check(snapshot(item) == before, f"{item.name}: the original files changed")
    source = item
    if item.suffix.lower() in (".zip", ".7z", ".rar"):
        source = work / "unpacked"
        source.mkdir()
        subprocess.run([r"C:\Windows\System32\tar.exe", "-xf", str(item), "-C", str(source)], check=True)
    made = [p for p in out.rglob("*") if p.is_file() and (p.suffix in (".toml", ".ini"))]
    report = next(out.glob("*report.txt"), None)
    check(report is not None, f"{item.name}: no report")
    for dst in made:
        src = source / dst.relative_to(out) if source.is_dir() else source
        compare(src, dst)
        valid(dst)
    if made:
        run(out, "--out", again)
        for dst in made:
            second = again / dst.relative_to(out)
            check(second.exists() and second.read_bytes() == dst.read_bytes(), f"{item.name}: converting twice differs: {dst.name}")
    head = report.read_bytes().decode("latin-1").splitlines() if report else []
    print(f"{item.name}: {len(made)} converted; " + (head[4] if len(head) > 4 else ""))


# ---------------------------------------------------------------- built-in cases
TOML = """[_Main.Menu.Keys]
KeyUp = 200
[_Shaders.Lut.Main]
Strength = 1
[_Shaders.LUT.Main]
DayLUT = ""
NightLUT = "night.dds"
[_Shaders.Sandstorm.Main]
Visibility = 900.0
StreakStrength = 0.5
[_Shaders.ShadowsExteriors.Ortho]
LimitFrequency = true   # old switch
[_Shaders.VolumetricFog.Main]
LegacyFog = false
"""


def built_in(work):
    t = work / "NewVegasReloaded.dll.toml"
    t.write_bytes(TOML.replace("\n", "\r\n").encode())
    check(run(t, "--out", work / "o") == 0, "toml: failed")
    out = (work / "o" / t.name).read_bytes().decode("latin-1")
    d = tomllib.loads(out)["_Shaders"]
    check(d["Lut"]["Main"]["Strength"] == 1.0 and type(d["Lut"]["Main"]["Strength"]) is float, "int is not written as a decimal")
    check("File" not in d["Lut"]["Main"], "an empty p84 LUT name must not become File = \"\"")
    check(d["Lut"]["Main"]["Strength"] == 1.0, "Lut Strength lost")
    check(d["Lut"]["Main"]["NightFile"] == "night.dds", "NightLUT not renamed")
    check(d["ShadowsExteriors"]["Ortho"]["LimitFrequency"] == 1, "LimitFrequency true -> 1")
    check(d["VolumetricFog"]["Main"]["Modern"] is True, "LegacyFog = false -> Modern = true")
    check(d["Sandstorm"]["Main"]["Visibility"] == 900.0, "sandstorm value not kept")
    check("# removed: StreakStrength = 0.5" in out and "# removed: KeyUp = 200" in out, "removed lines not kept as comments")
    check("\n" not in out.replace("\r\n", ""), "line ends changed")
    check(run(t, "--out", work / "r", "--reset-sandstorm") == 0, "reset: failed")
    check("Visibility" not in tomllib.loads((work / "r" / t.name).read_text("latin-1"))["_Shaders"].get("Sandstorm", {}).get("Main", {}),
          "reset sandstorm kept Visibility")

    own = work / "own" / "NewVegasReloaded.dll.toml"
    own.parent.mkdir()
    own.write_text("[_Shaders.Lut.Main]\nStrength = 0.7\nFile = \"warm.dds\"\nHDRCompat = true\n[_Shaders.Lut.Status]\nEnabled = true\n")
    check(run(own, "--out", work / "n") == 0, "own keys: failed")
    d = tomllib.loads((work / "n" / own.name).read_text("latin-1"))["_Shaders"]["Lut"]
    check(d.get("Main") == {"Strength": 0.7, "File": "warm.dds", "HDRCompat": True} and d.get("Status") == {"Enabled": True},
          f"NVGX's own LUT settings must stay: {d}")

    ini = work / "Mojave.ini"
    ini.write_bytes(b"\xef\xbb\xbf; my preset\r\n[Shaders.Lut.Main]\r\nStrength=0.5 ; half\r\n[Shaders.Nothing.Main]\r\nX=1\r\n")
    check(run(ini, "--out", work / "i") == 0, "ini: failed")
    out = (work / "i" / ini.name).read_bytes()
    check(out.startswith(b"\xef\xbb\xbf") and b"Strength=0.5\r\n" in out and b"; removed: X=1" in out, "ini: wrong output:\n" + out.decode("latin-1")[:600])

    broken = work / "broken.toml"
    broken.write_text("[_Shaders.Lut.Main]\nStrength = = 1\n")
    check(run(broken, "--out", work / "b") == 1 and not (work / "b" / broken.name).exists(), "broken toml must fail without output")
    check(run(t, "--out", work) == 1 and t.read_bytes() == TOML.replace("\n", "\r\n").encode(), "must refuse to overwrite the input")
    other = work / "meta2.ini"
    other.write_text("[General]\nx=1\n")
    check(run(other, "--out", work / "m") == 1, "a file that is not a preset must say so")
    check(run(work / "nothing-here") == 1, "missing input")

    z = work / "My Preset.zip"
    with zipfile.ZipFile(z, "w") as zf:
        zf.writestr("My Preset/nvse/plugins/NewVegasReloaded.dll.toml", TOML)
    check(run(z) == 0, "zip: failed")
    made = work / "My Preset - NVGX" / "My Preset" / "nvse" / "plugins" / "NewVegasReloaded.dll.toml"
    check(made.exists(), "zip: output not next to the archive")
    bad = work / "bad.7z"
    bad.write_text("not an archive")
    check(run(bad) == 1, "a damaged archive must fail")

    folder = work / "mod"
    (folder / "nvse").mkdir(parents=True)
    shutil.copy(t, folder / "nvse" / t.name)
    live = folder / "nvse" / t.name
    kept = live.with_name(t.name + ".original")
    as_was = t.read_bytes()
    check(run(folder) == 0 and kept.exists() and kept.read_bytes() == as_was, "in place: original not kept")
    new = live.read_bytes()
    check(new != as_was and new == (work / "o" / t.name).read_bytes(), "in place: converted file not under the old name")
    stamp = live.stat().st_mtime_ns
    check(run(folder) == 0 and live.stat().st_mtime_ns == stamp and kept.read_bytes() == as_was
          and not list(folder.rglob("*.original2")), "in place: converting again must change nothing")
    live.write_bytes(as_was.replace(b"900.0", b"800.0"))
    second = live.with_name(t.name + ".original2")
    check(run(folder) == 0 and kept.read_bytes() == as_was and b"800.0" in second.read_bytes(), "in place: first original written over")
    check(run(kept) == 1 and kept.read_bytes() == as_was, "a kept original must not be converted")
    single = work / "single" / "Mojave.ini"
    single.parent.mkdir()
    shutil.copy(ini, single)
    check(run(single) == 0 and single.with_name("Mojave.ini.original").read_bytes() == ini.read_bytes()
          and single.read_bytes() == (work / "i" / ini.name).read_bytes(), "in place: single file")


def features():
    """Every suggestion must name a real NVGX key that the defaults leave off."""
    for row in (HERE / "features.tsv").read_text("utf-8").splitlines():
        if not row or row.startswith("#"):
            continue
        f = row.split(chr(9))
        check(len(f) == 6, f"features.tsv: {f[0]} has {len(f)} columns")
        check(f[1] in KNOWN, f"features.tsv: no such setting: {f[1]}")
        if f[1] in KNOWN:
            on = (not KNOWN[f[1]]) if f[2] == "false" else bool(KNOWN[f[1]])
            check(not on, f"features.tsv: {f[1]} is already on by default")


def main():
    features()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        tmp = pathlib.Path(tmp)
        (tmp / "built-in").mkdir()
        built_in(tmp / "built-in")
        for i, item in enumerate(sys.argv[2:]):
            (tmp / str(i)).mkdir()
            whole(pathlib.Path(item).resolve(), tmp / str(i))
    print(f"{CHECKS} checks, {len(FAILS)} failed")
    for f in FAILS[:40]:
        print("  FAIL", f)
    return 1 if FAILS else 0


sys.exit(main())
