#include "SkyColors.h"

namespace SkyColors {

const char* const kTypeKeys[kTypes] = { "SkyUpper", "Fog", "CloudsLower", "Ambient", "Sunlight", "Sun", "Stars", "SkyLower", "Horizon", "CloudsUpper" };
const char* const kTypeNames[kTypes] = { "Sky (upper)", "Fog", "Clouds lower", "Ambient light", "Sunlight", "Sun disk", "Stars", "Sky (lower)", "Horizon", "Clouds upper" };
const char* const kTimeSections[kTimes] = { "Shaders.SkyColors.Sunrise", "Shaders.SkyColors.Day", "Shaders.SkyColors.Sunset", "Shaders.SkyColors.Night", "Shaders.SkyColors.HighNoon" };
const char* const kTimeNames[kTimes] = { "Sunrise", "Day", "Sunset", "Night", "High noon" };

namespace {
	// Engine (Step 0 findings in the plan).
	constexpr UInt32 kUpdateColorsCall	= 0x0063ADD7;	// Sky::Update: call Sky::UpdateColors
	constexpr UInt32 kFillColorBlend	= 0x0063B630;	// Sky::FillColorBlend(COLOR_BLEND*, TESWeather*, float pct, ColorTime*, ColorTime*)
	constexpr UInt32 kCloudsNumLayers	= 0x00634830;	// Clouds::GetNumLayers
	constexpr UInt32 kCloudsGetColor	= 0x00634850;	// Clouds::GetColor(layer) -> NiColor*
	constexpr UInt32 kCloudsSetColor	= 0x0063B600;	// Clouds::SetColor(layer, NiColor*)
	constexpr UInt32 kSkyModeOffset		= 0x0F8;		// Sky::eMode (our header: unk0F8)
	constexpr UInt32 kSkyModeFull		= 3;			// SM_FULL
	constexpr UInt32 kFlashDirectional	= 0x011CCCCC + 4;	// gs_fWeatherFlashDirectional value
	constexpr UInt32 kFlashAmbient		= 0x011CCBC0 + 4;	// gs_fWeatherFlashAmbient value
	enum { kAmbient = 3, kSunlight = 4 };

	struct ColorBlend { UInt32 rgb[4]; float blend[4]; };	// Sky::COLOR_BLEND

	struct Table {
		float color[kTypes][3];
		float cloud[kClouds][3];
	};

	UInt32	gOriginal = 0;		// what the call held before us (vanilla UpdateColors or another plugin's hook)
	bool	gActive = false;
	bool	gLoggedMode = false, gLastActive = false;
	float	gStrength = 1.0f;
	bool	gKeepFlash = true;
	bool	gEmpty = true;		// every channel of every table is 0: copy from the weather on first use
	Table	gTables[kTimes] = {};

	// What UpdateColors left on screen last frame (after us), for "Copy current colours".
	bool	gHaveShown = false;
	NiColor	gShown[kTypes];
	NiColor	gShownCloud[kClouds];
	int		gShownClouds = 0;

	float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
	float Lerp(float a, float b, float t) { return a + (b - a) * t; }

	void CloudKey(char* out, size_t size, int layer, char channel) { snprintf(out, size, "Cloud%d%c", layer, channel); }
	void ColorKey(char* out, size_t size, int type, char channel) { snprintf(out, size, "%s%c", kTypeKeys[type], channel); }

	// Writes one table value to the settings (Shaders.* float: no reload, the next settings pass re-reads it).
	void WriteValue(int time, const char* key, float value) {
		TheSettingManager->SetSettingFast(kTimeSections[time], key, value);
	}

	void WriteTable(int time, const Table& t) {
		static const char ch[3] = { 'R', 'G', 'B' };
		char key[32];
		for (int c = 0; c < kTypes; c++)
			for (int i = 0; i < 3; i++) { ColorKey(key, sizeof(key), c, ch[i]); WriteValue(time, key, t.color[c][i]); }
		for (int l = 0; l < kClouds; l++)
			for (int i = 0; i < 3; i++) { CloudKey(key, sizeof(key), l, ch[i]); WriteValue(time, key, t.cloud[l][i]); }
		gTables[time] = t;
	}

	bool TablesEmpty() {
		const float* p = &gTables[0].color[0][0];
		for (size_t i = 0; i < sizeof(gTables) / sizeof(float); i++) if (p[i] != 0.0f) return false;
		return true;
	}

