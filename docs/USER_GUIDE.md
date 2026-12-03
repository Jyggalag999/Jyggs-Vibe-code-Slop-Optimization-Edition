# User guide

This is the plain-language guide to what NVGX (New Vegas Graphics Extender) adds on top of New Vegas Reloaded 4.4.1: what each feature
does, where it lives in the menu, whether it's on out of the box, and how to use it when you're making your own
presets. You don't need to read code for any of it.

If you only want the short version: install it and play. The defaults put performance first, so you get better FPS and
may see slightly lower visual quality, mostly in shadows. You can change that on the Performance page. Most of the new
looks are off until you switch them on.

## Index

1. [The basics](#1-the-basics)
   - [First launch](#first-launch)
   - [Updating](#updating)
   - [Opening the menu and saving](#opening-the-menu-and-saving)
   - [How the menu is laid out](#how-the-menu-is-laid-out)
   - [Your settings file](#your-settings-file)
   - [The Stock NVR switch](#the-stock-nvr-switch)
   - [What's on and off by default](#whats-on-and-off-by-default)
2. [Menu tools](#2-menu-tools)
   - [See-through edit mode](#see-through-edit-mode)
   - [Keybinds page](#keybinds-page)
   - [Style page](#style-page)
3. [Performance](#3-performance)
   - [Performance preset](#performance-preset)
   - [Same-picture speed-ups](#same-picture-speed-ups)
   - [Speed-ups that change the picture a little](#speed-ups-that-change-the-picture-a-little)
   - [Occlusion culling](#occlusion-culling)
   - [Profiler and logs](#profiler-and-logs)
4. [Locations (built-in Cartographer)](#4-locations-built-in-cartographer)
   - [When it runs](#when-it-runs)
   - [How a preset gets picked](#how-a-preset-gets-picked)
   - [The Locations window](#the-locations-window)
   - [Preset editor](#preset-editor)
5. [Weather presets and time of day](#5-weather-presets-and-time-of-day)
   - [Weather page](#weather-page)
   - [Weather presets](#weather-presets)
   - [Time slots (Dawn, Day, Dusk, Night)](#time-slots-dawn-day-dusk-night)
   - [Time slots for a location](#time-slots-for-a-location)
   - [Forcing weather](#forcing-weather)
6. [Sky and sun](#6-sky-and-sun)
   - [Sky colours](#sky-colours)
   - [Sky tint](#sky-tint)
   - [Physical sky](#physical-sky)
   - [Sky dither](#sky-dither)
   - [Sun page and smooth sun shadows](#sun-page-and-smooth-sun-shadows)
7. [Clouds and storms](#7-clouds-and-storms)
   - [Volumetric clouds](#volumetric-clouds)
   - [Cloud looks](#cloud-looks)
   - [Cloud shadows and reflections](#cloud-shadows-and-reflections)
   - [Lightning](#lightning)
   - [Sandstorm](#sandstorm)
8. [Rain, snow and ice](#8-rain-snow-and-ice)
   - [Wet surfaces and puddles](#wet-surfaces-and-puddles)
   - [Snow detection](#snow-detection)
   - [Snow on the ground](#snow-on-the-ground)
   - [Snow on the lens](#snow-on-the-lens)
   - [Icy water](#icy-water)
9. [Light, fog and atmosphere](#9-light-fog-and-atmosphere)
   - [Volumetric fog and the modern fog model](#volumetric-fog-and-the-modern-fog-model)
   - [Volumetric light](#volumetric-light)
   - [Ambient light](#ambient-light)
   - [Heat haze](#heat-haze)
   - [Bloom look](#bloom-look)
10. [Colour and tone](#10-colour-and-tone)
   - [LUT colour grading](#lut-colour-grading)
   - [Tonemapping additions](#tonemapping-additions)
   - [Temporal anti-aliasing (TAA)](#temporal-anti-aliasing-taa)
11. [Ground and materials](#11-ground-and-materials)
    - [Terrain variation and blending](#terrain-variation-and-blending)
    - [PBR modes](#pbr-modes)
12. [Weapon scopes](#12-weapon-scopes)
    - [B42 Optics scopes](#b42-optics-scopes)
13. [Making presets: a walkthrough](#13-making-presets-a-walkthrough)
14. [Troubleshooting](#14-troubleshooting)
15. [Bug reports, ideas and help](#15-bug-reports-ideas-and-help)

## 1. The basics

### First launch

**The first launch is slow.** The first time you start the game (and after an update that changes shaders), NVR compiles
all its shaders, which can take 3 minutes or more before the main menu shows up. The game isn't frozen, so let it
finish. A black screen with a progress bar and a shader count shows how far it is. Later launches load the saved
shaders and start at normal speed. Changing a setting that alters shader
code (PBR mode, Terrain blending or variation, Physical sky) compiles the affected shaders again on the next start.

### Updating

You don't need to clear the shader cache yourself anymore. The first time you start the game with a new version, the
DLL deletes the old compiled shaders and compiles them again, so that launch is slow once (see First launch). If
something still looks off after an update, deleting the two `Cache` folders by hand still works:
`Data\Shaders\NewVegasReloaded\Shaders\Cache` and `Data\Shaders\NewVegasReloaded\Effects\Cache`. On MO2 they
usually sit in Overwrite or inside the NVR mod folder, so check both. Keep your own `NewVegasReloaded.dll.toml` when you update (see Your settings file).

### Opening the menu and saving

- **End** opens and closes the settings menu.
- **Delete** opens and closes the Locations window (preset manager).
- Changes show up right away, but they're only kept if you **save**: press **Enter** with the menu open, or click
  Save in the menu's top bar. Revert (top bar) throws away what you changed since the last save.
- All keys can be changed on the [Keybinds page](#keybinds-page).

You can type in the menu: the search box, number boxes and preset names all take keyboard input. While the menu is
open, script hotkeys are blocked, and keys that a script has disabled (such as 1 to 9) still work in the menu.

### How the menu is laid out

- **Top bar**: search (finds any setting by name), Save and Revert.
- **Left sidebar**: every effect and setting group from your settings file (Shaders, Main, and so on), each with an
  on/off switch where it has one. At the bottom are the pinned pages: **Performance, Locations, Sun, Weather,
  Keybinds, Style**.
- **New features** page: one switch for everything this build adds, split into four tabs: **Look, Effects, PBR,
  Performance**. Each row has a short description, roughly what it costs, a link to its settings page, and a
  "restart" badge when the game has to be restarted for it to take effect. There are also All on / All off
  buttons.

Every number setting has a slider plus a box you can type an exact value into. Hover over anything for a tooltip
explaining it.

### Your settings file

Your settings live in `NewVegasReloaded.dll.toml` (in `Data\nvse\plugins`). The game creates it on first start
from `NewVegasReloaded.dll.defaults.toml`. The file keeps NVR's name, so a toml from NVR, an older version of this fork or a preset mod works as it is. When you update the build, keep your own toml: new settings get their
default automatically, and nothing you set gets overwritten.

### The Stock NVR switch

`Compat.OriginalBehaviour` (on the New features page, "Stock NVR") forces off every feature and performance change
this build adds, whatever their own switches say. Use it to compare against plain NVR or to rule this build out
when something looks wrong. Restart the game after flipping it to be safe.

### What's on and off by default

**On by default** (same picture, just faster): all the same-picture speed-ups, occlusion culling, batched script
settings, smooth sun shadows.

**On by default, only while it rains or snows**: wet surfaces and puddles, snow detection, falling snow, snow on
the ground with drifts and footprints, and snow on the lens (see [section 8](#8-rain-snow-and-ice)).

**On by default, changes the picture slightly**: the Performance preset (shorter, softer sun and lamp shadows),
IsoHeightTaps, ParallaxLite, HiddenObjectCulling. Switch them off on the Performance page if you want the exact
4.4.1 picture.

**On by default**: Locations (built-in Cartographer), which only changes anything where preset files apply.

**Off by default**: everything else in this guide, including weather presets, time slots, sky colours,
physical sky, volumetric clouds, lightning, volumetric fog's modern model, volumetric light, ambient light, heat
haze, sandstorm, TAA, LUT, terrain variation/blending and the PBR modes.

## 2. Menu tools

### See-through edit mode

**Where:** press **Home** while the menu is open. **Default:** available, opacity 0.1.

The menu's backgrounds turn almost clear so you can watch the picture change while you drag sliders. Text and
controls stay solid with a dark shadow so they're readable over a bright sky. Press Home again to go back. The
opacity is `EditOpacity` on the Style page.

**Use it for:** tuning colours, fog or sky without closing the menu after every change.

### Keybinds page

**Where:** sidebar, Keybinds.

Rebind any hotkey (menu, Locations window, save, see-through mode, screenshot, occlusion toggle and so on). Click a
binding, press the new key. Clear removes it, Reset goes back to the default. You get a warning when two actions
share a key.

### Style page

**Where:** sidebar, Style.

Pick the menu's colours: accent (checkmarks, sliders, highlights and the menu title), background, panels, input
fields and text, plus the mouse cursor colour. Changes show live.

## 3. Performance

### Performance preset

**Where:** Performance page, `PerformancePreset`. **Default: on.**

Trades a little shadow quality for about 2 ms per frame: sun shadows reach a bit less far and are slightly softer,
fewer tiny objects cast them, and lamp shadows are trimmed the same way. It never touches your own toml values;
the preset's values sit on top while it's on.

Rows the preset controls show a **PRESET** badge. You can still edit them: your edit is saved under
`_Preset.Performance` in your toml, and Reset takes the row back to the preset's value. Turn the preset off and
you're back to your own values.

### Same-picture speed-ups

**Where:** Performance page (also New features > Performance). **Default: all on.**

These make NVR do the same work with less waste. The picture stays the same (or the same up to rounding). You
normally never need to touch them; they're switchable only so you can rule them out if something looks off.

| Setting | What it does |
|---|---|
| FrameChain | Effects pass the image along instead of copying the whole frame after each one. |
| ChainUsesGameTexture | Reuses the game's own HDR image as one of the working buffers (one copy fewer). |
| SlimDepthBuffer | Stores depth more compactly so effects read half as much. Restart to change. |
| DedicatedAO | Ambient occlusion gets its own small buffers and does both passes in one. |
| CompositeFog | Sun-shadow and AO blending happen inside the fog pass, two passes fewer. |
| MergedPointShadows | All twelve lamp shadows are worked out in one pass. |
| CubeMapFaceCulling | Lamp shadow maps skip objects that can't reach a given side. |
| SkipUnusedCubeMap | The 12th lamp shadow map, which nothing reads, isn't drawn. |
| CubeMapCameraCulling | Lamp shadow map sides no pixel on screen can see aren't drawn. |
| PartialShadowAtlasUpdate | On frames where the far sun shadow isn't redrawn, it isn't re-processed either. |
| SharedShadowWalk | Sun shadow cascades share one pass over the scene. |
| BatchScriptSettings | Scripts that set lots of NVR values on a cell change cost one settings rebuild per frame instead of one per value. This is what fixed the door freeze. |
| DedicatedGodRays | God rays get their own half-size buffers, no copies. |
| SkipEmptyLayers | Terrain texture layers that add nothing are skipped. |
| BatchBoneUploads | NPC and creature bones go to the GPU in one call per mesh part. Restart to change. |
| SkipRedundantConstants | Off by default. Skips sending shader values the GPU already has. |

### Speed-ups that change the picture a little

**Where:** Performance page (also New features > Performance).

| Setting | Default | What it does |
|---|---|---|
| IsoHeightTaps | on | Cheaper terrain parallax lookups. Slightly more shimmer at grazing angles. |
| ParallaxLite | on | Fewer parallax steps and shadow samples on terrain and objects. |
| HiddenObjectCulling | on | Skips extra lamp passes for objects that weren't visible a few frames ago. They can show up a frame or two late when you spin around fast. |
| PortalLightPriority | off | In interiors, shadow-casting lamp slots go to lamps in rooms you can actually see. |
| PortalCullUnshadowed | off | Needs PortalLightPriority. Lamps behind walls also drop out of the unshadowed lights. |
| StaggeredSunShadows | off | Redraws the middle and far sun shadows less often. Distant shadows can lag behind. |
| No parallax shadows at night (New features > Performance) | off | Drops parallax self-shadows in the dark for about 1 ms back at night. Same as setting `Terrain.Parallax ShadowsAtNight = false`. |

### Occlusion culling

**Where:** sidebar, Main > Main > Occlusion. **Default: on.**

Built in from Conor's Occlusion Culling plugin, so you don't need that plugin separately (don't run both). Objects,
land, grass, trees, NPCs and doors that are completely hidden behind something else aren't drawn. Objects that
carry particle effects (dust, smoke) are never hidden, so they don't blink. About +12% FPS where it was measured.

`MaxQueriesPerFrame` and `MaxAnswerAge` tune how fast it reacts. `AnimThrottle` (off) updates the bones of
far-away hidden NPCs every other frame.

### Profiler and logs

**Where:** sidebar, Main > Main > Profiler. **Default: all off.**

- `Enabled`: writes the GPU cost of every effect and shadow pass to `NVGX.log` every few seconds.
- `WorldBreakdown`: adds a per-category split (terrain, objects, grass, water and so on).
- `CellChangeTiming`: logs how the 300 frames after each cell change went.
- `StartupLog`: logs every startup step. Turn this on if the game won't reach the main menu.

## 4. Locations (built-in Cartographer)

This is Cartographer's job done inside the DLL: different NVR settings per cell, worldspace and weather, applied
during the loading screen instead of after you arrive. It reads the same files Cartographer does
(`Data\Config\Cartographer\`), so Cartographer preset mods like Mojave Nights NVR keep working.

### When it runs

It runs on its own and has no switch. The one exception is `Cartographer.esp`: if it's enabled, NVGX leaves
locations to it and the menu tells you why. Disable the ESP to use the built-in version. Its settings are under
sidebar > Locations (or Main > Main > Locations).

You don't need Cartographer, JIP, JohnnyGuitar, ShowOff or the KEYWORDS framework for this. Keywords in
`Data\KEYWORDS\*.ini` are read directly. With no preset mod installed at all, it still works: the preset editor
creates the folders and files the first time you save.

Other settings on that page:
- `BlendSeconds`: how long values take to blend when presets change without a load (menu edits, reload). 0 = instant.
- `BlendHz`: how often a blend writes values per second.
- `PresetEditor`: shows the Presets tab in the Locations window.

### How a preset gets picked

Presets are plain `.ini` files in `Data\Config\Cartographer\NVRPresets\` (plus `LightingPresets`, `FogPresets` and
`GameSettingsPresets` for the other features). Each preset only lists the settings it wants to change.

For the cell you're in, presets are stacked in this order, and **later ones win** when they set the same value:

1. The default: `Exterior` or `Interior` from `NVR.ini`.
2. Presets given by the cell's keywords (from `Data\KEYWORDS`).
3. Overrides listed for that exact cell or worldspace in `NVR.ini` `[Overrides]`.
4. Weather presets (outside only, see [section 5](#weather-presets)).
5. Time-slot presets (see [Time slots](#time-slots-dawn-day-dusk-night)).

**Companion presets:** a preset named `Name+Anything` always comes along right after `Name`, wherever `Name` is
used. Handy for splitting a big preset into parts.

When no preset sets a value any more (you walk from a preset area to one without), your own value from the toml
comes back.

### The Locations window

**Where:** press **Delete**.

- **Current location** tab: where you are, its keywords, which preset files decide it, and what each feature
  ended up applying. Each file has an Open button that jumps to it in the editor.
- **Presets** tab: the preset manager (below).
- **Reload**: re-reads all preset files from disk, so you can edit them in a text editor and see the result
  without restarting.

### Preset editor

**Where:** Locations window > Presets. **Default: shown** (`PresetEditor`).

- Create, duplicate, rename, delete and edit preset files.
- **Used by** lists every location that uses the preset, with a **Go** button that teleports you there.
- NVR settings get proper controls: checkboxes for on/off, number boxes for whole numbers, sliders for decimals,
  and the setting's description as a tooltip.
- **Add NVR settings...**: pick an effect from a searchable list and add some or all of its settings with their
  current values. This is the easiest way to start a preset: set things up in the menu, then add them here.

## 5. Weather presets and time of day

### Weather page

**Where:** sidebar, Weather.

Everything about weathers in one place. Top: the current weather and shortcuts to the effects you'd usually set per
weather. **Weathers** tab: every weather in your load order on the left (filterable; the current one is
highlighted), and tools for the picked one on the right. **Settings** tab: the weather preset settings below.

- **Force this weather**: switches the sky to that weather right now, so you see what you're editing.
- **Save NVR preset for this weather**: writes `Weather_<weather ID>.ini` with the NVR values that differ from the
  presets below it.
- **Only in <worldspace>**: saves `Weather_<ID>@<worldspace>` instead, used only in that worldspace (rain in Zion
  can look different from rain in the Mojave).
- **Open preset**: opens the file in the preset editor.
- **Dump weathers** (Locations window): writes `Data\KEYWORDS\NVR_Weathers.ini` listing every weather, grouped by
  plugin. Re-running it only adds new ones and never touches your edits.

### Weather presets

**Where:** Weather page > Settings, `WeatherPresets.Enabled`. **Default: off.** Needs Locations, so `Cartographer.esp` must be disabled.

Outside, the NVR preset `Weather_<weather editor ID>` is added on top of the location presets, so it wins. The
values blend along with the game's own weather transition (`FollowGameTransition`, on), or over `BlendSeconds` if
you turn that off. On/off switches flip at the start of the blend.

**Use it for:** a darker, greyer picture in rain, stronger fog in a dust storm, warmer grading on clear days.

### Time slots (Dawn, Day, Dusk, Night)

**Where:** Weather page > Settings, `TimeSlots`. **Default: off.** Weather slot files need weather presets on; location slot files (below) do not.

With this on, NVR values also follow the time of day. You make presets named `Weather_<ID>_Dawn`, `_Day`, `_Dusk`
and `_Night` (plus `_Midday` and `_LateNight` if you set those slots), and values blend smoothly from the middle of
one slot to the middle of the next. A weather with no slot files looks exactly as if this were off.

Slot start hours are `DawnStart`, `DayStart`, `DuskStart` and `NightStart`. Left at -1 they follow the climate's
sunrise and sunset times. `MiddayStart` and `LateNightStart` add the optional extra slots.

**Saving a slot preset:** force the weather, pick a slot in the slot picker next to the Save button (the picture
shows that slot's values while the menu is open), change what you want, then Save. "Plain" saves the weather's
own file without a slot. "Time of day" is the normal view and has nothing to save.

#### Time slots for a location

Locations can have their own slots too. For a location preset called `MojaveExt`, make `MojaveExt_Dawn`,
`MojaveExt_Day`, `MojaveExt_Dusk` and `MojaveExt_Night` (plus `_Midday` and `_LateNight` if you set those slots).
Each file only needs the values that change. Use it for things like a pink 7 AM, a blue 10 AM and a warm 19:00 in
one place, without making a file for every weather.

- **Order:** a location slot file sits right above its own preset and under the weather presets. So
  `MojaveExt`, then `MojaveExt_Dawn`, then `Weather_<ID>`, then `Weather_<ID>_Dawn`. A weather that has its own files
  still wins, so a rainy dawn stays rainy.
- **Which presets get slots:** every preset that applies to the place: the default Exterior or Interior preset
  (`Interior_Night`), keyword and alias presets, and presets set under `[Overrides]`.
- **Interiors and no weather:** it works in interiors (`Casino_Dusk`) and with Weather presets turned off.
- **Same switch and hours:** it uses the same `TimeSlots` switch and slot hours as above. With `TimeSlots` off, or no
  slot files, the picture is exactly as before.
- **Reserved names:** a preset whose name ends in `_Dawn`, `_Day`, `_Midday`, `_Dusk`, `_Night` or `_LateNight` is
  treated as a slot file when `TimeSlots` is on. Don't use those endings for ordinary presets.

**Saving one:** press **Delete**, open the Locations window, Current location tab, "Time slots of this location".
Pick a slot (the picture shows that slot's values while the menu is open), change values on any effect page, then
press **Save slot preset**. It writes `<your location preset>_<slot>.ini` with only the values you changed (values
that come from weather presets are not copied in). The Open button jumps to the file. The picker is the same one
as on the weather page.

### Forcing weather

**Where:** Weather page.

- **Force rain** and **Force snow** switch to a rain or snow weather from your load order, so you can build presets
  without waiting for a storm.
- **Release** hands the weather back to the game.
- **Force sandstorm** is a checkbox that shows the [Sandstorm](#sandstorm) effect outdoors in any weather. The effect has to
  be switched on.

For rain there is also a console command: `NVRForceRain 1` starts it, `NVRForceRain 0` stops it.

## 6. Sky and sun

### Sky colours

**Where:** New features > Look > Sky colours. **Default: off** (the weather's colours are used).

Normally the weather decides the outdoor colours: sky, fog, ambient light, sunlight, sun disk, stars, horizon and
the vanilla cloud layers. Turn off **Use the weather's colours** and five time tables (Sunrise, Day, High noon,
Sunset, Night) decide them instead.

- **Strength** mixes the weather's colours (0) with the tables (1). 0.2 is a gentle nudge, 1 replaces them fully.
- **Copy from current weather** fills the tables from where you're standing, so nothing changes until you edit a
  colour. The first time you use the tables they're filled this way automatically.
- `KeepLightningFlash` keeps the weather's lightning flash on top.
- Everything follows the tables: vanilla and NVR shaders, actors, grass, LOD, water, fog and clouds.
- The values blend through location, weather and time-slot presets like any other setting. For stormy colours in
  storms, put the tables in that weather's preset.

Interiors and underwater fog aren't affected, and lit windows at night still follow the weather.

**Use it for:** a signature sunset (pink, gold, violet) without editing weather records in xEdit.

### Sky tint

**Where:** New features > Look > Sky tint; values on the Sky page (`TintDay`, `TintNight`). **Default: off.**

Multiplies the sky colour by day and by night. 1/1/1 is no change. `TintKeepsBrightness` (on) changes only the
colour, not how bright the sky is. Example: 0.85/1.0/1.1 makes a daytime sky bluer.

### Physical sky

**Where:** New features > Look; settings on Sky > Physical. **Default: off.** Restart needed.

The sky colour comes from an atmosphere model (deep blue overhead, pale horizon, glow around the sun, red and gold
sunsets) instead of the weather's painted gradient. `WeatherTint` keeps some of the weather's hue, `Haze` makes the
horizon paler and warmer, `Brightness` matches it to the game sky.

### Sky dither

**Where:** New features > Look. **Default: off.** About 0.2 ms.

Adds fine noise to the sky so smooth gradients don't show bands.

### Sun page and smooth sun shadows

**Where:** sidebar, Sun.

- **Sun disk colour**: force the sun disk to a colour you pick (`SunDiskForce`), or let it take the weather's own
  sun colour (`SunDiskWeatherColor`). Can be set per weather preset.
- **Smooth sun shadows** (on): sun shadows glide as the sun moves instead of stepping every few seconds.
  `SmoothingTime` (4 s) is how long they take to catch up; 0 gives the old behaviour.

## 7. Clouds and storms

### Volumetric clouds

**Where:** New features > Effects; settings on Shaders > VolumetricClouds. **Default: off.** Experimental.

Real 3D clouds high above the ground in place of the game's flat cloud layers. They're lit by the sun and sky,
drift with the game's wind, follow the weather (fair, cloudy, rain, snow) and change smoothly when the weather does.
Rainy weathers get flat grey layers and dark storm skies.

The settings you'll touch most:
- `CoveragePleasant / Cloudy / Rainy / Snow`: how much sky is filled in each kind of weather.
- `CoverageScale`: more or less cloud than the weather gives, meant for presets.
- `CloudBase`, `Thickness`, `Density`: height, depth and how solid they are.
- `SunStrength`, `AmbientStrength`, `Brightness`: how they're lit.
- `WeatherTint`: how much they take the weather's cloud colour (orange at sunset, grey overcast).
- `Resolution`: 0 is cheapest, 1 is sharper (restart needed).
- `GameTime` (on): clouds move by the game clock, so the same save shows the same sky.

### Cloud looks

**Where:** Shaders > VolumetricClouds, `LooksEnabled`. **Default: on** (once clouds are on).

Each weather picks a cloud sky from a library (`Textures\Effects\Clouds\CloudLooks.toml`): heaped clouds in fair
weather, layered grey in rain, and so on. The pick is the same every time for the same weather and time slot, and
every look in a weather's pool comes up once before any repeats. `LookChangeHours` changes the look during a long
weather, `ForceLook` shows one look by name (for screenshots), `CirrusStrength` adds thin high cirrus.

### Cloud shadows and reflections

- `Shadows` (0.6): how much the clouds shade the ground. Only sunlight dims; lamps and ambient light don't.
- `WaterReflections` (1.0): the clouds show up in water reflections.

### Lightning

**Where:** Shaders > Lightning. **Default: off.**

Distant lightning strikes (2 km or further, never close) with ten kinds of bolt, the light they throw on the
ground and buildings, and thunder after the right sound delay. Storm cloud looks and rainy weathers bring them.

- `Rate`: how often strikes come.
- `Brightness`, `LightStrength`: how bright the bolt is and how much it lights the scene.
- `Thickness`: bolt thickness (1 = normal, 0.5 = half).
- `MinDistance`, `MaxDistance`: how near and far they land.
- `ThunderVolume`: thunder volume (needs the files in `Data\Sound\fx\NVR\Thunder`).
- `YieldToWeatherMods`: set to 1 if your weather mod (Nevada Skies and similar) brings its own lightning, so you
  don't get both.
- `ForceStrike`, `ForceStorm`: testing helpers that strike straight ahead so you can see it.

### Sandstorm

**Where:** New features > Effects. **Default: off.** Costs about 2 ms, only during a storm.

A full-screen sandstorm effect in sandstorm weathers.

## 8. Rain, snow and ice

### Wet surfaces and puddles

**Where:** Shaders > WetWorld. **Default: on**, only in rain.

In rain, every surface open to the sky gets darker and a little shiny. Ground under a roof stays dry. Puddles fill
hollows and potholes over `Increase` game hours (1) and dry over `Decrease` hours (3). They reflect the sky, the
clouds and things on screen, and rings spread where you or nearby characters step.

- `Quality`: 1 reflects the sky only, 2 adds reflections of the scene up to 100 m, 3 (default) up to 200 m.
- `WetLook`, `WetDarkening`, `WetSheen`: how strong the wet look is. `WetLook = 0` wets flat ground only.
- `PuddleDepth`: shallow puddles on flat ground in long rain. 0 keeps water in hollows only.
- `PuddleMaxRise`: how high a hollow can fill, so sidewalks stay dry.
- `FootstepRipples`: the rings from footsteps.

### Snow detection

**Where:** New features > Effects. **Default: on.**

Many weather mods mark their snow weathers as cloudy or rainy. With this on, a weather that drops snow counts as
snow, so the snow effects, puddles, heat haze and clouds follow it.

### Snow on the ground

**Where:** Shaders > SnowAccumulation. **Default: on**, only after it has been snowing.

Snow builds up over `Increase` game hours and disappears over `Decrease` hours.

- **Depth**: open ground fills first, wind piles drifts behind walls, and snow melts near lamps, fires and in the
  sun. The detail covers about 85 m around you. `Rate`, `MaxDepth`, `Drift`, `SunMelt` and `LightMelt` tune it.
- **Footprints**: you and nearby characters leave prints that fresh snow fills again. `PrintSize`, `PrintDepth` and
  `PrintFillHours` tune them. They aren't kept after a load or a trip indoors.
- **Textures**: gives the snow grain, bumps and glints, and fills narrow cracks.
- `ObjectSnow`: snow on top of cars, rocks, roofs and other things open to the sky.
- `NightBrightness`: lower it if the snow seems to glow at night.

### Snow on the lens

**Where:** New features > Effects; settings on Shaders > SnowLens. **Default: on**, only while it snows outdoors.

Flakes land on the screen, melt into drops, and frost grows in from the edges. It clears under a roof and indoors.
`Amount`, `FlakeSize`, `MeltSeconds` and `Frost` change how much you see. `Frost = 0` removes the frost.

### Icy water

**Where:** Shaders > Water > Ice. **Default: off.** Needs the Water shader on.

Outdoor water freezes over `FreezeHours` game hours of snow and thaws over `ThawHours` after it stops, with shallow
edges freezing first. It only changes the look: you still swim and wade through it. `Strength` sets how far full ice
replaces the water, and `Dusting` adds loose snow on top.

## 9. Light, fog and atmosphere

### Volumetric fog and the modern fog model

**Where:** New features > Look ("Modern fog model"); settings on Shaders > VolumetricFog. **Default: off.**

The modern model replaces the fog's look with a more physical one: sun glow in the fog, stronger colour at sunrise
and sunset, aerial perspective on distant hills. Separate settings for exteriors (`Main`) and interiors. About
0.15 ms. "Fog: read alternate preset names" lets presets written for other NVR forks set these values too.

### Volumetric light

**Where:** New features > Effects; settings on Shaders > VolumetricLight. **Default: off.** About 0.26 ms outside.

Visible light shafts and glow in the air from the sun. `Strength`, `Density` and `Anisotropy` (how much it glows
toward the sun) are the main knobs, with a separate Night section.

### Ambient light

**Where:** New features > Effects. **Default: off.** Slightly cheaper than the AO it replaces.

A half-resolution ambient light and occlusion pass (GTAO) that replaces NVR's ambient occlusion.

### Heat haze

**Where:** New features > Effects. **Default: off.** About 0.08 ms, outside in hot hours.

Shimmering air over hot ground.

### Bloom look

**Where:** New features > Look; settings on Shaders > Bloom. **Default: off.**

Extra bloom options: spread, glow boost for bright lights, and bloom in linear light.

## 10. Colour and tone

### LUT colour grading

**Where:** Shaders > Lut. **Default: off.**

A colour lookup table (LUT) applied after NVR's colouring. Pick a file from `Data\Textures\Effects\LUT`
(`neutral_32.dds` changes nothing). Formats: 3D DDS, or a strip image like a 1024x32 PNG.

- `Strength`: how much of the grade is used.
- `NightFile`, `InteriorFile`: separate LUTs for night and interiors (with the "LUT night/interior slots" switch on
  the New features Look tab). Outside, day and night blend by time of day.
- `FadeSeconds`: crossfade when the LUT changes, for example when a weather preset brings another one.
- `HDRCompat`: keeps bright highlights from clipping with a normal LUT.
- **Grade** section: an in-game grade on top of the LUT (exposure, temperature, tint, contrast, saturation,
  vibrance, fade, shadow and highlight colour). These blend through presets too.
- **Bake** saves the LUT plus your grade as a new LUT file. **Save to weather preset** puts the LUT in the current
  weather's preset.

A drag-and-drop converter for LUT files is in the `tools` folder.

### Tonemapping additions

**Where:** Shaders > Tonemapping.

- **Mode 11, Khronos PBR Neutral**: texture colours stay as they are and only the brightest parts roll off to white.
- **Hue-safe clip** (New features > Look, off): very bright colours keep their hue instead of turning yellow or
  white as they clip.

### Temporal anti-aliasing (TAA)

**Where:** New features > Effects. **Default: off.** About 0.17 ms.

Smooths jagged edges and shimmer by blending with earlier frames.

## 11. Ground and materials

### Terrain variation and blending

**Where:** New features > Effects; settings on Shaders > Terrain. **Default: off.** Restart needed.

- **Terrain variation**: breaks up the repeating pattern of ground textures. About 0.03 ms.
- **Terrain blending**: rocks and objects blend into the ground instead of showing a hard edge. About 0.2-0.3 ms
  and some extra video memory.

### PBR modes

**Where:** New features > PBR. Restart needed.

`Shaders.PBR.Main Mode`:
- **0**: original NVR PBR (default).
- **1**: this build's PBR: ambient light from sky and ground, shine from the specular mask, roughness from gloss.
- **2**: original shaders with a metal look and per-texture material rules.

Also on that tab: **PBR metal look** and **PBR material rules** (both off). The metal look judged metal by colour
and could turn dull tan surfaces like sandbags gold, which is why it stays off by default. Material rules
(`NewVegasReloaded.dll.materials.txt`) set the material per texture instead.

## 12. Weapon scopes

### B42 Optics scopes

**Where:** Main > Main > Scope. **Default: on.** Only matters with B42 Optics installed.

B42 Optics draws the scope picture by rendering the world a second time. NVGX recognises that render and draws it
with the scope camera's own settings.

- `Detect`: recognise the scope render. Restart to switch it on.
- `OwnCamera`: use the scope camera's view settings.
- `Shaders`: 0 draws the scope like the main view, 1 (default) leaves out parallax, 2 uses the game's own shaders
  and is the cheapest.
- `Water`: 1 (default) uses the game's water inside the scope.
- `Clouds`: keeps the game's cloud layers in the scope. Volumetric clouds aren't drawn there.

With PBR on, cracks in roads can look darker and rougher through a scope than outside it.

## 13. Making presets: a walkthrough

A typical way to give one area its own look:

1. Make sure `Cartographer.esp` is disabled. Turn on **Weather presets** if you want per-weather looks, and save.
2. Go to the place. Open the Locations window (Delete) > Current location to see which presets apply here.
3. Open the menu (End), press **Home** for see-through mode, and adjust effects until it looks right. Use the
   Weather page's **Force this weather** to check different weathers, and `set timescale to` / wait to check times
   of day.
4. Put the values in a preset:
   - For the whole area: Locations window > Presets, open (or create) the area's preset, **Add NVR settings...**,
     pick the effects you changed, save.
   - For one weather: Weather page > pick the weather > **Save NVR preset for this weather**.
   - For one weather at one time of day: turn on **Time slots**, pick the slot, save.
5. Press **Reload** in the Locations window if you edited files by hand.

Tips:
- Get the light right first (sun, ambient, fog, sky colours), and do colour grading (LUT, grade) last.
- A preset only needs the values it changes. Smaller presets are easier to stack and debug.
- If something looks wrong, check Current location to see which file set the value.

## 14. Troubleshooting

- **Stuck on a black screen at the first start**: shaders are compiling, which can take 3 minutes or more the first
  time. Give it time before assuming it hung.
- **Game won't reach the main menu**: a popup tells you if the defaults toml or shader folder is missing (only part
  of the zip got installed). Otherwise turn on `StartupLog` (Main > Main > Profiler) and check the last `[Startup]`
  line in `NVGX.log`.
- **Locations does nothing**: check that `Cartographer.esp` is disabled, then look at the Current location tab for
  the reason.
- **Performance preset not active**: an older toml may say `PerformancePreset = false`. Switch it on and save.
- **Something looks off and you don't know why**: turn on the Stock NVR switch and restart. If it's still there,
  it's not this build's additions.
- **A change didn't stick**: press Enter or Save before closing the menu. Rows with a "restart" badge need a
  restart.

## 15. Bug reports, ideas and help

Found a bug, want a feature, or stuck on something? Come say hi on the Discord: https://discord.gg/sThTxBRNxm

For a bug report, it helps a lot to send `NVGX.log` (and `CrashLogger.log` if the game crashed), say
where you were in the game, and mention which settings you changed.
