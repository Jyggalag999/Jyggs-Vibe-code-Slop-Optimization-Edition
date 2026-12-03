"""Checks that resource/NewVegasReloaded.dll.defaults.toml is complete and documented.

A setting the DLL reads must be in the defaults toml, or the DLL ignores it even when a preset sets it
(SettingManager::FillNode returns false for keys missing from the defaults). Every key also needs a # comment:
the menu shows that comment as the setting's description.

Run from "Source Code":  py -3 tools/check_defaults.py      (exit code 1 when something needs fixing)
"""
import re, sys, tomllib, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULTS = ROOT / "resource" / "NewVegasReloaded.dll.defaults.toml"
VCXPROJ = ROOT / "NewVegasReloaded" / "NewVegasReloaded.vcxproj"

# Read by compiled NV code but never used there (Oblivion Reloaded leftovers, or read and dropped).
# They stay out of the defaults on purpose. Remove a line here when the code starts using the setting.
IGNORE = {
    ("Main.Main.Misc", "FarPlaneDistance"), ("Main.Main.Misc", "SkipFog"),
    ("Main.Main.Memory", "HeapManagement"), ("Main.Main.Memory", "TextureManagement"),
    ("Main.ShadowMode.Main", "NearQuality"),
    ("Shaders.Tonemapping.Night", "TonemappingMode"),  # only Main/Interiors modes are used
    ("Main.GrassMode.Main", "Enabled"),
    # Missing on purpose for now: reads 0, so ShadowsExterior.cpp clears the shadow buffer in interiors.
    # Adding it with true would change interiors; decide and test in game first.
    ("Shaders.ShadowsInteriors.Main", "Enabled"),
}
IGNORE_SECTIONS = ("Main.CullingProcess.", "Main.Dodge.", "Main.EquipmentMode.", "Main.Gravity.", "Main.IKFoot.",
                   "Main.MountedCombat.", "Main.OcclusionCulling.", "Main.Purger.")


def main():
    defaults = tomllib.load(open(DEFAULTS, "rb"))
    proj = VCXPROJ.read_text(encoding="utf-8", errors="ignore")
    files = [(ROOT / "NewVegasReloaded" / p.replace("\\", "/")).resolve()
             for p in re.findall(r'ClCompile Include="([^"]+\.cpp)"', proj)]
    problems = 0

    def has(section, key):
        t = defaults
        for part in ("_" + section).split("."):
            t = t.get(part) if isinstance(t, dict) else None
        return isinstance(t, dict) and key in t

    missing = set()
    for f in files:
        if not f.exists():
            continue
        src = f.read_text(encoding="utf-8", errors="ignore")
        for sec, key in re.findall(r'GetSetting[FISB]?\(\s*"([^"]+)"\s*,\s*"([^"]+)"', src):
            if (sec, key) in IGNORE or sec.startswith(IGNORE_SECTIONS) or has(sec, key):
                continue
            missing.add((sec, key, f.relative_to(ROOT).as_posix()))
    for sec, key, f in sorted(missing):
        print(f"MISSING  [_{sec}] {key}   (read in {f})")
    problems += len(missing)

    section = ""
    for n, line in enumerate(DEFAULTS.read_text(encoding="utf-8").splitlines(), 1):
        if line.startswith("["):
            section = line.strip()
        elif re.match(r"^\w+\s*=", line) and "#" not in re.sub(r'"[^"]*"', "", line.split("=", 1)[1]):
            print(f"NO COMMENT  line {n}: {section} {line.split('=')[0].strip()}")
            problems += 1

    print("defaults toml OK" if not problems else f"{problems} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
