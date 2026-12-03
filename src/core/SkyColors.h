#pragma once
/*
* Sky colours (Shaders.SkyColors): presets own the outdoor colours the weather normally sets (sky, fog, ambient,
* sunlight, sun disk, stars, horizon, cloud layers).
*
* One chained call patch at 0x63ADD7 (Sky::Update -> Sky::UpdateColors). After the engine (or whatever plugin held
* the call before us) has filled Sky's colours from the weather, and only when the mode is on and the sky is a full
* exterior sky, the colours are mixed with ours: the time tables blended with the engine's own time-of-day weights,
* then lerp(weather, ours, Strength). Everything after UpdateColors in the frame reads those fields (fog, the sun
* light, atmosphere, stars, clouds, NVR's shaders), so all of it follows.
*
* Default (UseWeatherColours = true) and Compat.OriginalBehaviour: nothing is written, stock picture.
* Engine facts: _PLAN/WEATHER_FREE_COLOURS_PLAN.md, "Step 0 findings".
*/
#include <string>

namespace SkyColors {
	enum { kTypes = 10, kTimes = 5, kClouds = 4 };

	extern const char* const kTypeKeys[kTypes];		// key prefixes in TESWeather colour order ("SkyUpper", "Fog", ...)
	extern const char* const kTypeNames[kTypes];	// menu names
	extern const char* const kTimeSections[kTimes];	// "Shaders.SkyColors.Sunrise" ... (ColorTime order: Sunrise, Day, Sunset, Night, HighNoon)
	extern const char* const kTimeNames[kTimes];

	void	InstallHook();		// chained call at 0x63ADD7 (always installed; cheap early-out while the mode is off)
	void	UpdateSettings();	// re-read the settings (ShaderManager, when SettingsChanged)
	bool	Active();			// mode on (UseWeatherColours false, not OriginalBehaviour)

	// The current weather's record -> all five tables (writes the settings, unsaved until Save). false + message if
	// there is no exterior weather.
	bool	CopyFromWeather(std::string& message);
	// The colours on screen now (as last set in Sky::UpdateColors) -> one time table.
	bool	CopyCurrent(int time, std::string& message);
}
