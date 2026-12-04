#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

#include "Sandstorm.h"
#include "../core/GpuProfiler.h"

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
	TheShaderManager->RegisterConstant("TESR_SandstormTone", &Constants.Tone);
	TheShaderManager->RegisterConstant("TESR_SandstormLayers", &Constants.Layers);
	TheShaderManager->RegisterConstant("TESR_SandstormHalf", &Constants.Half);
	TheShaderManager->RegisterConstant("TESR_SandstormDrift", &Constants.Drift);
	TheShaderManager->RegisterConstant("TESR_SandstormField", &Constants.Field);
	TheShaderManager->RegisterConstant("TESR_SandstormNear", &Constants.Near);
	TheShaderManager->RegisterConstant("TESR_SandstormMove", &Constants.Move);
	TheShaderManager->RegisterConstant("TESR_SandstormPrevViewProj", (D3DXVECTOR4*)&Constants.PrevViewProj);
	TheShaderManager->RegisterConstant("TESR_SandstormGust", &Constants.Gust);
	TheShaderManager->RegisterConstant("TESR_SandstormFront", &Constants.Front);
	TheShaderManager->RegisterConstant("TESR_SandstormFront2", &Constants.Front2);
	TheShaderManager->RegisterConstant("TESR_SandstormFlash", &Constants.Flash);
	TheShaderManager->RegisterConstant("TESR_SandstormFlashColor", &Constants.FlashColor);
}

static const char* const NoiseFile = "Data\\Textures\\Effects\\SandNoise3D.dds";

void SandstormEffect::RegisterTextures() {
	// without the file the shader's sampler has nothing to load: an empty slot under its name keeps the binding quiet
	static IDirect3DBaseTexture9* noNoise = nullptr;
	if (GetFileAttributesA(NoiseFile) == INVALID_FILE_ATTRIBUTES) TheTextureManager->RegisterTexture("TESR_SandNoise3D", &noNoise);
	// The targets are made on the first storm (EnsureTargets); the samplers follow these pointers.
	TheTextureManager->RegisterTexture("TESR_SandCurrent", (IDirect3DBaseTexture9**)&Textures.CurrentTexture);
	TheTextureManager->RegisterTexture("TESR_SandHistory", (IDirect3DBaseTexture9**)&Textures.HistoryRead);
	TheTextureManager->RegisterTexture("TESR_SandField", (IDirect3DBaseTexture9**)&Textures.FieldTexture);
}

bool SandstormEffect::EnsureTargets() {
	if (Textures.HistorySurface[1]) return true;
	if (TargetsFailed) return false;
	IDirect3DDevice9* Device = TheRenderManager->device;
	const UINT width = (TheRenderManager->width + 1) / 2, height = (TheRenderManager->height + 1) / 2;
	auto make = [&](UINT w, UINT h, IDirect3DTexture9** texture, IDirect3DSurface9** surface) {
		return SUCCEEDED(Device->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, texture, nullptr))
			&& SUCCEEDED((*texture)->GetSurfaceLevel(0, surface));
	};
	if (!make(FieldRes, FieldRes, &Textures.FieldTexture, &Textures.FieldSurface) || !make(width, height, &Textures.CurrentTexture, &Textures.CurrentSurface)
		|| !make(width, height, &Textures.HistoryTexture[0], &Textures.HistorySurface[0]) || !make(width, height, &Textures.HistoryTexture[1], &Textures.HistorySurface[1])) {
		Logger::Log("[ERROR] Sandstorm: could not make the %ux%u targets, the full resolution pass is used", width, height);
		TargetsFailed = true;
		return false;
	}
	Textures.HistoryRead = Textures.HistoryTexture[0];
	Constants.Half.x = 1.0f / width;
	Constants.Half.y = 1.0f / height;
	Logger::Log("Sandstorm: half resolution targets %ux%u", width, height);
	return true;
}

