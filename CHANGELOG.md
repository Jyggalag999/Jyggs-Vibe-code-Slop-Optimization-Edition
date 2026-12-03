# Changelog

NVGX: New Vegas Graphics Extender, newest first. Dates are YYYY-MM-DD.

## 3.0 (2026-12-03)

**Picture-in-picture scopes (B42 Optics).** NVGX now draws the scope picture with the scope camera's own view settings. This is meant to remove the black stair-stepped outlines on road cracks in the scope and to match its sky to the main view. By default parallax is off inside the picture, and water there uses the game's own shaders. The new settings are under `[_Main.Main.Scope]`: `Detect`, `OwnCamera`, `Shaders`, `Water` and `Clouds`. Scope camera handling adapted from Vegas Shaders by adeesababa.

**Snow is on by default.** Falling snow, snow building up over time (drifts, melting near lamps, fires and in the sun), footprints, ground snow textures, snow on object tops and snow on the lens are now on in the defaults. They only show while it snows; a preset or your toml can still switch each one off.

**Locations is always on.** The built-in Cartographer now runs whenever `Cartographer.esp` is not loaded. The `[_Main.Main.Locations] Enabled` setting and its menu entry are gone; an old value in your toml is ignored.

**Renamed to NVGX: New Vegas Graphics Extender** (formerly Jyggs NVR Unofficial Vibecode Slop (Optimization Edition)). It is still an unofficial fork of New Vegas Reloaded.
- The DLL is now `NVGX.dll` and the log is `NVGX.log`. The settings files (`NewVegasReloaded.dll.toml` and the others) and the `Data\Shaders\NewVegasReloaded` folder keep their names, so your settings, preset mods and shader addons keep working.
- NVSE now sees the plugin as `NVGX`. NVGX also ships a small `NewVegasReloaded.dll` with no NVR code in it, so mods that check for New Vegas Reloaded (by plugin name or file) find it. It reports version 441.
- The game closes with a message if a real `NewVegasReloaded.dll` is installed in place of that file.

**Look**
- New **Sky colours** page (New features, Look tab) lets presets set the outdoor colours that normally come from the weather: sky, fog, ambient light, sunlight, sun disk, stars, horizon and the vanilla cloud layers. Turn off "Use the weather's colours" and five time tables (sunrise, day, high noon, sunset, night) take over. A Strength slider mixes the weather's colours with the tables. Vanilla and NVR shaders, actors, grass, LOD, water, fog and clouds all follow the tables. "Copy from current weather" fills them from the weather you're standing in, so the picture stays the same until you change a colour. The values blend through location, weather and time presets like any other NVR setting. It's off by default, which keeps the weather's colours and the stock picture. Interiors and underwater fog don't change, and lit windows at night still follow the weather.

**Rain and snow**
- Rain now makes every exposed surface look wet, and puddles fill up in hollows and potholes over game hours, then dry after the rain. They reflect the sky, the clouds and the scene, and footsteps ring in them. This comes with the existing WetWorld switch, which is on by default.
- WetWorld has a `Quality` setting (1-3) for how far puddle reflections reach, and the rain look on PBR objects and terrain was retuned.
- Snow is detected by the weather's precipitation model, so snow weathers typed as cloudy or rainy count too, and it stays right after loads and time jumps.
- Icy water: outdoor water freezes while it snows and thaws afterwards (`[Shaders.Water.Ice]`, off by default, looks only).
- Volumetric clouds: the cloud look now follows the weather and the game time, and the sky fills in overhead while it rains or snows.
- Lightning has a `Thickness` setting.

**Menu and tools**
- A compiling screen with a progress bar replaces the apparent freeze while shaders build.
- The shader cache clears itself when the DLL version changes.
- Location presets can have their own time-of-day slots.
- The weather page lists the weathers in your load order and has Force rain, Force snow, Force sandstorm and Release buttons.
- New `NVRForceRain` console command.
- Script hotkeys are blocked while the menu is open, and keys a script has disabled still work in the menu.
- New [user guide](docs/USER_GUIDE.md).
- The user guide covers rain, snow, ice, forced weather and B42 Optics scopes.
- The README has image headers and says up front that the defaults trade a little visual quality for performance.

