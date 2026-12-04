![NVGX: New Vegas Graphics Extender](docs/images/headers/title.png)

NVGX is my own fork of the New Vegas Reloaded graphics extender for Fallout: New Vegas, built on NVR 4.4.1. By default it
puts performance first: it cuts overhead, and you may see a slight drop in visual quality in exchange. That trade is
configurable. It also adds new looks and tools. Most of them stay off until you switch them on; the snow
effects are on by default and only show while it snows. Up to 2.1 it was
called "Jyggs NVR Unofficial Vibecode Slop (Optimization Edition)".

> **Unofficial build.** NVGX is based on New Vegas Reloaded / TESReloaded by Alessio Tamburini (Alenet), Llde, the NVR
> team and contributors (see [Credits](#credits-and-license)). It is not made, endorsed or supported by them, so please
> don't ask for help with it in the official NVR channels (Discord, Nexus, wiki or the upstream issue trackers). Open an
> issue here instead.

I love how 4.4.1 looks, I just didn't love how it ran on my modlist. Every door into a lamp-lit interior froze the game for
over a second, and outside I was stuck in the 50s on a card that should do a lot better. So NVGX goes after the cost: the
stalls and the per-frame overhead. It also has a settings menu you can actually use with a mouse.

**The defaults trade a little visual quality for performance.** `PerformancePreset` is on and trims the sun and lamp
shadows (shorter range, a bit softer, fewer tiny objects casting them) for roughly 2 ms back per frame. Since 1.2 two small
terrain shortcuts (`IsoHeightTaps`, `ParallaxLite`) are on too and change the picture slightly. If you'd rather have the
full 4.4.1 picture, switch them off on the menu's Performance page. Your own settings are never touched.

<a id="why-nvgx-exists"></a>
![Why NVGX exists](docs/images/headers/why-nvgx-exists.png)

Full credit goes to everyone who has worked on NVR and pushed it as far as it has gone. NVGX wouldn't exist without them.

I started it because the other forks weren't after what I wanted. They tend to pile features in without much profiling, or
without asking whether a feature is worth what it costs. With an aging renderer and an engine this old, I'd rather measure
first.

It began as a test of how far I could push performance in the extender. Over a few weeks it turned into my own benchmarking
and testing playground: fixing annoyances, trying out new effects, and adding things I felt the game
was missing.

Compatibility mattered just as much. Having to remake your whole preset is one of the biggest reasons not to switch, so any
NVR preset should work in NVGX without breaking. Every addition was built to stay compatible and configurable, with a full
set of options for preset makers and for anyone who just wants to change how their game looks.

To bring an old preset up to date there is a drag-and-drop converter in `tools\PresetConvert`. It keeps your values,
renames what NVGX renamed, lists what NVGX does not use, and keeps your original files, marked `.original` when it converts a folder in place.

<a id="whats-changed"></a>
![What's changed](docs/images/headers/whats-changed.png)

Each version's changes are in [CHANGELOG.md](CHANGELOG.md), newest first. In short, 2.0 is faster, adds a pile of new
looks that stay off until you switch them on (volumetric clouds, distant lightning, physical sky, fog, TAA and more) with
a switch for each on the New features page, and fixes PBR changing brightness as you turn the camera.

2.1 adds a see-through mode for the menu (press Home to watch the picture change while you edit), an "Add NVR
settings" button and proper controls in the preset editor, and fixes metal objects blinking in PBR mode 2.

3.0 renames the project to NVGX and turns the snow effects on by default. It also adds a Sky colours page (presets can
set the sky and light colours instead of the weather), puddles and wet surfaces in rain, and location presets for each
time of day.

3.1 adds a reworked sandstorm with sand piling up and
storm sounds, blood in snow and on your weapon, a skin shader, rain wetness on people, sunlight through grass, more
cloud options, mist and deep snow trails. The new looks are off by default, and several haven't been confirmed in game.
One speed-up (`SkipRedundantConstants`) is now on by default.
The menu and the shader compile screen also have a new western look you can recolour, and Save now writes preset-controlled
settings into the preset `.ini` that applies where you are. Neither has been confirmed in game.

3.1.1 slows the volumetric clouds down to a gentle drift. They used to cross the sky at 30 to 120 m/s.

<a id="how-to-use-it"></a>
![How to use it](docs/images/headers/how-to-use-it.png)

The [user guide](docs/USER_GUIDE.md) covers every feature in plain language: what it does, where it is in the
menu, whether it's on by default, and how to make your own location, weather and time-of-day presets.

<a id="bugs-ideas-and-questions"></a>
![Bugs, ideas and questions](docs/images/headers/bugs-ideas-and-questions.png)

Bug reports, feature requests or anything else go to the Discord: https://discord.gg/sThTxBRNxm

<a id="31-against-441-and-boutique"></a>
![3.1 against 4.4.1 and Boutique](docs/images/headers/readme-31-against-441-and-boutique.png)

I ran the unmodified New Vegas Reloaded 4.4.1, the unmodified Boutique fork and a 3.1 development build overnight on 4
Dec 2026: same save, settings toml and route, 3 rounds each, on a Ryzen 7 9800X3D and RX 7900 XTX at 2560x1440 with
native D3D9, A Blue Moon 2.0 and clear weather. Average FPS:

| Spot | Time | Original 4.4.1 | Boutique | 3.1 | 3.1 vs 4.4.1 | 3.1 vs Boutique |
|---|---|---|---|---|---|---|
| Mojave Outpost (save spot) | noon | 39.0 | 40.3 | 51.4 | +32% | +28% |
| Mojave Outpost (save spot) | night | 38.4 | 39.0 | 50.9 | +33% | +31% |
| Primm | noon | 29.6 | 31.7 | 42.2 | +43% | +33% |
| Primm | night | 30.5 | 31.4 | 43.1 | +41% | +37% |
| The Strip | noon | 70.3 | 75.7 | 87.0 | +24% | +15% |
| The Strip | night | 68.0 | 69.9 | 91.2 | +34% | +31% |
| Freeside street | noon | 53.9 | 51.9 | 64.4 | +19% | +24% |
| Freeside street | night | 51.1 | 53.8 | 66.0 | +29% | +23% |
| Camp Golf | noon | 40.2 | 43.3 | 52.8 | +31% | +22% |
| Camp Golf | night | 38.8 | 39.6 | 53.8 | +39% | +36% |
| Tops casino | - | 21.2 | 29.1 | 52.4 | +147% | +80% |
| Lucky 38 casino floor | - | 35.4 | 60.9 | 83.3 | +135% | +37% |

| Across all 12 tests | Original 4.4.1 | Boutique | 3.1 |
|---|---|---|---|
| Average FPS | 43.0 | 47.2 | 61.5 |
| Average 1% low FPS | 29.5 | 32.6 | 43.4 |
| NVR effects GPU time | 11.6 ms | 8.7 ms | 6.0 ms |
| Tests averaging 60 FPS or more | 2 | 3 | 5 |

3.1 was fastest in all 12 tests, about 43% over 4.4.1 and 30% over Boutique on average. Outdoors the main saving is in
the shadow maps (1.9 ms of GPU time against 5.0 ms in the other two). In the casinos, 4.4.1 spent 14 to 17 ms of CPU time
in NVR and 3.1 under 2 ms. It still doesn't hold 60 FPS everywhere on this PC: Primm sits around 42 FPS.

**This is not a same-picture comparison.** 3.1 ran with `PerformancePreset` (smaller, shorter sun and lamp shadows) and
`ParallaxLite` on, and it also ran effects the other two don't have, such as TAA, volumetric clouds and AmbientLight. I
didn't compare picture quality or measure how much of the lead each setting gives.

Other limits: one PC; no rain, snow or sandstorm; some 4.4.1 and Boutique rounds differ by up to 12.5 FPS at the same
spot; and the casino tests that switch effects on and off failed their own check, so there are no per-effect costs
indoors.

<a id="20-against-boutique"></a>
![2.0 against Boutique](docs/images/headers/20-against-boutique.png)

I ran the unmodified Boutique fork and this build on the same save, settings and test script at 17 spots, 3 runs each
(28 Nov 2026, RX 7900 XTX, no DXVK). "Stock switch" is this build with `Compat.OriginalBehaviour = true`, which turns off
the added features and the Boutique performance work. Average FPS:

| Spot | Time | Boutique | 2.0 | 2.0 stock switch | 2.0 vs Boutique |
|---|---|---|---|---|---|
| Mojave Outpost (save spot) | noon | 54.4 | 68.5 | 65.5 | +14.1 (+26%) |
| Mojave Outpost (save spot) | night | 52.3 | 67.1 | 66.5 | +14.9 (+28%) |
| Freeside street | noon | 76.9 | 95.9 | 96.2 | +19.0 (+25%) |
| Freeside street | night | 66.1 | 92.9 | 92.5 | +26.8 (+41%) |
| The Strip | noon | 108.0 | 119.9 | 121.7 | +11.9 (+11%) |
| The Strip | night | 102.4 | 117.7 | 118.6 | +15.3 (+15%) |
| Desert A | noon | 71.9 | 113.8 | 112.1 | +41.9 (+58%) |
| Desert A | night | 75.2 | 120.7 | 122.7 | +45.5 (+61%) |
| Desert B | noon | 65.7 | 141.0 | 129.6 | +75.4 (+115%) |
| Desert B | night | 66.1 | 144.6 | 135.6 | +78.4 (+119%) |
| Desert C | noon | 81.8 | 116.2 | 104.5 | +34.3 (+42%) |
| Desert C | night | 82.8 | 116.4 | 108.0 | +33.6 (+41%) |
| Sierra Madre fountain | noon | 242.6 | 206.3 | 191.1 | -36.3 (-15%) |
| Sierra Madre fountain | night | 108.2 | 155.5 | 155.3 | +47.3 (+44%) |
| Lucky 38 casino floor | - | 53.0 | 73.0 | 58.8 | +19.9 (+38%) |
| Tops casino | - | 39.2 | 55.3 | 49.0 | +16.1 (+41%) |
| Gomorrah | - | 46.7 | 59.1 | 53.6 | +12.4 (+27%) |

That's +27.7 FPS on average (+42%). The one place it's slower is the Sierra Madre fountain at noon, where Boutique already
runs 243 FPS. Run-to-run spread stayed smaller than the gap between builds at every spot. Every run, min/max FPS and the
GPU profiler numbers are in the [full benchmark sheet](https://docs.google.com/spreadsheets/d/18Br7M_73E9W87thd2yU10Rmup6kSgJCXjlkuSocDEVI/edit?gid=0#gid=0).

<a id="the-door-freeze-is-gone"></a>
![The door freeze is gone](docs/images/headers/the-door-freeze-is-gone.png)

This was the big one for me. Cartographer sets NVR's values with scripts every time you change cells, and each of those
calls rebuilt NVR's whole settings table. On my setup at Mojave Outpost that was 95 rebuilds per door, over a full second of frozen
game!

Now script calls get batched into one rebuild per frame, and better still, Cartographer's job is built right into the DLL.
Location presets get applied during the loading screen instead of after you're already standing in the room.

| | Before | After |
|---|---|---|
| Script settings calls (`BatchScriptSettings`) | 95 reloads, 1060-1100 ms, worst frame ~1100 ms | 1 reload, 11-13 ms, worst frame 45-52 ms |
| Built-in Locations (no Cartographer.esp) | worst frame 45-52 ms | worst frame ~34 ms, no frame over 50 ms |
| Locations apply, faster lookups | 26.8 ms, worst frame at WastelandNV 222 ms | 7.7-12 ms, worst frame ~34 ms |

Your Cartographer preset mods (Mojave Nights NVR and friends) keep working, since the DLL reads the same
`Data\Config\Cartographer` files. Locations runs
automatically; if `Cartographer.esp` is enabled, NVGX leaves locations to it, so disable the ESP. More on that in
[docs/REQUIREMENTS.md](docs/REQUIREMENTS.md).

<a id="faster-frames"></a>
![Faster frames](docs/images/headers/faster-frames.png)

Most of the per-frame savings come from the **UNOFFICIAL Boutique fork by CountessAshe and Winston**, which this build sits
on top of. They measured it on a GTX 1070 at 1440p with 4.4.1's default settings:

| Scene | 4.4.1 | Boutique |
|---|---|---|
| Lamp-lit casino interior | 24.7 ms (40.5 FPS) | 15.8 ms (63.1 FPS) |
| Desert at noon | 27.8 ms (36.0 FPS) | 19.7 ms (50.7 FPS) |

What each of their changes does is in [docs/UNOFFICIAL-4.4.1-BOUTIQUE.md](docs/UNOFFICIAL-4.4.1-BOUTIQUE.md).

On top of that I added a few sun shadow tricks. `PartialShadowAtlasUpdate` and `SharedShadowWalk` keep the same picture
and are always on. `SpreadLod` spreads the far shadow update out so you don't get a spike every 4th frame, and it comes
with the preset. I haven't measured them one by one yet, so I'm not putting numbers on them.

And the preset: on my RX 7900 XTX it took NVR's own GPU time from about **6.2 to 4.0 ms** per frame in the Wasteland. That's
one card in one area, so if you benchmark it on yours, I'd love to see the results!

New in 1.2, measured on my RX 7900 XTX with DXVK in the Wasteland (Mojave Outpost), flipping one setting on and off in
the same spot:

| | Off | On |
|---|---|---|
| Built-in occlusion culling | 22.00 ms (45.5 FPS) | 19.68 ms (50.8 FPS), about +12% FPS |
| Terrain `SkipEmptyLayers` | 21.74 ms | 21.57 ms, -0.18 ms |
| `IsoHeightTaps` | 18.37 ms | 18.64 ms, no measurable gain |
| `ParallaxLite` | 19.45 ms | 19.36 ms, about -0.1 ms (noise level) |
| `HiddenObjectCulling` | | no measurable difference outdoors |

**Your mileage may vary.** I tested these quickly, in one or two spots, on one PC, not across lots of cells. How much you
get depends on the cell, your GPU and CPU and your settings, and some of these didn't show a gain where I tested them.
Interiors and the Strip/Freeside weren't measured for the 1.2 features at all.

Everything I've measured, with where and how, lives in [docs/OPTIMIZATIONS.md](docs/OPTIMIZATIONS.md). If I didn't
measure something, it says so.

<a id="dxvk-optional-but-wow"></a>
![DXVK (optional, but wow)](docs/images/headers/dxvk-optional-but-wow.png)

Honestly, the biggest jump on my PC wasn't NVR at all. Swapping AMD's D3D9 driver for DXVK took me from 52-56 FPS to about
130 in the same build, because the native driver was choking on draw calls. NVR's own passes cost 2.4-4 ms either way.

It's included in [`DXVK (optional)/`](DXVK%20(optional)), the unmodified official DXVK 3.1.1 with its license. You need a
GPU with Vulkan 1.3, and I've only tried it on my AMD card. If the game won't start or something looks off, delete the two
files and you're back to normal.

My `dxvk.conf` makes the launcher report the same AMD GPU as the game. DXVK only does that for `FalloutNV.exe` on its own,
so the launcher saw your real card and could pick different settings.

<a id="install"></a>
![Install](docs/images/headers/install.png)

Grab the zip from [Releases](https://github.com/Jyggalag999/Jyggs-Vibe-code-Slop-Optimization-Edition/releases). It's
the whole thing, DLL, shaders and textures, so you don't need the official NVR files. Install it like any other mod with
your mod manager (or unzip it into `Data`), and disable or remove any other NVR, including older versions of this fork. The zip has `NVGX.dll` and a small
`NewVegasReloaded.dll` of its own, so installing over an old NVR replaces its DLL. If a real NVR DLL still wins, NVGX
shows a message and closes the game. The End
key opens the menu and Delete opens the Locations window; both can be changed on the menu's Keybinds page.

**The first launch is slow.** The first time you start the game (and after an update that changes shaders), NVR compiles
all its shaders, which can take 3 minutes or more before the main menu shows up. The game isn't frozen, so let it
finish. Later launches load the saved shaders and start at normal speed. Changing a setting that alters shader
code (PBR mode, Terrain blending or variation, Physical sky, Skin shader, Sunlight through grass, Rain wetness on
people, Blood on your weapon and hands) compiles the affected shaders again on the next start.

Updating from NVR or an older version of this fork? There is nothing to rename. NVGX uses the same
`NewVegasReloaded.dll.toml` and the same `Data\Shaders\NewVegasReloaded` folder, so your settings, preset mods and shader
addons keep working. The zip doesn't include a toml; on a fresh install the settings come from the defaults.

The `NewVegasReloaded.dll` in the zip is not New Vegas Reloaded and has none of its code. It only lets mods that check
for NVR see NVGX, so keep it.

**The shader cache clears itself after an update.** On the first launch with a new version, the DLL deletes the old
compiled shaders and builds them again, so that launch is slow once. If the picture still looks wrong after an update,
you can delete the two `Cache` folders by hand: `Data\Shaders\NewVegasReloaded\Shaders\Cache` and
`Data\Shaders\NewVegasReloaded\Effects\Cache`. On MO2 they usually sit in Overwrite or inside the NVR mod folder, so
check both.

For DXVK, grab the separate DXVK zip from the same release and copy `d3d9.dll` and `dxvk.conf` next to `FalloutNV.exe`.

**Preset not kicking in?** If you ran an earlier build of this fork, your toml might already say
`PerformancePreset = false`. Flip it on in the menu and it sticks.

**Can I use it with the official NVR or the Boutique build?** Not at the same time. NVGX replaces them.

**Game won't reach the main menu?** Since 1.1 you get a popup if the defaults toml or the shader folder is missing, which
means only part of the zip got installed. If it still won't start, set `StartupLog = true` under `[_Main.Main.Profiler]` in
`NewVegasReloaded.dll.toml` and send me `NVGX.log` and your `CrashLogger.log`. The last `[Startup]` line shows
where it stopped.

<a id="compile-it-yourself"></a>
![Compile it yourself](docs/images/headers/compile-it-yourself.png)

You'll want Windows, Visual Studio 2019 (Build Tools is fine) with the C++ x86 toolset and Windows SDK, and git. Run these
from a "Developer Command Prompt for VS 2019":

```powershell
git clone --recurse-submodules https://github.com/Jyggalag999/Jyggs-Vibe-code-Slop-Optimization-Edition.git
cd Jyggs-Vibe-code-Slop-Optimization-Edition
msbuild TESReloaded.sln -t:Restore -p:RestorePackagesConfig=true
msbuild TESReloaded.sln -target:NewVegasReloaded /property:Configuration=Release /property:Platform=x86 -m
```

The first msbuild line grabs the D3DX9 NuGet package, and `toml11` comes in as a submodule. You end up with
`NewVegasReloaded\Release\NVGX.dll` and `NVGXCompat\Release\NewVegasReloaded.dll` (the project and folder keep the
upstream name). The defaults file is `resource\NewVegasReloaded.dll.defaults.toml`, and
`build.bat "NewVegasReloaded" "C:/DeployFolder/"` does the build and copies everything to a folder for you.

<a id="credits-and-license"></a>
![Credits and license](docs/images/headers/credits-and-license.png)

This is **not** an official NVR build, and the NVR / TESReloaded team has nothing to do with it. Please don't ask them for
help with it, open an issue here instead!

All the real heavy lifting is theirs: New Vegas Reloaded / TESReloaded by Alessio Tamburini (Alenet), maintained by Llde,
with the NVR team and everyone in [License.md](License.md), and the 4.4.1 release by pr0bability. The performance base is
CountessAshe and Winston's Boutique fork, itself a port of
[NVR UNOFFICIAL Optimized](https://github.com/adeesababa/NVR-Unofficial-Optimized). [WallSoGB](https://github.com/WallSoGB)'s
IDA database made the engine digging possible. [DXVK](https://github.com/doitsujin/dxvk) is by Philip Rebohle and
contributors (zlib/libpng license, see `DXVK (optional)/LICENSE-DXVK.txt`). Most of the 2.0 looks come from the NVR fork
NVR Unofficial Optimized (p84) and from Vegas Shaders by adeesababa, the lightning bolts are made from the Resource Boy
lightning pack, and the thunder, wind and snow step sounds are CC0 recordings; the details are in
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). Dear ImGui, toml11 and the rest of `lib/` keep their own licenses.

Thanks to Sneeze for the textures he has provided for NVGX.

Same license as the original: GPL-3.0 with the extra terms in [License.md](License.md), provided as is. Builds have to keep
a custom name and can't be sold.

The original NVR 4.4.1 / Boutique readme is still here: [docs/README-NVR-441-and-Boutique.md](docs/README-NVR-441-and-Boutique.md).
