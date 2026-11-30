#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

#include "Sandstorm.h"

void SandstormEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SandstormData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_SandstormWind", &Constants.Wind);
	TheShaderManager->RegisterConstant("TESR_SandstormShape", &Constants.Shape);
	TheShaderManager->RegisterConstant("TESR_SandstormColor", &Constants.Color);
	TheShaderManager->RegisterConstant("TESR_SandstormCover", &Constants.Cover);
	TheShaderManager->RegisterConstant("TESR_SandstormLights", &Constants.Lights);
	TheShaderManager->RegisterConstant("TESR_SandstormEmissive", &Constants.Emissive);
	TheShaderManager->RegisterConstant("TESR_SandstormWater", &Constants.Water);
	TheShaderManager->RegisterConstant("TESR_SandstormQuality", &Constants.Quality);
}

void SandstormEffect::UpdateSettings() {
	const char* main = "Shaders.Sandstorm.Main";
	char keyword[256] = {};
	TheSettingManager->GetSettingS(main, "Keyword", keyword);
	std::string k = keyword;
	k.erase(std::remove(k.begin(), k.end(), '"'), k.end());
	if (k.empty()) k = "sandstorm,duststorm";
	for (auto& c : k) c = (char)tolower((unsigned char)c);
	strncpy_s(Settings.Keyword, k.c_str(), _TRUNCATE);
	LastWeather = LastSecond = nullptr;

	Settings.Visibility = std::clamp(TheSettingManager->GetSettingF(main, "Visibility"), 200.0f, 30000.0f);
	Settings.HeightFalloff = std::clamp(TheSettingManager->GetSettingF(main, "HeightFalloff"), 200.0f, 50000.0f);
	Settings.Billowing = std::clamp(TheSettingManager->GetSettingF(main, "Billowing"), 0.0f, 1.0f);
	Settings.NoiseScale = std::clamp(TheSettingManager->GetSettingF(main, "NoiseScale"), 100.0f, 10000.0f);
	Settings.WindSpeed = std::clamp(TheSettingManager->GetSettingF(main, "WindSpeed"), 0.0f, 5000.0f);
	Settings.MinWindSpeed = std::clamp(TheSettingManager->GetSettingF(main, "MinWindSpeed"), 0.0f, 5000.0f);
	Settings.StreakStrength = std::clamp(TheSettingManager->GetSettingF(main, "StreakStrength"), 0.0f, 4.0f);
	Settings.DustColor[0] = std::clamp(TheSettingManager->GetSettingF(main, "DustColorR"), 0.0f, 1.0f);
	Settings.DustColor[1] = std::clamp(TheSettingManager->GetSettingF(main, "DustColorG"), 0.0f, 1.0f);
	Settings.DustColor[2] = std::clamp(TheSettingManager->GetSettingF(main, "DustColorB"), 0.0f, 1.0f);
	Settings.SunScattering = std::clamp(TheSettingManager->GetSettingF(main, "SunScattering"), 0.0f, 10.0f);
	Settings.Brightness = std::clamp(TheSettingManager->GetSettingF(main, "Brightness"), 0.0f, 10.0f);
	Settings.FadeSpeed = std::clamp(TheSettingManager->GetSettingF(main, "FadeSpeed"), 0.01f, 10.0f);
	Settings.LightScattering = std::clamp(TheSettingManager->GetSettingF(main, "LightScattering"), 0.0f, 20.0f);
	Settings.EmissiveThreshold = std::clamp(TheSettingManager->GetSettingF(main, "EmissiveThreshold"), 0.0f, 50.0f);
	Settings.EmissiveDistance = std::clamp(TheSettingManager->GetSettingF(main, "EmissiveDistance"), 0.0f, 5000.0f);
	Settings.Steps = (float)std::clamp(TheSettingManager->GetSettingI(main, "Steps"), 4, 12);
	Settings.Octaves = (float)std::clamp(TheSettingManager->GetSettingI(main, "Octaves"), 1, 3);
	Settings.SoftEdges = TheSettingManager->GetSettingI(main, "SoftEdges") != 0;
	Settings.FineShelter = TheSettingManager->GetSettingI(main, "FineShelter") != 0;
	Settings.ForceStorm = TheSettingManager->GetSettingI(main, "ForceStorm") != 0;
	Settings.FixedTime = TheSettingManager->GetSettingF(main, "FixedTime");
}

bool SandstormEffect::IsSandstorm(TESWeather* Weather) {
	if (!Weather) return false;
	const char* name = ((TESWeatherEx*)Weather)->GetEditorName();
	if (!name || !*name) return false;
	std::string lower = name;
	for (auto& c : lower) c = (char)tolower((unsigned char)c);
	const std::string keywords = Settings.Keyword;
	size_t at = 0;
	while (at <= keywords.size()) {
		size_t comma = keywords.find(',', at);
		if (comma == std::string::npos) comma = keywords.size();
		std::string word = keywords.substr(at, comma - at);
		word.erase(0, word.find_first_not_of(' '));
		word.erase(word.find_last_not_of(' ') + 1);
		if (!word.empty() && lower.find(word) != std::string::npos) return true;
		at = comma + 1;
	}
	return false;
}