**Fixes**
- PBR objects no longer show black blocks (seen with TTW).
- Occlusion culling no longer hides objects with particle effects, which made dust blink.
- No more white sun glint and ripple blowout in rain.
- Weather transitions no longer stick or blend in from the look you had when the game loaded.
- The lens effect is off while the Pip-Boy is open, which removes a pink tint.
- Snow no longer flickers onto lakes and ponds for single frames.
- Fades with a duration of zero no longer break, and loading an older save mid-fade no longer overshoots.

## 2.1 (2026-11-30)

**Menu**
- New **see-through edit mode**: press Home while the menu is open and its backgrounds go almost clear, so you see the picture change as you edit. Text and controls stay solid, with a dark shadow so they read over a bright sky. The key is on the Keybinds page, and the opacity (`EditOpacity`, 0.1 by default) is on the Style page.

**Preset editor (Locations > Presets)**
- New **Add NVR settings...** button for NVR presets: pick an effect section from a searchable list and add some or all of its settings with their current values.
- NVR settings in a preset now get proper controls: a checkbox for on/off values, a number box for whole numbers, a slider for decimals, and the setting's description as a tooltip.
- New keys follow the file's own style (`key = value` or `key=value`).
- Locations no longer needs any Cartographer files. Without `Settings.ini` the NVR presets are on, without `NVR.ini` weather presets still apply, and the editor creates the folders and files when you save. Cartographer preset mods still work and take over when installed.

**Fixes**
- PBR mode 2 and material rules: objects no longer blink or swap their metal look when you turn the camera. Objects drawn in one batch used to keep the first object's material values; every object now gets its own.

## 2.0 (2026-11-30)

The first release under version 2.0, and the name changes again: the DLL and the menu now say **Jyggs NVR Unofficial Vibecode Slop (Optimization Edition)**. Measured against the unmodified Boutique fork on the same save and settings, this build averages 27.7 FPS more (+42%), and the Outpost save spot holds 67-68 FPS.

**Speed**
- **SkipRedundantConstants**: shader constants that did not change are not sent again. In the test scenes about 82% of the pixel and 48% of the vertex uploads were skipped.
- **BatchBoneUploads**: skinned meshes send their bone matrices in one call per partition.
- **PortalLightPriority** (off by default): in interiors, shadow slots go to the lamps in visible rooms first.
- Ortho map redraws can be limited (`LimitFrequency`), and the WetWorld pass runs before the fused composite instead of breaking it.

**New looks** (all off by default; most come from the P84 fork and are credited in the third-party notices)
- Volumetric clouds, with cloud shadows on the sunlight and in the water reflection, and smooth weather transitions. Each weather type picks from its own set of cloud looks: heaped clouds in fair weather, flat grey layers and dark storm skies in rain. A weather counts as rainy when it has rain particles or lightning, whatever its type says.
- Lightning: strikes 2 km away or further, drawn from 30 bolt textures made from the Resource Boy lightning pack, with thunder from CC0 recordings. There are no close strikes.
- Physical sky, VolumetricFog, VolumetricLight, Sandstorm, HeatHaze, TAA, the P84 bloom look and half-resolution GTAO (AmbientLight).
- Terrain Variation and Terrain Blending (restart needed), HueSafeClip tonemapping and a Parallax night-shadow switch.
- Tonemapper 11, Khronos PBR Neutral: texture colours stay as they are and only the brightest parts roll off to white.
- LUT: night and interior slots, PNG and 2-D strip LUTs, an in-game grade editor and bake, and a drag-and-drop converter in `tools`.
- **PBR Mode** switch: 0 original NVR, 1 our PBR (hemisphere ambient, specular from the specular mask, roughness from gloss), 2 original shaders with the P84 metal look and per-texture material rules. Restart to apply.
- Sun: disk colour forcing, a Sun page with a colour picker, and sun shadows that glide instead of stepping (`SmoothingTime`, default 4 s; 0 gives the old per-frame behaviour).

