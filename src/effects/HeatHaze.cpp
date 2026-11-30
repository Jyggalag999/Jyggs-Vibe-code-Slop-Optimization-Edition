#include <algorithm>

#include "HeatHaze.h"

void HeatHazeEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_HeatHazeData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_HeatHazeNoise", &Constants.Noise);
}

void HeatHazeEffect::UpdateSettings() {
	const char* s = "Shaders.HeatHaze.Main";
	Settings.Strength = (std::max)(0.0f, TheSettingManager->GetSettingF(s, "Strength"));
	Settings.StartDistance = (std::max)(0.0f, TheSettingManager->GetSettingF(s, "StartDistance"));
	Settings.FullDistance = (std::max)(Settings.StartDistance + 1.0f, TheSettingManager->GetSettingF(s, "FullDistance"));
	Settings.HorizonBand = std::clamp(TheSettingManager->GetSettingF(s, "HorizonBand"), 0.02f, 1.0f);
	Settings.NoiseScale = (std::max)(1.0f, TheSettingManager->GetSettingF(s, "NoiseScale"));
	Settings.Speed = (std::max)(0.0f, TheSettingManager->GetSettingF(s, "Speed"));
	Settings.PeakHour = std::clamp(TheSettingManager->GetSettingF(s, "PeakHour"), 8.0f, 18.0f);
	Settings.CloudyScale = std::clamp(TheSettingManager->GetSettingF(s, "CloudyScale"), 0.0f, 1.0f);
}

static float SmoothStep(float edge0, float edge1, float x) {
	float t = std::clamp((x - edge0) / (std::max)(edge1 - edge0, 1e-4f), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

void HeatHazeEffect::UpdateConstants() {
	const double now = TheFrameRateManager->Time;
	const bool newFrame = now != LastFrameTime;
	LastFrameTime = now;
	const float elapsed = newFrame ? std::clamp((float)TheFrameRateManager->ElapsedTime, 0.0f, 0.1f) : 0.0f;

	const float hour = TheShaderManager->ShaderConst.GameTime.y;
	const float sunriseEnd = TheShaderManager->ShaderConst.SunTiming.y;
	const float sunsetStart = TheShaderManager->ShaderConst.SunTiming.z;
	const float peak = std::clamp(Settings.PeakHour, sunriseEnd + 1.0f, sunsetStart - 1.0f);
	const float dayHeat = hour < peak ? SmoothStep(sunriseEnd, peak, hour) : 1.0f - SmoothStep(peak, sunsetStart, hour);

	float weatherTarget = 1.0f;
	TESWeather* weather = Tes && Tes->sky ? Tes->sky->firstWeather : nullptr;
	if (weather && weather->GetWeatherType() == TESWeather::WeatherType::kType_Cloudy) weatherTarget = Settings.CloudyScale;
	if (TheShaderManager->GameState.isRainy || TheShaderManager->GameState.isSnow) weatherTarget = 0.0f;
	const WetWorldEffect* wet = TheShaderManager->Effects.WetWorld;
	if (wet) weatherTarget *= 1.0f - std::clamp((std::max)(wet->Constants.Data.x, wet->Constants.Data.z), 0.0f, 1.0f);
	WeatherHeat += (weatherTarget - WeatherHeat) * (std::min)(1.0f, elapsed / 10.0f);	// eases over about 10 s

	Heat = dayHeat * WeatherHeat;
	if (!TheShaderManager->GameState.isExterior || TheShaderManager->GameState.isUnderwater) Heat = 0.0f;

	Constants.Data.x = Settings.Strength * Heat / 1080.0f;
	Constants.Data.y = Settings.StartDistance;
	Constants.Data.z = Settings.FullDistance;
	Constants.Data.w = Settings.HorizonBand;

	Constants.Noise.x = Settings.NoiseScale;
	Constants.Noise.y = Settings.Speed;
	Constants.Noise.z = fmodf(Constants.Noise.z + elapsed, 3600.0f);
	Constants.Noise.w = Heat;
}

bool HeatHazeEffect::ShouldRender() {
	return Constants.Data.x > 1e-6f && !TheSettingManager->Original();
}