void SandstormEffect::RenderStorm(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) return;
	UpdateFlash();
	if (!Settings.HalfRes || !NoiseAvailable || !EnsureTargets()) {
		Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 0, false, SourceSurface);
		return;
	}
	GpuScope gpuAll(Device, Name);	// the passes below (Render opens the same name: counted once)

	// the history is kept only across consecutive frames in the same place (not after a cell change, a load or a pause)
	const double now = TheFrameRateManager->Time;
	const D3DXVECTOR3 camera(TheRenderManager->CameraPosition.x, TheRenderManager->CameraPosition.y, TheRenderManager->CameraPosition.z);
	const D3DXVECTOR3 moved = camera - LastCamera;
	const bool continuous = LastRenderTime >= 0.0 && now - LastRenderTime < 0.25 && D3DXVec3Length(&moved) < 1000.0f;
	Constants.Layers.w = continuous ? Settings.Temporal : 0.0f;
	Constants.PrevViewProj = continuous ? LastViewProj : TheRenderManager->ViewProjMatrix;
	const D3DXVECTOR3 move = continuous ? moved - DriftStep : D3DXVECTOR3(0, 0, 0);
	Constants.Move = D3DXVECTOR4(move.x, move.y, move.z, 0.0f);
	Constants.Half.z = (float)(Frame % 64);

	Textures.HistoryRead = Textures.HistoryTexture[HistoryIndex];
	{
		GpuScope gpu(Device, "Sandstorm.Field");	// the dust column map around the camera (technique 4)
		TheShaderManager->RenderEffectToRT(Textures.FieldSurface, this, false, 4);
	}
	{
		GpuScope gpu(Device, "Sandstorm.March");
		TheShaderManager->RenderEffectToRT(Textures.CurrentSurface, this, false, 1);
	}
	{
		GpuScope gpu(Device, "Sandstorm.Temporal");
		TheShaderManager->RenderEffectToRT(Textures.HistorySurface[1 - HistoryIndex], this, false, 2);
	}
	HistoryIndex = 1 - HistoryIndex;
	Textures.HistoryRead = Textures.HistoryTexture[HistoryIndex];
	Device->SetRenderTarget(0, RenderTarget);
	{
		GpuScope gpu(Device, "Sandstorm.Composite");
		Render(Device, RenderTarget, TheTextureManager->RenderedSurface, 3, false, SourceSurface);
	}
	LastViewProj = TheRenderManager->ViewProjMatrix;
	LastCamera = camera;
	LastRenderTime = now;
	DriftStep = D3DXVECTOR3(0, 0, 0);
	Frame++;
}