	// The record's colours for the five times the engine uses (TESWeather::colors[type].colors[time], cloudColor[layer][time]).
	void CopyRecord(TESWeather* weather) {
		for (int t = 0; t < kTimes; t++) {
			Table table;
			for (int c = 0; c < kTypes; c++) {
				const RGBA& rgba = weather->colors[c].colors[t];
				table.color[c][0] = rgba.r; table.color[c][1] = rgba.g; table.color[c][2] = rgba.b;
			}
			for (int l = 0; l < kClouds; l++) {
				const UInt32 v = weather->cloudColor[l][t];
				table.cloud[l][0] = (float)(v & 0xFF); table.cloud[l][1] = (float)((v >> 8) & 0xFF); table.cloud[l][2] = (float)((v >> 16) & 0xFF);
			}
			WriteTable(t, table);
		}
		gEmpty = false;
	}

	const char* WeatherName(TESWeather* weather) {
		const char* id = weather ? ((TESForm*)weather)->GetEditorName() : nullptr;
		return id && *id ? id : "(no editor id)";
	}

	int NumCloudLayers(Clouds* clouds) {
		if (!clouds) return 0;
		const int n = (int)(ThisCall(kCloudsNumLayers, clouds) & 0xFFFF);
		return n < 0 ? 0 : n > kClouds ? kClouds : n;
	}

	void RememberShown(Sky* sky) {
		NiColor* colors = &sky->skyUpper;
		for (int c = 0; c < kTypes; c++) gShown[c] = colors[c];
		gShownClouds = NumCloudLayers(sky->clouds);
		for (int l = 0; l < gShownClouds; l++) gShownCloud[l] = *(NiColor*)ThisCall(kCloudsGetColor, sky->clouds, l);
		gHaveShown = true;
	}

	void Apply(Sky* sky) {
		if (*(UInt32*)((UInt8*)sky + kSkyModeOffset) != kSkyModeFull) return;	// interiors, sky-dome-only cells, no sky: untouched
		TESWeather* current = sky->firstWeather;
		if (!current) return;

		if (gEmpty) {
			CopyRecord(current);
			Logger::Log("Sky colours: the tables were empty, copied from the current weather %s (%08X). Save to keep them.", WeatherName(current), ((TESForm*)current)->refID);
		}

		// The engine's own time-of-day weights: blend[0] = w * pct (time1), blend[2] = w * (1 - pct) (time1, last weather).
		ColorBlend blend = { { 0, 0, 0, 0 }, { 1.0f, 0.0f, 0.0f, 0.0f } };
		UInt32 time1 = 1, time2 = 1;	// Day
		ThisCall(kFillColorBlend, sky, &blend, current, sky->weatherPercent, &time1, &time2);
		if (time1 >= (UInt32)kTimes) time1 = 1;
		if (time2 >= (UInt32)kTimes) time2 = 1;
		const float w = Clamp01(blend.blend[0] + blend.blend[2]);
		const Table& a = gTables[time1];
		const Table& b = gTables[time2];
		const float s = gStrength;

		// Lightning flash, as the engine adds it (only while no weather transition runs). The engine colour already holds
		// it, so the lerp keeps (1 - s) of it; KeepLightningFlash adds the other s back.
		float flashSun = 0.0f, flashAmbient = 0.0f, flashCloud = 0.0f;
		if (gKeepFlash && !sky->secondWeather && sky->lightningFxPerc > 0.0f) {
			flashSun = (std::min)(1.0f, sky->lightningFxPerc * *(float*)kFlashDirectional);
			flashAmbient = (std::min)(1.0f, sky->lightningFxPerc * *(float*)kFlashAmbient);
			flashCloud = (std::min)(1.0f, sky->lightningFxPerc);
		}

		NiColor* colors = &sky->skyUpper;	// Sky::kColors[10]
		for (int c = 0; c < kTypes; c++) {
			const float flash = c == kSunlight ? flashSun : c == kAmbient ? flashAmbient : 0.0f;
			float* out = &colors[c].r;
			for (int i = 0; i < 3; i++) {
				const float ours = (a.color[c][i] * w + b.color[c][i] * (1.0f - w)) / 255.0f;
				out[i] = Clamp01(Lerp(out[i], ours, s) + flash * s);
			}
		}
		sky->sunFog = colors[kSunlight];	// kColorSunFog = kColors[4], as UpdateColors ends

		const int layers = NumCloudLayers(sky->clouds);
		for (int l = 0; l < layers; l++) {
			NiColor color = *(NiColor*)ThisCall(kCloudsGetColor, sky->clouds, l);
			float* out = &color.r;
			const float flash = l == 0 ? flashCloud : 0.0f;
			for (int i = 0; i < 3; i++) {
				const float ours = (a.cloud[l][i] * w + b.cloud[l][i] * (1.0f - w)) / 255.0f;
				out[i] = Clamp01(Lerp(out[i], ours, s) + flash * s);
			}
			ThisCall(kCloudsSetColor, sky->clouds, l, &color);
		}
	}