**Menu**
- A **New features** page, with Look, Effects, PBR and Performance tabs, has a switch for every feature this build adds. A Weather page holds all weather controls.
- The menu header and the line on the main menu use the colour you pick on the Style page.
- Every number setting has a box to type the value into.
- The LUT switch and the other p84-named switches now read and write the same setting.
- Version info and texts no longer carry the upstream version number. `Compat.OriginalBehaviour` still switches back to stock NVR behaviour, and existing tomls keep working.

**Fixes**
- With PBR on, objects no longer get brighter or darker as the camera turns. The sky reflection is now kept for metals, and sunlight on a surface no longer depends on where you look from.
- The PBR metal look stays off by default: it judged metal by colour and turned sandbags and other dull tan or grey surfaces gold.

**Other**
- The test runner, the `[Bench]` frame logger and the location tests are no longer in the release DLL; they are built only in the developer configuration.
- Locations settings are written without a full settings rebuild.

## v1.2 (2026-11-23)

New name: **NVR Unofficial Jyggs Vibecoded Slop** (it used to be "Jyggs Vibe-code Slop (Optimization Edition)").

**Speed**
- Built-in **occlusion culling** (Conor's Occlusion Culling plugin, integrated): objects, land, grass, trees, NPCs and doors that are completely hidden behind something are not drawn. On by default; you no longer need the separate plugin. Under *Main > Main > Occlusion*.
- Three parallax/terrain speed-ups ported from Vegas Shaders: **SkipEmptyLayers** (land layers that contribute nothing are skipped), **IsoHeightTaps** and **ParallaxLite** (cheaper parallax, a little lossy; both are part of the Performance preset).
- **HiddenObjectCulling** (from Vegas Shaders): later lamp passes of objects that were not visible are skipped.
- The occlusion culling, HiddenObjectCulling, IsoHeightTaps and ParallaxLite defaults are now **on** (each can be switched off in *Main > Main > Performance* / *Occlusion*). See the performance section of the README for what was measured, and what was not.

**Locations (built-in Cartographer)**
- New **Locations window** (Delete key by default): a preset manager for the Cartographer files (create, duplicate, delete, edit and save presets, see which locations use a preset) and a *Current location* tab showing what was applied where you stand.
- **Go**: teleport to any location a preset is used for, from the "Used by" list. Worldspaces land in the middle of their map instead of cell 0,0, and the teleport runs from the game's main loop (an earlier version froze the game).

**Menu**
- The Settings and Locations windows were redesigned: a fixed header bar with search and Save/Revert, a resizable sidebar, value columns that line up (and scroll sideways instead of squashing), sliders whose value no longer sits under the handle, and no more cut-off text.
- **Typing now works** in the menu (search box, value boxes, preset names): keys are read from DirectInput, because the game window never received them in some setups.
- Rows locked by the **Performance preset are editable**. They carry a PRESET badge, Reset goes back to the preset's value, and your edits are saved under `_Preset.Performance` in your toml.
- New **Keybinds** page: rebind every hotkey (menu, Locations, save, occlusion toggle and compare, screenshot, shader trace, fly camera) by pressing the new key, with Clear and Reset, and a warning when two bindings use the same key.
- Preview program for the menu layout (`tools/MenuPreview`, developers only).

## v1.1 (2026-11-23)

Fixes for people whose game wouldn't reach the main menu.
- A popup tells you what is missing when only part of the zip was installed (the DLL without its defaults file or shaders), instead of a black screen and a crash.
- No more crash in the shadow setup when a shadow shader fails to load.
- New `StartupLog` switch under `[_Main.Main.Profiler]` (off by default): logs every startup step, your Windows/game/DXVK versions and every plugin DLL.
- The GPU profiler and cell-change timing logs are off by default.
- DXVK `dxvk.conf` makes the launcher report the same AMD GPU as the game.

## v1.0 (2026-11-23)

First release, everything in one zip. Official NVR with the Boutique optimizations (no full-frame copies between effects, smaller AO and god-ray buffers, merged lamp shadows, culled shadow cube maps, a lighter depth buffer), a Performance preset (on by default, trims sun and lamp shadows for about 2 ms per frame), the built-in Locations feature (Cartographer inside the DLL, applied during the loading screen), batched script settings, and an optional DXVK 3.1.1 package.
