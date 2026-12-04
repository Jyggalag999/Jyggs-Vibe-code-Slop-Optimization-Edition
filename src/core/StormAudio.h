#pragma once
/*
* UNOFFICIAL: storm wind sounds (Shaders.StormAudio). Looping 2D wind layers for sandstorms and snowstorms, crossfaded
* by storm strength and gusts, plus one-shot gust whooshes on gust peaks. Files: Data\Sound\fx\NVR\Wind\
* (sand_loop_*, snow_loop_*, gust_*), played through the game's own audio (BSAudioManager), so its volume sliders apply.
*
* Update() reads the weather (from ShaderManager::UpdateConstants). MainLoop() does every sound call: it runs every frame,
* menus included, because the engine does not pause our loops in menus. Reset() releases every handle (save load, main
* menu, device reset).
*
* Snow footsteps (SnowSteps): Update() follows the player and the nearest actors with its own stride tracker while the
* ground is snowed over, and MainLoop() plays a 3D crunch (Data\Sound\fx\NVR\Snow\walk_*, run_*) at the foot. The
* game's own footstep still plays underneath.
*
* No hook, patch or engine write: only calls to engine functions.
*/

namespace StormAudio {
	void UpdateSettings();
	void Update();
	void MainLoop();
	void Reset(const char* reason);
}