void SandstormEffect::UpdateConstants() {
	const double now = TheFrameRateManager->Time;
	const bool newFrame = now != LastFrameTime;
	LastFrameTime = now;
	float elapsed = newFrame ? std::clamp((float)TheFrameRateManager->ElapsedTime, 0.0f, 0.1f) : 0.0f;
	Sky* WorldSky = Tes ? Tes->sky : nullptr;
	const bool exterior = TheShaderManager->GameState.isExterior;

	float target = 0.0f;
	if (WorldSky && exterior) {
		TESWeather* first = WorldSky->firstWeather;
		TESWeather* second = WorldSky->secondWeather;
		if (first != LastWeather || second != LastSecond) {
			FirstIsStorm = IsSandstorm(first);
			SecondIsStorm = second && second != first && IsSandstorm(second);
			const char* firstName = first ? ((TESWeatherEx*)first)->GetEditorName() : nullptr;
			const char* secondName = second ? ((TESWeatherEx*)second)->GetEditorName() : nullptr;
			Logger::Log("Sandstorm: weather %s%s, from %s%s", firstName && *firstName ? firstName : "(no name)", FirstIsStorm ? " (a sandstorm)" : "",
				secondName && *secondName ? secondName : "(none)", SecondIsStorm ? " (a sandstorm)" : "");
			LastWeather = first;
			LastSecond = second;
		}
		const float pct = std::clamp(WorldSky->weatherPercent, 0.0f, 1.0f);
		const bool transition = second && second != first;
		if (FirstIsStorm) target += transition ? pct : 1.0f;
		if (SecondIsStorm) target += 1.0f - pct;
		target = (std::min)(target, 1.0f);
	}
	if (Settings.ForceStorm && exterior) target = 1.0f;

	const float step = Settings.FadeSpeed * elapsed;
	Intensity = Intensity < target ? (std::min)(target, Intensity + step) : (std::max)(target, Intensity - step);
	if (!exterior) Intensity = 0.0f;

	float windDirection = WorldSky ? WorldSky->windDirection : 0.0f;
	if (windDirection > 6.3f) windDirection *= 0.0174532925f;
	const float windSpeed = WorldSky ? std::clamp(WorldSky->windSpeed, 0.0f, 1.0f) : 0.5f;

	Constants.Data = D3DXVECTOR4(Intensity, 3.0f / Settings.Visibility, Settings.Visibility, Settings.HeightFalloff);
	Constants.Wind.x = sinf(windDirection);
	Constants.Wind.y = cosf(windDirection);
	Constants.Wind.z = Settings.MinWindSpeed + (Settings.WindSpeed - Settings.MinWindSpeed) * windSpeed;
	Time = fmod(Time + elapsed, 3600.0);
	if (Settings.FixedTime >= 0.0f) Time = (std::min)((double)Settings.FixedTime, 3600.0);
	Constants.Wind.w = (float)Time;
	Constants.Shape = D3DXVECTOR4(Settings.Billowing, Settings.NoiseScale, Settings.StreakStrength, Settings.SunScattering);
	Constants.Color = D3DXVECTOR4(Settings.DustColor[0], Settings.DustColor[1], Settings.DustColor[2], Settings.Brightness);
	// x light scattering, y sun light scale, z ambient scale (the PBR scales when PBR is on, else 1)
	PBRShaders* pbr = TheShaderManager->Shaders.PBR;
	const bool pbrOn = pbr && pbr->Enabled;
	Constants.Lights = D3DXVECTOR4(Settings.LightScattering, pbrOn ? pbr->Constants.Data.z : 1.0f, pbrOn ? pbr->Constants.Data.w : 1.0f, 0.0f);
	Constants.Emissive = D3DXVECTOR4(Settings.EmissiveThreshold, Settings.EmissiveDistance, 0.0f, 0.0f);
	Constants.Quality = D3DXVECTOR4(Settings.Steps, Settings.Octaves, Settings.SoftEdges ? 1.0f : 0.0f, Settings.FineShelter ? 1.0f : 0.0f);
	Constants.Water = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);

	// shelter from the ortho map (walls and rocks stop the streaks)
	ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors;
	const bool cover = shadows && shadows->Enabled && Intensity > 0.0f && Settings.StreakStrength > 0.0f;
	if (cover) TheShaderManager->orthoRequired = true;
	Constants.Cover = D3DXVECTOR4(cover ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
}

bool SandstormEffect::ShouldRender() {
	return !TheSettingManager->Original() && Intensity > 0.001f && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater;
}