// Dry lightning: the strike showing right now lights the dust around it (read at draw time, after Lightning's update).
void SandstormEffect::UpdateFlash() {
	Constants.Flash = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	LightningEffect* lightning = TheShaderManager->Effects.Lightning;
	if (Settings.DryLightning <= 0 || !lightning || !lightning->Enabled || !lightning->Active()) return;
	const float flash = lightning->Constants.Data.x;
	if (flash <= 0.0f) return;
	// the strike's light point nearest the camera; a strike with none: far along its direction
	float best = 1e30f;
	D3DXVECTOR3 point(lightning->Constants.Sky.x * 30000.0f, lightning->Constants.Sky.y * 30000.0f, lightning->Constants.Sky.z * 30000.0f);
	for (int i = 0; i < 16; i++) {
		const D3DXVECTOR4& p = lightning->Constants.Points[i];
		if (p.w <= 0.0f) continue;
		const float d = p.x * p.x + p.y * p.y + p.z * p.z;
		if (d < best) { best = d; point = D3DXVECTOR3(p.x, p.y, p.z); }
	}
	Constants.Flash = D3DXVECTOR4(point.x, point.y, point.z, (std::min)(flash, 1.5f) * 1.2f);
	Constants.FlashColor = D3DXVECTOR4(lightning->Constants.Colour.x, lightning->Constants.Colour.y, lightning->Constants.Colour.z,
		(std::max)(lightning->Constants.Light.x, 3000.0f));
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
	Settings.Plumes = std::clamp(TheSettingManager->GetSettingF(main, "Plumes"), 0.0f, 1.0f);
	Settings.PlumeScale = std::clamp(TheSettingManager->GetSettingF(main, "PlumeScale"), 500.0f, 8000.0f);
	Settings.WindSpeed = std::clamp(TheSettingManager->GetSettingF(main, "WindSpeed"), 0.0f, 5000.0f);
	Settings.MinWindSpeed = std::clamp(TheSettingManager->GetSettingF(main, "MinWindSpeed"), 0.0f, 5000.0f);
	Settings.Stretch = std::clamp(TheSettingManager->GetSettingF(main, "Stretch"), 1.0f, 8.0f);
	Settings.Churn = std::clamp(TheSettingManager->GetSettingF(main, "Churn"), 0.0f, 2.0f);
	Settings.Warmth = std::clamp(TheSettingManager->GetSettingF(main, "Warmth"), 0.0f, 1.0f);
	Settings.FogTint = std::clamp(TheSettingManager->GetSettingF(main, "FogTint"), 0.0f, 1.0f);
	Settings.MaxSaturation = std::clamp(TheSettingManager->GetSettingF(main, "MaxSaturation"), 0.0f, 2.0f);
	Settings.WallDensity = std::clamp(TheSettingManager->GetSettingF(main, "WallDensity"), 0.1f, 4.0f);
	Settings.DustColor[0] = std::clamp(TheSettingManager->GetSettingF(main, "DustColorR"), 0.0f, 1.0f);
	Settings.DustColor[1] = std::clamp(TheSettingManager->GetSettingF(main, "DustColorG"), 0.0f, 1.0f);
	Settings.DustColor[2] = std::clamp(TheSettingManager->GetSettingF(main, "DustColorB"), 0.0f, 1.0f);
	Settings.SunScattering = std::clamp(TheSettingManager->GetSettingF(main, "SunScattering"), 0.0f, 10.0f);
	Settings.Brightness = std::clamp(TheSettingManager->GetSettingF(main, "Brightness"), 0.0f, 10.0f);
	Settings.GradeInStorm = std::clamp(TheSettingManager->GetSettingF(main, "GradeInStorm"), 0.0f, 1.0f);
	Settings.FadeSpeed = std::clamp(TheSettingManager->GetSettingF(main, "FadeSpeed"), 0.01f, 10.0f);
	Settings.LightScattering = std::clamp(TheSettingManager->GetSettingF(main, "LightScattering"), 0.0f, 20.0f);
	Settings.EmissiveThreshold = std::clamp(TheSettingManager->GetSettingF(main, "EmissiveThreshold"), 0.0f, 50.0f);
	Settings.EmissiveDistance = std::clamp(TheSettingManager->GetSettingF(main, "EmissiveDistance"), 0.0f, 5000.0f);
	Settings.Steps = (float)std::clamp(TheSettingManager->GetSettingI(main, "Steps"), 4, 12);
	Settings.SoftEdges = TheSettingManager->GetSettingI(main, "SoftEdges") != 0;
	Settings.ForceStorm = TheSettingManager->GetSettingI(main, "ForceStorm") != 0;
	Settings.FixedTime = TheSettingManager->GetSettingF(main, "FixedTime");
	Settings.HalfRes = TheSettingManager->GetSettingI(main, "HalfRes") != 0;
	// the half resolution pass needs the noise texture (a sampler without a file reads black): without it, the old pass
	NoiseAvailable = GetFileAttributesA(NoiseFile) != INVALID_FILE_ATTRIBUTES;
	static bool noiseWarned = false;
	if (Settings.HalfRes && !NoiseAvailable && !noiseWarned) {
		noiseWarned = true;
		Logger::Log("Sandstorm: %s not found, the full resolution pass is used", NoiseFile);
	}
	Settings.HalfResSteps = (float)std::clamp(TheSettingManager->GetSettingI(main, "HalfResSteps"), 8, 24);
	Settings.Temporal = std::clamp(TheSettingManager->GetSettingF(main, "Temporal"), 0.0f, 0.95f);
	Settings.SunDim = std::clamp(TheSettingManager->GetSettingF(main, "SunDim"), 0.0f, 1.0f);
	Settings.GroundSand = std::clamp(TheSettingManager->GetSettingF(main, "GroundSand"), 0.0f, 4.0f);
	Settings.GustStrength = std::clamp(TheSettingManager->GetSettingF(main, "GustStrength"), 0.0f, 1.0f);
	Settings.GustPeriod = std::clamp(TheSettingManager->GetSettingF(main, "GustPeriod"), 2.0f, 60.0f);
	Settings.Front = TheSettingManager->GetSettingI(main, "Front") != 0;
	Settings.FrontDistance = std::clamp(TheSettingManager->GetSettingF(main, "FrontDistance"), 12000.0f, 420000.0f);
	Settings.FrontHeight = std::clamp(TheSettingManager->GetSettingF(main, "FrontHeight"), 2000.0f, 100000.0f);
	Settings.ForceFront = std::clamp(TheSettingManager->GetSettingF(main, "ForceFront"), -600.0f, 600.0f);
	if (Settings.ForceFront != 0.0f) PendingFront = Settings.ForceFront;
	Settings.DryLightning = std::clamp(TheSettingManager->GetSettingI(main, "DryLightning"), 0, 3);
	Settings.LampBeams = std::clamp(TheSettingManager->GetSettingF(main, "LampBeams"), 0.0f, 4.0f);
#ifdef NVR_DEV
	Settings.Debug = std::clamp(TheSettingManager->GetSettingI(main, "Debug"), 0, 4);
#endif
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

// A warm grade turns the dust amber, so the grade is partly taken back as the storm closes in.
float SandstormEffect::GradeKeep() {
	if (!Enabled || !Effect || !ShouldRender()) return 1.0f;
	return 1.0f + (Settings.GradeInStorm - 1.0f) * std::clamp(Intensity * Share, 0.0f, 1.0f);
}

// For the sand that piles up (SnowAccumulation): the weather's sandstorm share, whether or not this effect is on.
float SandstormEffect::StormAmount() {
	Sky* sky = Tes ? Tes->sky : nullptr;
	if (!sky || !TheShaderManager->GameState.isExterior) return -1.0f;
	if (Settings.ForceStorm) return 1.0f;
	static TESWeather* cached[2] = {};
	static bool storm[2] = {};
	static UInt32 settings = 0;
	TESWeather* weather[2] = { sky->firstWeather, sky->secondWeather };
	for (int i = 0; i < 2; i++) {
		if (weather[i] != cached[i] || settings != TheSettingManager->UpdateCount) { cached[i] = weather[i]; storm[i] = IsSandstorm(weather[i]); }
	}
	settings = TheSettingManager->UpdateCount;
	const float pct = std::clamp(sky->weatherPercent, 0.0f, 1.0f);
	const bool transition = weather[1] && weather[1] != weather[0];
	float amount = storm[0] ? (transition ? pct : 1.0f) : 0.0f;
	if (transition && storm[1]) amount += 1.0f - pct;
	if (Enabled && FrontSide != 0.0f) amount = Share;	// the wall says where the storm is
	return (std::min)(amount, 1.0f);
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

	// storm front: forced (testing), or the weather turning into a sandstorm (the wall arrives) or out of one (it moves off)
	if (PendingFront != 0.0f) {
		if (exterior) {
			FrontSeconds = fabsf(PendingFront);
			ForcedSide = PendingFront > 0.0f ? 1.0f : -1.0f;
			FrontClock = 0.0f;
			Logger::Log("Sandstorm: forced front %s, %.0f s", ForcedSide > 0.0f ? "arriving" : "leaving", FrontSeconds);
		}
		PendingFront = Settings.ForceFront = 0.0f;
		TheSettingManager->SetSettingF("Shaders.Sandstorm.Main", "ForceFront", 0.0f);	// one-shot
	}
	if (!exterior) FrontSeconds = 0.0f;
	float frontProgress = -1.0f;
	float side = 0.0f;
	if (FrontSeconds > 0.0f) {
		FrontClock += elapsed;
		frontProgress = FrontClock / FrontSeconds;
		if (frontProgress >= 1.0f) { FrontSeconds = 0.0f; frontProgress = -1.0f; }
		else side = ForcedSide;
	}
	else if (Settings.Front && !Settings.ForceStorm && exterior && WorldSky && FirstIsStorm != SecondIsStorm &&
		WorldSky->secondWeather && WorldSky->secondWeather != WorldSky->firstWeather) {
		const float pct = std::clamp(WorldSky->weatherPercent, 0.0f, 1.0f);
		if (pct < 1.0f) { frontProgress = pct; side = FirstIsStorm ? 1.0f : -1.0f; }
	}
	const bool front = side != 0.0f;
	const bool left = FrontSide < 0.0f && !front;	// a leaving wall has just gone: nothing of the storm is left
	if (side != FrontSide) {
		Logger::Log("Sandstorm: front %s", side > 0.0f ? "on its way" : side < 0.0f ? "moving off" : "over");
		if (front && FrontSide == 0.0f) {	// hold the wind for as long as this front is up
			float direction = WorldSky ? WorldSky->windDirection : 0.0f;
			if (direction > 6.3f) direction *= 0.0174532925f;
			FrontWindX = sinf(direction);
			FrontWindY = cosf(direction);
		}
		FrontSide = side;
	}
	if (front) Intensity = target = 1.0f;	// the wall, not the strength, says where the storm is
	if (left) Intensity = target = 0.0f;

	const float step = Settings.FadeSpeed * elapsed;
	Intensity = Intensity < target ? (std::min)(target, Intensity + step) : (std::max)(target, Intensity - step);
	if (!exterior) Intensity = 0.0f;

	float windDirection = WorldSky ? WorldSky->windDirection : 0.0f;
	if (windDirection > 6.3f) windDirection *= 0.0174532925f;
	const float windSpeed = WorldSky ? std::clamp(WorldSky->windSpeed, 0.0f, 1.0f) : 0.5f;

	Time = fmod(Time + elapsed, 3600.0);
	if (Settings.FixedTime >= 0.0f) Time = (std::min)((double)Settings.FixedTime, 3600.0);

	// gust envelope: two layers of smooth noise, with the contrast raised so lulls and gusts read
	const bool fixed = Settings.FixedTime >= 0.0f;
	GustClock = fixed ? Time : GustClock + elapsed;
	auto noise = [](double x) {
		const double i = floor(x);
		const float f = (float)(x - i);
		auto at = [](double n) { const double v = sin(n * 127.1 + 311.7) * 43758.5453; return (float)(v - floor(v)); };
		const float a = at(i), b = at(i + 1.0);
		return a + (b - a) * f * f * (3.0f - 2.0f * f);
	};
	const float wave = 0.7f * noise(GustClock / Settings.GustPeriod) + 0.3f * noise(GustClock / (Settings.GustPeriod * 0.37) + 17.0);
	const float lift = std::clamp((wave - 0.25f) * 2.0f, 0.0f, 1.0f);
	Gust = lift * lift * (3.0f - 2.0f * lift);
	const float swing = Settings.GustStrength * (Gust * 2.0f - 1.0f);
#ifdef NVR_DEV
	if (Settings.GustStrength > 0.0f && Intensity > 0.0f && fabs(GustClock - GustLogged) > 2.0) {
		GustLogged = GustClock;
		Logger::Log("Sandstorm: gust %.2f, wind blows toward heading %.0f", Gust, WorldSky ? fmod(WorldSky->windDirection > 6.3f ? WorldSky->windDirection : WorldSky->windDirection * 57.29578f, 360.0f) : 0.0f);
	}
#endif

	Constants.Data = D3DXVECTOR4(Intensity, 3.0f / Settings.Visibility * (1.0f + 0.4f * swing), Settings.Visibility, Settings.HeightFalloff);
	Constants.Wind.x = front ? FrontWindX : sinf(windDirection);
	Constants.Wind.y = front ? FrontWindY : cosf(windDirection);
	Constants.Wind.z = Settings.MinWindSpeed + (Settings.WindSpeed - Settings.MinWindSpeed) * windSpeed;
	Constants.Wind.w = (float)Time;
	const double gustSpeed = Constants.Wind.z * 0.6 * swing;
	if (!fixed) GustTravel = fmod(GustTravel + gustSpeed * elapsed, 1.0e6);
	Constants.Gust = D3DXVECTOR4((float)GustTravel, (float)CreepPhase[0], (float)CreepPhase[1], Gust);

	// the front's place. Arriving: it starts FrontDistance upwind and passes the camera at about 3/4 of the way.
	// Leaving: the storm's trailing edge starts just upwind, passes the camera and goes off downwind.
	const float edge = 1500.0f;
	const float distance = !front ? 0.0f : Settings.FrontDistance * ((side > 0.0f ? 1.0f : 0.3f) - 1.3f * frontProgress);
	Share = 1.0f;
	if (front) {
		const float s = std::clamp((edge - distance) / (2.0f * edge), 0.0f, 1.0f);	// smoothstep(d - w, d + w, 0)
		const float arrived = s * s * (3.0f - 2.0f * s);
		Share = side > 0.0f ? arrived : 1.0f - arrived;
	}
	const float shown = !front ? 0.0f : std::clamp(side > 0.0f ? frontProgress / 0.08f : (1.0f - frontProgress) / 0.2f, 0.0f, 1.0f);
	Constants.Front = D3DXVECTOR4(distance, edge, side, Share);
	Constants.Front2 = D3DXVECTOR4(Settings.FrontHeight, 0.97f * shown, Settings.LampBeams, Settings.WallDensity);

	// half resolution path: the dust pattern is held in the wind's frame around the camera. The phase adds up the camera's own
	// movement and the wind's, in noise tiles, wrapped where every sampling scale the shader uses repeats.
	const D3DXVECTOR3 camera(TheRenderManager->CameraPosition.x, TheRenderManager->CameraPosition.y, TheRenderManager->CameraPosition.z);
	{
		D3DXVECTOR3 step = camera - PhaseCamera;
		if (D3DXVec3Length(&step) > 4000.0f) step = D3DXVECTOR3(0, 0, 0);	// a load or a teleport
		PhaseCamera = camera;
		const double wx = Constants.Wind.x, wy = Constants.Wind.y;
		const double along = step.x * wx + step.y * wy, across = -step.x * wy + step.y * wx;
		const double speed = fixed ? 0.0 : Constants.Wind.z + gustSpeed;
		const double tile = Settings.PlumeScale * 4.0;	// the noise volume's red channel has 4 cells per tile
		auto wrap = [](double& v, double add, double range) { v = fmod(v + add, range); };
		wrap(DustPhase[0], (along - speed * elapsed) / (tile * Settings.Stretch), 8.0);
		wrap(DustPhase[1], across / tile, 8.0);
		wrap(DustPhase[2], speed * 0.1 * Settings.Churn * elapsed / tile, 1.0);
		// the soft patches blowing past close by: a little faster than the dust
		wrap(NearPhase[0], (step.x - wx * speed * 1.3 * elapsed) / NearTile, 1.0);
		wrap(NearPhase[1], (step.y - wy * speed * 1.3 * elapsed) / NearTile, 1.0);
		wrap(NearPhase[2], step.z / NearTile, 1.0);
		// the sand creeping on the ground, in world space: much slower than the dust in the air
		wrap(CreepPhase[0], wx * speed * CreepSpeed * elapsed / CreepTile, 1.0);
		wrap(CreepPhase[1], wy * speed * CreepSpeed * elapsed / CreepTile, 1.0);
		Constants.Gust.y = (float)CreepPhase[0];
		Constants.Gust.z = (float)CreepPhase[1];
		if (!fixed) {
			DriftStep.x += (float)(wx * speed * elapsed);
			DriftStep.y += (float)(wy * speed * elapsed);
		}
		Constants.Drift = D3DXVECTOR4((float)DustPhase[0], (float)DustPhase[1], (float)DustPhase[2], Settings.Churn);
		Constants.Near = D3DXVECTOR4((float)NearPhase[0], (float)NearPhase[1], (float)NearPhase[2], 0.0f);
	}
	// the dust grain's single scattering albedo: DustColor at the default Warmth, nearer white below it, warmer above
	float albedo[3];
	for (int i = 0; i < 3; i++) albedo[i] = std::clamp(1.0f - (1.0f - Settings.DustColor[i]) * Settings.Warmth * 4.0f, 0.05f, 0.97f);
	Constants.Color = D3DXVECTOR4(albedo[0], albedo[1], albedo[2], Settings.Brightness);
	Constants.Tone = D3DXVECTOR4(Settings.FogTint, Settings.MaxSaturation, 0.0f, Settings.SunDim);
	Constants.Layers.x = Settings.GroundSand;
	Constants.Layers.y = GroundDust;
	Constants.Layers.z = Settings.HalfResSteps;
	Constants.Shape = D3DXVECTOR4(Settings.Plumes, Settings.PlumeScale, Settings.Stretch, Settings.SunScattering);
	// x light scattering, y sun light scale, z ambient scale (the PBR scales when PBR is on, else 1)
	PBRShaders* pbr = TheShaderManager->Shaders.PBR;
	const bool pbrOn = pbr && pbr->Enabled;
	Constants.Lights = D3DXVECTOR4(Settings.LightScattering, pbrOn ? pbr->Constants.Data.z : 1.0f, pbrOn ? pbr->Constants.Data.w : 1.0f, (float)Settings.Debug);
	Constants.Emissive = D3DXVECTOR4(Settings.EmissiveThreshold, Settings.EmissiveDistance, 0.0f, 0.0f);
	Constants.Quality = D3DXVECTOR4(Settings.Steps, 3.0f, Settings.SoftEdges ? 1.0f : 0.0f, 0.0f);
	Constants.Water = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);

	// the top-down height map: the ground under the dust, and shelter (walls and rocks)
	ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors;
	const bool cover = shadows && shadows->Enabled && Intensity > 0.0f;
	if (cover) TheShaderManager->orthoRequired = true;
	Constants.Cover = D3DXVECTOR4(cover ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
	// the dust field map: centred on the camera, snapped to its texels; depth 0..1 of the height map spans 2 x its radius
	const float radius = shadows ? shadows->ShadowMaps[ShadowsExteriorEffect::MapOrtho].ShadowMapCascadeCenterRadius.w : 0.0f;
	const float texel = FieldSize / FieldRes;
	const float foot = Player ? std::clamp(Player->pos.z - camera.z, -400.0f, 0.0f) : -120.0f;
	Constants.Field = D3DXVECTOR4(floorf(camera.x / texel + 0.5f) * texel - camera.x, floorf(camera.y / texel + 0.5f) * texel - camera.y,
		foot, radius > 1.0f ? radius * 2.0f : 6000.0f);
}

bool SandstormEffect::ShouldRender() {
	return !TheSettingManager->Original() && Intensity > 0.001f && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater;
}