	// Replaces the call at 0x63ADD7 (thiscall, no stack arguments: fastcall with ecx = sky matches it).
	void __fastcall UpdateColorsHook(Sky* sky, void*) {
		ThisCall(gOriginal, sky);
		if (gActive && gStrength > 0.0f) Apply(sky);
		if (*(UInt32*)((UInt8*)sky + kSkyModeOffset) == kSkyModeFull) RememberShown(sky);
	}
}

void InstallHook() {
	if (*(UInt8*)kUpdateColorsCall != 0xE8) {
		Logger::Log("Sky colours: 0x%08X is not a call (another plugin patched Sky::Update there?), the feature is off.", kUpdateColorsCall);
		return;
	}
	gOriginal = GetRelJumpAddr(kUpdateColorsCall);
	WriteRelCall(kUpdateColorsCall, (UInt32)UpdateColorsHook);
	Logger::Log("Sky colours: Sky::UpdateColors call at 0x%08X chained (target 0x%08X, %s).", kUpdateColorsCall, gOriginal,
		gOriginal == 0x0063B120 ? "vanilla" : "another plugin");
}

// Needs the key in the defaults: with an older defaults toml the (inverted) key would read 0 and switch the feature on.
bool Active() {
	return gOriginal && TheSettingManager->GetSettingType("Shaders.SkyColors.Main", "UseWeatherColours") == SettingManager::Configuration::NodeType::Boolean
		&& OurFeatures::Active(OurFeatures::PresetSkyColors);
}

void UpdateSettings() {
	gActive = Active();
	if (!gLoggedMode || gActive != gLastActive) {
		if (gLoggedMode || gActive) Logger::Log("Sky colours: %s.", gActive ? "on (colours from the Shaders.SkyColors tables)" : "off (colours from the weather)");
		gLoggedMode = true;
		gLastActive = gActive;
	}
	if (!gActive) return;	// the tables are read only while they are used

	gStrength = Clamp01(TheSettingManager->GetSettingF("Shaders.SkyColors.Main", "Strength"));
	gKeepFlash = TheSettingManager->GetSettingI("Shaders.SkyColors.Main", "KeepLightningFlash") != 0;
	static const char ch[3] = { 'R', 'G', 'B' };
	char key[32];
	for (int t = 0; t < kTimes; t++) {
		Table& table = gTables[t];
		for (int c = 0; c < kTypes; c++)
			for (int i = 0; i < 3; i++) { ColorKey(key, sizeof(key), c, ch[i]); table.color[c][i] = TheSettingManager->GetSettingF(kTimeSections[t], key); }
		for (int l = 0; l < kClouds; l++)
			for (int i = 0; i < 3; i++) { CloudKey(key, sizeof(key), l, ch[i]); table.cloud[l][i] = TheSettingManager->GetSettingF(kTimeSections[t], key); }
	}
	gEmpty = TablesEmpty();
}

bool CopyFromWeather(std::string& message) {
	Sky* sky = Tes ? Tes->sky : nullptr;
	TESWeather* weather = sky ? sky->firstWeather : nullptr;
	if (!weather) { message = "No weather right now (copy outdoors)."; return false; }
	CopyRecord(weather);
	message = std::string("Copied the colours of ") + WeatherName(weather) + " into all five tables. Save to keep them.";
	Logger::Log("Sky colours: %s", message.c_str());
	return true;
}

bool CopyCurrent(int time, std::string& message) {
	if (time < 0 || time >= kTimes) return false;
	if (!gHaveShown) { message = "No outdoor sky seen yet (copy outdoors)."; return false; }
	Table table = gTables[time];
	for (int c = 0; c < kTypes; c++) {
		const float* in = &gShown[c].r;
		for (int i = 0; i < 3; i++) table.color[c][i] = (float)(int)(in[i] * 255.0f + 0.5f);
	}
	for (int l = 0; l < gShownClouds; l++) {
		const float* in = &gShownCloud[l].r;
		for (int i = 0; i < 3; i++) table.cloud[l][i] = (float)(int)(in[i] * 255.0f + 0.5f);
	}
	WriteTable(time, table);
	gEmpty = TablesEmpty();
	message = std::string("Copied the colours on screen into the ") + kTimeNames[time] + " table. Save to keep them.";
	Logger::Log("Sky colours: %s", message.c_str());
	return true;
}

}
