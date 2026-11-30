// UNOFFICIAL: volumetric clouds. Ported from Vegas Shaders (adeesababa), commit 2bf51104 (GPL-3.0-or-later, same license
// as NVR). Trimmed to the D3D9 path: March / MarchFixedExit, Temporal, Composite and the weather LayerProbe.
#include "VolumetricClouds.h"
#include "../core/GpuProfiler.h"
#include <fstream>
#include <random>

static bool LookFileExists(const std::string& path);

void VolumetricCloudsEffect::UpdateSettings() {
	const SettingsStruct before = Settings;
	const char* section = "Shaders.VolumetricClouds.Main";
	Settings.Base = std::clamp(TheSettingManager->GetSettingF(section, "CloudBase"), 200.0f, 8000.0f);
	Settings.Thickness = std::clamp(TheSettingManager->GetSettingF(section, "Thickness"), 100.0f, 6000.0f);
	Settings.Coverage[0] = std::clamp(TheSettingManager->GetSettingF(section, "CoveragePleasant"), 0.0f, 1.0f);
	Settings.Coverage[1] = std::clamp(TheSettingManager->GetSettingF(section, "CoverageCloudy"), 0.0f, 1.0f);
	Settings.Coverage[2] = std::clamp(TheSettingManager->GetSettingF(section, "CoverageRainy"), 0.0f, 1.0f);
	Settings.Coverage[3] = std::clamp(TheSettingManager->GetSettingF(section, "CoverageSnow"), 0.0f, 1.0f);
	// fair weather piles up into heaps, rain and snow spread into flat grey layers
	Settings.TypeBias[0] = 0.2f; Settings.TypeBias[1] = 0.0f; Settings.TypeBias[2] = -0.4f; Settings.TypeBias[3] = -0.4f;
	Settings.CoverageScale = std::clamp(TheSettingManager->GetSettingF(section, "CoverageScale"), 0.0f, 2.0f);
	Settings.Density = std::clamp(TheSettingManager->GetSettingF(section, "Density"), 0.05f, 5.0f);
	Settings.ShapeSize = std::clamp(TheSettingManager->GetSettingF(section, "ShapeSize"), 500.0f, 50000.0f);
	Settings.DetailSize = std::clamp(TheSettingManager->GetSettingF(section, "DetailSize"), 50.0f, 10000.0f);
	Settings.WeatherSize = std::clamp(TheSettingManager->GetSettingF(section, "WeatherSize"), 2000.0f, 200000.0f);
	Settings.Erosion = std::clamp(TheSettingManager->GetSettingF(section, "Erosion"), 0.0f, 1.0f);
	Settings.SunStrength = std::clamp(TheSettingManager->GetSettingF(section, "SunStrength"), 0.0f, 10.0f);
	Settings.AmbientStrength = std::clamp(TheSettingManager->GetSettingF(section, "AmbientStrength"), 0.0f, 10.0f);
	Settings.Forward = std::clamp(TheSettingManager->GetSettingF(section, "ForwardScattering"), 0.0f, 0.95f);
	Settings.Steps = std::clamp(TheSettingManager->GetSettingI(section, "Steps"), 8, 64);	// the shader's loop stops at 64
	Settings.MaxDistance = std::clamp(TheSettingManager->GetSettingF(section, "MaxDistance"), 5000.0f, 200000.0f);
	Settings.HazeDistance = std::clamp(TheSettingManager->GetSettingF(section, "HazeDistance"), 1000.0f, 200000.0f);
	Settings.WindSpeed = std::clamp(TheSettingManager->GetSettingF(section, "WindSpeed"), 0.0f, 20.0f);
	Settings.Evolution = std::clamp(TheSettingManager->GetSettingF(section, "Evolution"), 0.0f, 50.0f);
	Settings.History = std::clamp(TheSettingManager->GetSettingF(section, "History"), 0.0f, 0.95f);
	Settings.Brightness = std::clamp(TheSettingManager->GetSettingF(section, "Brightness"), 0.0f, 5.0f);
	Settings.EdgeSharpness = std::clamp(TheSettingManager->GetSettingF(section, "EdgeSharpness"), 1.0f, 8.0f);
	Settings.ShapeSmoothing = std::clamp(TheSettingManager->GetSettingF(section, "ShapeSmoothing"), 0.0f, 3.0f);
	Settings.Turbulence = std::clamp(TheSettingManager->GetSettingF(section, "Turbulence"), 0.0f, 2.0f);
	Settings.DetailSmoothness = std::clamp(TheSettingManager->GetSettingF(section, "DetailSmoothness"), 0.0f, 1.0f);
	Settings.HideGameClouds = TheSettingManager->GetSettingI(section, "HideGameClouds") != 0;
	Settings.GameTime = TheSettingManager->GetSettingI(section, "GameTime") != 0;
	Settings.CumulusShape = std::clamp(TheSettingManager->GetSettingF(section, "CumulusShape"), 0.0f, 1.0f);
	Settings.Sharpness = std::clamp(TheSettingManager->GetSettingF(section, "Sharpness"), 0.0f, 3.0f);
	Settings.FromWeatherTextures = std::clamp(TheSettingManager->GetSettingF(section, "FromWeatherTextures"), 0.0f, 1.0f);
	Settings.FixedMarchExit = TheSettingManager->GetSettingI(section, "FixedMarchExit") != 0;
	Settings.WeatherTint = std::clamp(TheSettingManager->GetSettingF(section, "WeatherTint"), 0.0f, 1.0f);
	Settings.WaterReflections = std::clamp(TheSettingManager->GetSettingF(section, "WaterReflections"), 0.0f, 1.0f);
	Settings.ReflectionDebug = std::clamp(TheSettingManager->GetSettingI(section, "ReflectionDebug"), 0, 2);
	Settings.Shadows = std::clamp(TheSettingManager->GetSettingF(section, "Shadows"), 0.0f, 1.0f);
	Settings.ShadowRange = std::clamp(TheSettingManager->GetSettingF(section, "ShadowRange"), 4000.0f, 100000.0f);
	Settings.TransitionSeconds = std::clamp(TheSettingManager->GetSettingF(section, "TransitionSeconds"), 0.0f, 600.0f);
	Settings.LooksEnabled = TheSettingManager->GetSettingI(section, "LooksEnabled") != 0;
	Settings.LookQuality = std::clamp(TheSettingManager->GetSettingI(section, "LookQuality"), 0, 1);
	Settings.LookMapFormat = std::clamp(TheSettingManager->GetSettingI(section, "LookMapFormat"), 0, 2);
	Settings.GlowCap = std::clamp(TheSettingManager->GetSettingF(section, "GlowCap"), 0.02f, 10.0f);
	Settings.LookChangeHours = std::clamp(TheSettingManager->GetSettingF(section, "LookChangeHours"), 0.0f, 48.0f);
	Settings.LookFadeSeconds = std::clamp(TheSettingManager->GetSettingF(section, "LookFadeSeconds"), 0.0f, 600.0f);
	{
		char force[160];
		TheSettingManager->GetSettingS(section, "ForceLook", force);
		Settings.ForceLook = force[0] == '"' ? std::string() : std::string(force);
	}
	Settings.CirrusStrength = std::clamp(TheSettingManager->GetSettingF(section, "CirrusStrength"), 0.0f, 2.0f);
	Settings.CirrusAltitude = std::clamp(TheSettingManager->GetSettingF(section, "CirrusAltitude"), 3000.0f, 20000.0f);
	Settings.CirrusSize = std::clamp(TheSettingManager->GetSettingF(section, "CirrusSize"), 10000.0f, 400000.0f);
	// A change of the settings the coverage comes from shows at once (not eased in over a minute like a weather change).
	// Kept cheap: this runs on every fast setting write (preset blends).
	if (memcmp(before.Coverage, Settings.Coverage, sizeof(Settings.Coverage)) || before.FromWeatherTextures != Settings.FromWeatherTextures)
		coverage = -1.0f;
}

void VolumetricCloudsEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_CloudsShape", &Constants.Shape);
	TheShaderManager->RegisterConstant("TESR_CloudsNoise", &Constants.Noise);
	TheShaderManager->RegisterConstant("TESR_CloudsLight", &Constants.Light);
	TheShaderManager->RegisterConstant("TESR_CloudsWind", &Constants.Wind);
	TheShaderManager->RegisterConstant("TESR_CloudsMarch", &Constants.March);
	TheShaderManager->RegisterConstant("TESR_CloudsLayout", &Constants.Layout);
	TheShaderManager->RegisterConstant("TESR_CloudsBlocks", &Constants.Blocks);
	TheShaderManager->RegisterConstant("TESR_CloudsHide", &Constants.Hide);
	TheShaderManager->RegisterConstant("TESR_CloudsLook", &Constants.Look);
	TheShaderManager->RegisterConstant("TESR_CloudsPrevViewProj", (D3DXVECTOR4*)&Constants.PrevViewProj);
	TheShaderManager->RegisterConstant("TESR_CloudsDetail", &Constants.Detail);
	TheShaderManager->RegisterConstant("TESR_CloudsMotion", &Constants.Motion);
	TheShaderManager->RegisterConstant("TESR_CloudsTint", &Constants.Tint);
	TheShaderManager->RegisterConstant("TESR_CloudsShadow", &Constants.Shadow);
	TheShaderManager->RegisterConstant("TESR_CloudsBlend", &Constants.Blend);
	TheShaderManager->RegisterConstant("TESR_CloudsCirrus", &Constants.Cirrus);
	TheShaderManager->RegisterConstant("TESR_CloudsReflectInvVP", (D3DXVECTOR4*)&Constants.ReflectInvVP);
	TheShaderManager->RegisterConstant("TESR_CloudsHistoryViewProj", (D3DXVECTOR4*)&Constants.HistoryViewProj);
	TheShaderManager->RegisterConstant("TESR_CloudsReflectData", &Constants.ReflectData);
	TheShaderManager->RegisterConstant("TESR_CloudsGlow", &Glow.Position);
	TheShaderManager->RegisterConstant("TESR_CloudsGlowColor", &Glow.Colour);
}

void VolumetricCloudsEffect::RegisterTextures() {
	// Resolution (read once, at start): the march grid at a quarter (0) or half (1) of the screen size each way.
	const int resolution = std::clamp(TheSettingManager->GetSettingI("Shaders.VolumetricClouds.Main", "Resolution"), 0, 1);
	const float scale = resolution == 1 ? 0.5f : 0.25f;
	lowWidth = (std::max)(2u, (UINT)ceilf(TheRenderManager->width * scale));
	lowHeight = (std::max)(2u, (UINT)ceilf(TheRenderManager->height * scale));
	blockWidth = (lowWidth + 1) / 2;
	blockHeight = (lowHeight + 1) / 2;
	TheTextureManager->InitTexture("TESR_CloudCurrent", &Textures.CurrentTexture, &Textures.CurrentSurface, blockWidth, blockHeight, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_CloudHistory0", &Textures.HistoryTexture[0], &Textures.HistorySurface[0], lowWidth, lowHeight, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVR_CloudHistory1", &Textures.HistoryTexture[1], &Textures.HistorySurface[1], lowWidth, lowHeight, D3DFMT_A16B16G16R16F);
	Textures.HistoryRead = Textures.HistoryTexture[0];
	TheTextureManager->RegisterTexture("TESR_CloudHistory", (IDirect3DBaseTexture9**)&Textures.HistoryRead);
	// Cloud looks: slot A = TESR_CloudWeather / Shape / Detail, slot B = the same + "B", all bound through pointers. They start on
	// the default look (today's textures); the library, if wanted, is loaded now (never mid-game, except the first switch-on).
	defaultLook.name = "(default)";
	defaultLook.map = TheTextureManager->GetFileTexture("Data\\Textures\\Effects\\CloudWeather.dds", TextureRecord::TextureRecordType::PlanarBuffer);
	defaultLook.shape = TheTextureManager->GetFileTexture("Data\\Textures\\Effects\\CloudShape.dds", TextureRecord::TextureRecordType::VolumeBuffer);
	defaultLook.detail = TheTextureManager->GetFileTexture("Data\\Textures\\Effects\\CloudDetail.dds", TextureRecord::TextureRecordType::VolumeBuffer);
	lookA = &defaultLook;
	// a stand-in for the cirrus slots of looks with no cirrus (their density is 0, but a slot is never left unbound)
	if (LookFileExists("Data\\Textures\\Effects\\Clouds\\Cirrus\\wisps.dds"))
		standInCirrus = TheTextureManager->GetFileTexture("Data\\Textures\\Effects\\Clouds\\Cirrus\\wisps.dds", TextureRecord::TextureRecordType::PlanarBuffer);
	BindSlots();
	TheTextureManager->RegisterTexture("TESR_CloudWeather", &Textures.WeatherA);
	TheTextureManager->RegisterTexture("TESR_CloudShape", &Textures.ShapeA);
	TheTextureManager->RegisterTexture("TESR_CloudDetail", &Textures.DetailA);
	TheTextureManager->RegisterTexture("TESR_CloudWeatherB", &Textures.WeatherB);
	TheTextureManager->RegisterTexture("TESR_CloudShapeB", &Textures.ShapeB);
	TheTextureManager->RegisterTexture("TESR_CloudDetailB", &Textures.DetailB);
	TheTextureManager->RegisterTexture("TESR_CloudCirrus", &Textures.CirrusA);
	TheTextureManager->RegisterTexture("TESR_CloudCirrusB", &Textures.CirrusB);
	if (TheSettingManager->GetSettingI("Shaders.VolumetricClouds.Main", "LooksEnabled") != 0) {
		Settings.LookQuality = std::clamp(TheSettingManager->GetSettingI("Shaders.VolumetricClouds.Main", "LookQuality"), 0, 1);
		Settings.LookMapFormat = std::clamp(TheSettingManager->GetSettingI("Shaders.VolumetricClouds.Main", "LookMapFormat"), 0, 2);
		LoadLooks();
	}
	// weather sync: the layer probe's 1 x 1 target and its copy the CPU can read
	TheTextureManager->InitTexture("NVR_CloudProbe", &Textures.ProbeTexture, &Textures.ProbeSurface, 1, 1, D3DFMT_A8R8G8B8);
	TheRenderManager->device->CreateOffscreenPlainSurface(1, 1, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &probeReadback, nullptr);
	// cloud shadow map (read once, at start): one channel is read
	int shadowSize = TheSettingManager->GetSettingI("Shaders.VolumetricClouds.Main", "ShadowResolution");
	shadowSize = shadowSize >= 2048 ? 2048 : shadowSize >= 1024 ? 1024 : shadowSize >= 512 ? 512 : 256;
	shadowMapSize = shadowSize;
	TheTextureManager->InitTexture("TESR_CloudShadow", &Textures.ShadowTexture, &Textures.ShadowSurface, shadowSize, shadowSize, D3DFMT_R16F);
	Constants.Layout.x = 1.0f / lowWidth;
	Constants.Layout.y = 1.0f / lowHeight;
	Constants.Blocks.x = 1.0f / blockWidth;
	Constants.Blocks.y = 1.0f / blockHeight;
	D3DXMatrixIdentity(&lastViewProj);
	Logger::Log("VolumetricClouds: march grid %ux%u (Resolution %d), blocks %ux%u", lowWidth, lowHeight, resolution, blockWidth, blockHeight);
}

// The weather's precipitation model path (its rain / snow particle nif), lower case; "" when it has none or it cannot be read.
static bool PrecipitationModel(TESWeather* weather, char* out, size_t size) {
	out[0] = 0;
	__try {
		const char* path = weather->model.nifPath.m_data;
		if (!path) return false;
		size_t n = 0;
		for (; n + 1 < size && path[n]; n++) out[n] = (char)tolower((unsigned char)path[n]);
		out[n] = 0;
		return n > 0;
	}
	__except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
}

// Why a weather counts as rainy (the type alone is not enough: CloudyWeather2 is typed Cloudy and rains): 0 not rainy, 1 its type is
// Rainy, 2 it has a rain / storm precipitation model, 3 it has lightning (lightningFrequency 1..254). Snow stays snow.
static int RainReason(TESWeather* weather) {
	if (!weather) return 0;
	const UInt8 type = weather->GetWeatherType();
	if (type == TESWeather::WeatherType::kType_Snow) return 0;
	if (type == TESWeather::WeatherType::kType_Rainy) return 1;
	char model[260];
	if (PrecipitationModel(weather, model, sizeof(model)) && (strstr(model, "rain") || strstr(model, "storm") || strstr(model, "precip"))) return 2;
	// 255 is the editor default for "no lightning" (every ordinary weather carries it), so only 1..254 counts
	if (weather->lightningFrequency > 0 && weather->lightningFrequency < 255) return 3;
	return 0;
}
static const char* RainReasonName(int reason) {
	static const char* names[4] = { "dry", "weather type Rainy", "rain precipitation model", "lightning frequency 1-254" };
	return names[reason & 3];
}

// Index into the per-weather settings: 0 pleasant, 1 cloudy, 2 rainy, 3 snow. A weather that rains (RainReason) is rainy whatever its type.
static int WeatherIndex(TESWeather* weather) {
	if (!weather) return 0;
	if (RainReason(weather)) return 2;
	switch (weather->GetWeatherType()) {
	case TESWeather::WeatherType::kType_Cloudy: return 1;
	case TESWeather::WeatherType::kType_Snow: return 3;
	default: return 0;
	}
}

// Weather sync. The weather type alone is a poor guide: weather mods often mark overcast skies "pleasant" and light ones
// "cloudy". The weather's own cloud layers say how cloudy its sky really is, so the coverage is taken from those textures:
// how much of each is cloud (mean alpha), with the layers stacked (1 - the product of what each leaves clear).

static std::string NormalTexturePath(const char* path) {
	std::string s = path ? path : "";
	for (char& c : s) c = c == '/' ? '\\' : (char)tolower((unsigned char)c);
	if (s.rfind("data\\", 0) == 0) s.erase(0, 5);
	if (s.rfind("textures\\", 0) == 0) s.erase(0, 9);
	return s;
}

// A texture format with an alpha channel: an opaque one says nothing about how cloudy it is.
static bool HasAlpha(D3DFORMAT format) {
	switch (format) {
	case D3DFMT_DXT1: case D3DFMT_X8R8G8B8: case D3DFMT_R8G8B8: case D3DFMT_R5G6B5: case D3DFMT_X1R5G5B5: case D3DFMT_L8: return false;
	default: return true;
	}
}

// The sky's cloud layer j: its sky shader property (the game keeps the current textures there).
static SkyShaderProperty* CloudLayer(Sky* sky, int j) {
	NiGeometry* layer = (NiGeometry*)sky->clouds->layers[j];
	if (!layer) return nullptr;
	SkyShaderProperty* property = layer->propertyState.GetShadeProperty<SkyShaderProperty>();
	return property && property->eSkyObjectType == SkyShaderProperty::SO_CLOUDS ? property : nullptr;
}

// A source texture's file name (NiSourceTexture's own path, +0x30), copied under SEH: the sky's layers in some setups
// carry no texture name of their own (A Blue Moon). False when there is none or it cannot be read.
static bool CopySourceTextureName(NiTexture* texture, char* out, size_t size) {
	out[0] = 0;
	__try {
		const char* name = ((NiSourceTexture*)texture)->ddsPath1;
		if (!name) return false;
		size_t n = 0;
		for (; n + 1 < size && name[n]; n++) out[n] = name[n];
		out[n] = 0;
		return n > 0;
	}
	__except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
}

// True when loaded (a texture path as the game holds it) ends with the weather's layer path.
static bool SamePath(const std::string& loaded, const std::string& path) {
	if (loaded.size() < path.size()) return false;
	const size_t start = loaded.size() - path.size();
	return loaded.compare(start, path.size(), path) == 0 && (start == 0 || loaded[start - 1] == '\\');
}

// Notes the current weather's fill once its cloud textures are loaded in the sky (each of its layers matched by path to
// one of the sky's cloud textures; the empty sky\alpha.dds counts 0 even when not loaded).
void VolumetricCloudsEffect::LearnWeatherFill(Sky* sky) {
	TESWeather* weather = sky ? sky->firstWeather : nullptr;
	if (!weather || !sky->clouds || weatherFill.count(weather)) return;
	const bool blending = sky->secondWeather && sky->secondWeather != weather && sky->weatherPercent < 0.99f;
	float layers[4] = { 0, 0, 0, 0 };
	float clear = 1.0f;
	bool unreadable = false;
	for (int i = 0; i < 4; i++) {
		const std::string path = NormalTexturePath(weather->textureLayers[i].ddsPath.m_data);
		if (path.empty() || path == "sky\\alpha.dds") continue;
		auto cached = textureFill.find(path);
		if (cached == textureFill.end()) {
			NiTexture* match = nullptr;
			char name[300];
			for (int j = 0; j < 4 && !match; j++) {
				// the layer's own texture, by the layer's texture name or else the texture's file name
				SkyShaderProperty* layer = CloudLayer(sky, j);
				if (layer && layer->spBaseTexture) {
					if (layer->strTextureName.m_data && *layer->strTextureName.m_data) {
						if (SamePath(NormalTexturePath(layer->strTextureName.m_data), path)) match = layer->spBaseTexture;
					}
					else if (CopySourceTextureName(layer->spBaseTexture, name, sizeof(name)) && SamePath(NormalTexturePath(name), path)) match = layer->spBaseTexture;
				}
				// the sky's own cloud texture slots (both weathers' textures while a change blends), by file name
				NiSourceTexture* slot = sky->clouds->textures[j];
				if (!match && slot && CopySourceTextureName(slot, name, sizeof(name)) && SamePath(NormalTexturePath(name), path)) match = slot;
			}
			// No names at all: the sky's cloud layer i holds weather layer i's texture, once no weather change is blending.
			if (!match && !blending) {
				SkyShaderProperty* layer = CloudLayer(sky, i);
				if (layer && layer->spBaseTexture && !(layer->strTextureName.m_data && *layer->strTextureName.m_data)) match = layer->spBaseTexture;
			}
			if (!match || !match->rendererData || !match->rendererData->dTexture) {
				// not loaded yet: try again next frame; after about two seconds the paths are logged once
				// still no texture after about three seconds: this layer is left out (its type and the other layers decide)
				if (learnTries >= 180) {
					textureFill.emplace(path, -1.0f);
					Logger::Log("VolumetricClouds: weather %08X: cloud layer %d '%s' never showed up in the sky: left out", weather->refID, i, path.c_str());
					learnTries = 0;
					continue;
				}
				if (++learnTries == 120) {
					Logger::Log("VolumetricClouds: weather %08X: its cloud layer '%s' is not among the sky's loaded cloud textures yet:", weather->refID, path.c_str());
					for (int j = 0; j < 4; j++) {
						NiGeometry* geometry = (NiGeometry*)sky->clouds->layers[j];
						BSShaderProperty* shade = geometry ? geometry->propertyState.GetShadeProperty<BSShaderProperty>() : nullptr;
						SkyShaderProperty* sp = (SkyShaderProperty*)shade;
						NiTexture* texture = sp ? sp->spBaseTexture : nullptr;
						Logger::Log("VolumetricClouds:   sky cloud layer %d: geometry %p, shade property %p (sky type %d), texture %p (d3d %p), name '%s'; Clouds::textures %p",
							j, geometry, shade, sp ? (int)sp->eSkyObjectType : -1, texture, texture && texture->rendererData ? texture->rendererData->dTexture : nullptr,
							sp && sp->strTextureName.m_data ? sp->strTextureName.m_data : "", sky->clouds->textures[j]);
					}
				}
				return;
			}
			// The game's textures sit in video memory: measured on the GPU (ProbeLayer); -2 marks it waiting.
			D3DSURFACE_DESC desc = {};
			IDirect3DBaseTexture9* base = match->rendererData->dTexture;
			if (base->GetType() != D3DRTYPE_TEXTURE || FAILED(((IDirect3DTexture9*)base)->GetLevelDesc(0, &desc)) || !HasAlpha(desc.Format)) {
				textureFill.emplace(path, -1.0f);
				Logger::Log("VolumetricClouds: cloud texture %s: no alpha (format %u): left out", path.c_str(), (UINT)desc.Format);
				continue;
			}
			const UINT size = (std::max)(desc.Width, desc.Height);
			float lod = 0.0f;
			while ((size >> (UINT)(lod + 1.0f)) >= 16 && lod + 1.0f < (float)base->GetLevelCount()) lod += 1.0f;
			base->AddRef();
			probeQueue.push_back({ path, base, lod, desc.Width, desc.Height });
			textureFill.emplace(path, -2.0f);
			return;
		}
		if (cached->second == -2.0f) return;	// still being measured
		if (cached->second < 0.0f) { unreadable = true; continue; }	// no alpha: left out
		layers[i] = cached->second;
		clear *= 1.0f - cached->second;
	}
	const float fill = 1.0f - clear;
	weatherFill[weather] = unreadable && fill == 0.0f ? -1.0f : fill;	// only unreadable layers: its type decides
	float c, r, b;
	WeatherLook(weather, c, r, b);
	const char* name = weather->GetEditorName();
	static const char* types[4] = { "pleasant", "cloudy", "rainy", "snow" };
	Logger::Log("VolumetricClouds: weather %s (%08X, %s): the game's cloud layers fill %.2f %.2f %.2f %.2f, sky %.2f -> coverage %.2f",
		name && *name ? name : "(no editor id)", weather->refID, types[WeatherIndex(weather)], layers[0], layers[1], layers[2], layers[3], fill, c);
}

static float Piecewise(float x, const float (*points)[2], int count) {
	if (x <= points[0][0]) return points[0][1];
	for (int i = 1; i < count; i++)
		if (x <= points[i][0]) return std::lerp(points[i - 1][1], points[i][1], (x - points[i - 1][0]) / (points[i][0] - points[i - 1][0]));
	return points[count - 1][1];
}

// One weather's coverage, rain darkening and cloud type: from its type, then moved toward what its own cloud layers show
// (FromWeatherTextures). An empty game sky gives half the fair-weather value, vanilla's clear sky (0.13 full) the fair-weather
// value, a half-full sky the cloudy one, an overcast one (0.85) the rainy one. Rain and snow never get less than their own.
void VolumetricCloudsEffect::WeatherLook(TESWeather* weather, float& coverageOut, float& rainOut, float& biasOut) {
	const int type = WeatherIndex(weather);
	coverageOut = Settings.Coverage[type];
	rainOut = type == 2 || type == 3 ? 1.0f : 0.0f;
	biasOut = Settings.TypeBias[type];
	auto found = weather ? weatherFill.find(weather) : weatherFill.end();
	if (found == weatherFill.end() || found->second < 0.0f || Settings.FromWeatherTextures <= 0.0f) return;
	const float fill = found->second;
	const float coveragePoints[4][2] = { { 0.0f, Settings.Coverage[0] * 0.5f }, { 0.13f, Settings.Coverage[0] }, { 0.5f, Settings.Coverage[1] }, { 0.85f, Settings.Coverage[2] } };
	const float biasPoints[3][2] = { { 0.13f, Settings.TypeBias[0] }, { 0.5f, Settings.TypeBias[1] }, { 0.85f, Settings.TypeBias[2] } };
	float fromTextures = Piecewise(fill, coveragePoints, 4);
	float biasFromTextures = Piecewise(fill, biasPoints, 3);
	if (rainOut > 0.0f) { fromTextures = (std::max)(fromTextures, coverageOut); biasFromTextures = (std::min)(biasFromTextures, biasOut); }
	coverageOut = std::lerp(coverageOut, fromTextures, Settings.FromWeatherTextures);
	biasOut = std::lerp(biasOut, biasFromTextures, Settings.FromWeatherTextures);
}

// ---- Cloud looks ----
// CloudLooks.toml (Data\Textures\Effects\Clouds): [Look.<name>] (WeatherMap, ShapeSet and the multipliers of LookParams),
// [Pools] by weather type (Pleasant, Cloudy, Rainy, Snow) and [Weather."<editor id or form id>"] Pool = [...] (replaces the type pool).
// A missing file or a bad entry is logged and skipped: with no usable look the default look (today's textures) is all there is.

static std::string LowerCase(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

static bool LookFileExists(const std::string& path) { std::ifstream f(path, std::ios::binary); return f.good(); }

void VolumetricCloudsEffect::LoadLooks() {
	if (looksTried) return;
	looksTried = true;
	const std::string base = "Data\\Textures\\Effects\\Clouds\\";
	const std::string file = base + "CloudLooks.toml";
	if (!LookFileExists(file)) { Logger::Log("VolumetricClouds: no look library (%s): the default look only", file.c_str()); return; }
	try {
		auto parsed = toml::parse<toml::discard_comments, std::map>((std::string_view)file);
		const auto& root = parsed.as_table();
		auto number = [](const auto& table, const char* key, float& out) {
			auto it = table.find(key);
			if (it == table.end()) return;
			if (it->second.is_floating()) out = (float)it->second.as_floating();
			else if (it->second.is_integer()) out = (float)it->second.as_integer();
		};
		auto text = [](const auto& table, const char* key, std::string& out) {
			auto it = table.find(key);
			if (it != table.end() && it->second.is_string()) out = std::string(it->second.as_string());
		};
		auto names = [](const auto& value, std::vector<std::string>& out) {
			if (!value.is_array()) return;
			for (const auto& item : value.as_array()) if (item.is_string()) out.push_back(std::string(item.as_string()));
		};
		auto lookTable = root.find("Look");
		if (lookTable != root.end() && lookTable->second.is_table()) {
			for (const auto& entry : lookTable->second.as_table()) {
				if (!entry.second.is_table()) continue;
				const auto& t = entry.second.as_table();
				Look look;
				look.name = entry.first;
				text(t, "WeatherMap", look.weatherMap);
				text(t, "ShapeSet", look.shapeSet);
				LookParams& p = look.params;
				number(t, "Base", p.Base); number(t, "Thickness", p.Thickness); number(t, "ShapeSize", p.ShapeSize);
				number(t, "Density", p.Density); number(t, "CoverageScale", p.CoverageScale); number(t, "WeatherTile", p.WeatherTile);
				number(t, "Turbulence", p.Turbulence); number(t, "WindSpeed", p.WindSpeed); number(t, "WeatherTint", p.WeatherTint);
				number(t, "ShapeSmoothing", p.ShapeSmoothing); number(t, "CumulusShape", p.CumulusShape); number(t, "TypeBias", p.TypeBias);
				number(t, "DetailMix", p.DetailMix); number(t, "Darkness", p.Darkness); number(t, "CirrusDensity", p.CirrusDensity);
				text(t, "Cirrus", look.cirrusName);
				{ float storm = -1.0f; number(t, "Storminess", storm); p.Storminess = (int)std::lround(storm); }
				auto tint = t.find("Tint");
				if (tint != t.end() && tint->second.is_array() && tint->second.as_array().size() == 3) {
					for (int i = 0; i < 3; i++) {
						const auto& c = tint->second.as_array()[i];
						p.Tint[i] = c.is_floating() ? (float)c.as_floating() : c.is_integer() ? (float)c.as_integer() : 1.0f;
					}
				}
				// the weather map: Maps4K first with LookQuality 1, then Maps
				look.map = defaultLook.map;
				if (!look.weatherMap.empty()) {
					std::string path = base + "Maps\\" + look.weatherMap;
					// LookMapFormat (the edge A/B): 1 = the same maps as 2K BC1 (MapsBC1), 2 = as 2K uncompressed (MapsRaw2K), when that folder is installed
					if (Settings.LookMapFormat == 1 && LookFileExists(base + "MapsBC1\\" + look.weatherMap)) path = base + "MapsBC1\\" + look.weatherMap;
					if (Settings.LookMapFormat == 2 && LookFileExists(base + "MapsRaw2K\\" + look.weatherMap)) path = base + "MapsRaw2K\\" + look.weatherMap;
					if (Settings.LookQuality == 1 && LookFileExists(base + "Maps4K\\" + look.weatherMap)) path = base + "Maps4K\\" + look.weatherMap;
					look.map = LookFileExists(path) ? TheTextureManager->GetFileTexture(path, TextureRecord::TextureRecordType::PlanarBuffer) : nullptr;
					if (!look.map) { Logger::Log("[ERROR] VolumetricClouds: look '%s': weather map %s could not be loaded: look skipped", look.name.c_str(), look.weatherMap.c_str()); continue; }
				}
				// the shape set: a folder with CloudShape.dds and CloudDetail.dds (Shapes4K\ first with LookQuality 1)
				look.shape = defaultLook.shape; look.detail = defaultLook.detail;
				if (!look.shapeSet.empty() && LowerCase(look.shapeSet) != "default") {
					std::string folder = base + "Shapes\\" + look.shapeSet + "\\";
					if (Settings.LookQuality == 1 && LookFileExists(base + "Shapes4K\\" + look.shapeSet + "\\CloudShape.dds")) folder = base + "Shapes4K\\" + look.shapeSet + "\\";
					IDirect3DBaseTexture9* shape = LookFileExists(folder + "CloudShape.dds") ? TheTextureManager->GetFileTexture(folder + "CloudShape.dds", TextureRecord::TextureRecordType::VolumeBuffer) : nullptr;
					IDirect3DBaseTexture9* detail = LookFileExists(folder + "CloudDetail.dds") ? TheTextureManager->GetFileTexture(folder + "CloudDetail.dds", TextureRecord::TextureRecordType::VolumeBuffer) : nullptr;
					if (!shape || !detail) { Logger::Log("[ERROR] VolumetricClouds: look '%s': shape set '%s' could not be loaded: look skipped", look.name.c_str(), look.shapeSet.c_str()); continue; }
					look.shape = shape; look.detail = detail;
				}
				// the cirrus layer: Cirrus\<name>.dds ("" or "none" = no cirrus for this look)
				if (!look.cirrusName.empty() && LowerCase(look.cirrusName) != "none") {
					const std::string path = base + "Cirrus\\" + look.cirrusName + ".dds";
					look.cirrus = LookFileExists(path) ? TheTextureManager->GetFileTexture(path, TextureRecord::TextureRecordType::PlanarBuffer) : nullptr;
					if (!look.cirrus) Logger::Log("[ERROR] VolumetricClouds: look '%s': cirrus texture %s could not be loaded: this look has no cirrus", look.name.c_str(), look.cirrusName.c_str());
				}
				looks.push_back(look);
			}
		}
		auto pools = root.find("Pools");
		if (pools != root.end() && pools->second.is_table())
			for (const auto& entry : pools->second.as_table()) { std::vector<std::string> list; names(entry.second, list); typePools[LowerCase(entry.first)] = list; }
		auto weathers = root.find("Weather");
		if (weathers != root.end() && weathers->second.is_table())
			for (const auto& entry : weathers->second.as_table()) {
				if (!entry.second.is_table()) continue;
				auto pool = entry.second.as_table().find("Pool");
				if (pool == entry.second.as_table().end()) continue;
				std::vector<std::string> list; names(pool->second, list);
				weatherPools[LowerCase(entry.first)] = list;
			}
		// pool entries that name no loaded look are dropped (logged once, here)
		auto clean = [&](const char* kind, const std::string& key, std::vector<std::string>& list) {
			for (size_t i = 0; i < list.size();) {
				if (FindLook(list[i])) { i++; continue; }
				Logger::Log("[ERROR] VolumetricClouds: %s pool '%s' names the look '%s', which does not exist: left out", kind, key.c_str(), list[i].c_str());
				list.erase(list.begin() + i);
			}
		};
		for (auto& pool : typePools) clean("type", pool.first, pool.second);
		for (auto& pool : weatherPools) clean("weather", pool.first, pool.second);
	}
	catch (const std::exception& e) {
		Logger::Log("[ERROR] VolumetricClouds: %s: %s: the default look only", file.c_str(), e.what());
		looks.clear(); typePools.clear(); weatherPools.clear();
		return;
	}
	looksLoaded = true;
	Logger::Log("VolumetricClouds: look library %s: %u looks, %u type pools, %u weather pools (LookQuality %d, LookMapFormat %d = %s maps)", file.c_str(), (unsigned)looks.size(),
		(unsigned)typePools.size(), (unsigned)weatherPools.size(), Settings.LookQuality, Settings.LookMapFormat, Settings.LookMapFormat == 1 ? "2K BC1 (MapsBC1 where installed)" : Settings.LookMapFormat == 2 ? "2K uncompressed (MapsRaw2K where installed)" : "1K uncompressed (shipped)");
}

const VolumetricCloudsEffect::Look* VolumetricCloudsEffect::FindLook(const std::string& name) const {
	const std::string wanted = LowerCase(name);
	for (const Look& look : looks) if (LowerCase(look.name) == wanted) return &look;
	return nullptr;
}

// Slot pointers follow the looks: A = the look showing (fading out), B = the look fading in (else the same as A).
void VolumetricCloudsEffect::BindSlots() {
	const Look* a = lookA ? lookA : &defaultLook;
	const Look* b = fadeT >= 0.0f && lookB ? lookB : a;
	Textures.WeatherA = a->map; Textures.ShapeA = a->shape; Textures.DetailA = a->detail;
	Textures.WeatherB = b->map; Textures.ShapeB = b->shape; Textures.DetailB = b->detail;
	Textures.CirrusA = a->cirrus ? a->cirrus : standInCirrus; Textures.CirrusB = b->cirrus ? b->cirrus : standInCirrus;
}

static const char* WeatherTypeNames[4] = { "pleasant", "cloudy", "rainy", "snow" };

// Picks a look from the weather's pool (editor id or form id pool first, else the type pool). Deterministic: seeded by the game
// day, the weather and the pick counter. Never one of the last two looks shown when the pool has others (the last one at least).
void VolumetricCloudsEffect::PoolFor(TESWeather* weather, std::vector<std::string>& pool, std::string& source) const {
	pool.clear(); source.clear();
	const std::vector<std::string>* found = nullptr;
	if (weather) {
		const char* editor = weather->GetEditorName();
		char hex[16]; snprintf(hex, sizeof(hex), "%08x", weather->refID);
		auto w = editor && *editor ? weatherPools.find(LowerCase(editor)) : weatherPools.end();
		if (w == weatherPools.end()) w = weatherPools.find(hex);
		if (w != weatherPools.end()) { found = &w->second; source = "this weather's own pool"; }
	}
	if (!found) {
		const char* type = WeatherTypeNames[WeatherIndex(weather)];
		auto t = typePools.find(type);
		if (t != typePools.end()) { found = &t->second; source = std::string("the ") + type + " pool"; }
	}
	if (found) pool = *found;
}

void VolumetricCloudsEffect::GetLooksStatus(LooksStatus& out) const {
	out.loaded = looksLoaded; out.enabled = Settings.LooksEnabled;
	out.a = lookA ? lookA->name : std::string(); out.b = fadeT >= 0.0f && lookB ? lookB->name : std::string();
	out.t = fadeT >= 0.0f ? std::clamp(fadeT, 0.0f, 1.0f) : 0.0f;
	out.forced = Settings.ForceLook;
	out.names.clear();
	for (const Look& look : looks) out.names.push_back(look.name);
}

const VolumetricCloudsEffect::Look* VolumetricCloudsEffect::PickLook(Sky* sky, UInt32 weatherId, const char* reason) {
	TESWeather* weather = sky ? sky->firstWeather : nullptr;
	std::vector<std::string> poolNames; std::string source;
	PoolFor(weather, poolNames, source);
	const std::vector<std::string>* pool = &poolNames;
	if (pool->empty()) return &defaultLook;
	const size_t n = pickHistory.size();
	auto candidates = [&](size_t avoid) {
		std::vector<const Look*> list;
		for (const std::string& name : *pool) {
			const Look* look = FindLook(name);
			if (!look) continue;
			bool recent = false;
			for (size_t i = 0; i < avoid && i < n; i++) if (pickHistory[n - 1 - i] == look->name) recent = true;
			if (!recent) list.push_back(look);
		}
		return list;
	};
	std::vector<const Look*> list = candidates(2);
	if (list.empty()) list = candidates(1);
	if (list.empty()) list = candidates(0);
	if (list.empty()) return &defaultLook;
	TimeGlobals* clock = TimeGlobals::Get();
	const UInt32 day = clock && clock->GameDaysPassed ? (UInt32)clock->GameDaysPassed->data : 0;
	std::seed_seq seed{ day, weatherId, pickCounter };
	std::mt19937 rng(seed);
	return list[rng() % list.size()];
}

void VolumetricCloudsEffect::StartFade(const Look* to, float seconds, UInt32 weatherId, const char* reason, bool instant) {
	const Look* from = fadeT >= 0.0f && lookB ? lookB : lookA;
	Logger::Log("VolumetricClouds: look A '%s' -> B '%s' (weather %08X, reason %s%s)", from ? from->name.c_str() : "(none)", to->name.c_str(), weatherId, reason,
		instant ? ", at once" : "");
	pickHistory.push_back(to->name);
	if (pickHistory.size() > 8) pickHistory.erase(pickHistory.begin());
	if (instant || seconds <= 0.0f) {
		lookA = to; lookB = nullptr; fadeT = -1.0f;
		resetHistory = true;	// the old pattern's history no longer matches what is drawn
	}
	else { lookB = to; fadeT = 0.0f; fadeSeconds = seconds; }
	BindSlots();
}

static float LerpF(float a, float b, float t) { return a + (b - a) * t; }

// Once a frame (UpdateConstants): load the library on the first switch-on, pick on weather change / drift / toggle / ForceLook,
// advance the fade and blend the multipliers (CPU). A pick made while a fade runs waits for it to end (no pops).
void VolumetricCloudsEffect::UpdateLooks(Sky* sky, float dt) {
	if (!lookA) lookA = &defaultLook;
	if (Settings.LooksEnabled && !looksTried) LoadLooks();	// the first switch-on when it started off: one hitch
	const bool wanted = Settings.LooksEnabled && looksLoaded && !looks.empty();
	TESWeather* weather = sky ? sky->firstWeather : nullptr;
	const UInt32 weatherId = weather ? weather->refID : 0;
	TimeGlobals* clock = TimeGlobals::Get();
	const double hours = clock && clock->GameDaysPassed ? (double)clock->GameDaysPassed->data * 24.0 : -1.0;

	// ForceLook: shown at once, nothing is picked while it is set
	const Look* forced = wanted && !Settings.ForceLook.empty() ? FindLook(Settings.ForceLook) : nullptr;
	static std::string badForce;
	if (wanted && !Settings.ForceLook.empty() && !forced && badForce != Settings.ForceLook) {
		badForce = Settings.ForceLook;
		Logger::Log("[ERROR] VolumetricClouds: ForceLook '%s' is not a look in the library", Settings.ForceLook.c_str());
	}
	const bool wasForced = !lastForce.empty();
	lastForce = forced ? Settings.ForceLook : std::string();
	if (forced) {
		const Look* showing = fadeT >= 0.0f && lookB ? lookB : lookA;
		if (showing != forced) StartFade(forced, 0.0f, weatherId, "force", true);
		pendingPick = false; nextRequested = false;
		lookWeather = weather; lastWanted = wanted;
	}
	else {
		if (wasForced) { pendingPick = true; pendingReason = "change"; pendingWeather = weatherId; }
		if (weather != lookWeather) {
			lookWeather = weather; pickCounter = 0; lastPickHours = hours;
			if (weather) {
				char model[260];
				PrecipitationModel(weather, model, sizeof(model));
				const int reason = RainReason(weather);
				Logger::Log("VolumetricClouds: weather %08X '%s' type %d: %s pool (%s; lightningFrequency %d, precipitation model '%s')", weatherId,
					weather->GetEditorName() ? weather->GetEditorName() : "", (int)weather->GetWeatherType(), WeatherTypeNames[WeatherIndex(weather)],
					RainReasonName(reason), (int)weather->lightningFrequency, model);
			}
			pendingPick = true; pendingReason = "change"; pendingWeather = weatherId;
		}
		else if (wanted != lastWanted) { pendingPick = true; pendingReason = "toggle"; pendingWeather = weatherId; lastPickHours = hours; }
		else if (wanted && Settings.LookChangeHours > 0.0f && hours >= 0.0 && lastPickHours >= 0.0 && hours - lastPickHours >= Settings.LookChangeHours) {
			pickCounter++; lastPickHours = hours;
			pendingPick = true; pendingReason = "drift"; pendingWeather = weatherId;
		}
		if (nextRequested) {
			nextRequested = false;
			if (wanted) { pickCounter++; pendingPick = true; pendingReason = "next"; pendingWeather = weatherId; lastPickHours = hours; }
		}
		lastWanted = wanted;
		if (pendingPick && fadeT < 0.0f) {
			pendingPick = false;
			const Look* pick = wanted ? PickLook(sky, pendingWeather, pendingReason) : &defaultLook;
			if (pick != lookA) {
				const bool drift = !strcmp(pendingReason, "drift");
				// the first pick after the effect starts (a load) shows at once; a weather change fades over the weather ramp's time
				StartFade(pick, (drift || !wanted || wasForced || strcmp(pendingReason, "change")) ? Settings.LookFadeSeconds : Settings.TransitionSeconds,
					pendingWeather, pendingReason, !firstPickDone);
			}
			firstPickDone = true;
		}
	}
	// the fade
	float k = 0.0f;
	if (fadeT >= 0.0f && lookB) {
		if (dt > 0.0f) fadeT += fadeSeconds > 0.0f ? dt / fadeSeconds : 1.0f;
		if (fadeT >= 1.0f) { lookA = lookB; lookB = nullptr; fadeT = -1.0f; BindSlots(); }
		else k = fadeT * fadeT * (3.0f - 2.0f * fadeT);
	}
	const LookParams& a = lookA->params;
	const LookParams& b = fadeT >= 0.0f && lookB ? lookB->params : a;
	LookParams m;
	m.Base = LerpF(a.Base, b.Base, k); m.Thickness = LerpF(a.Thickness, b.Thickness, k); m.ShapeSize = LerpF(a.ShapeSize, b.ShapeSize, k);
	m.Density = LerpF(a.Density, b.Density, k); m.CoverageScale = LerpF(a.CoverageScale, b.CoverageScale, k);
	m.WeatherTile = LerpF(a.WeatherTile, b.WeatherTile, k); m.Turbulence = LerpF(a.Turbulence, b.Turbulence, k);
	m.WindSpeed = LerpF(a.WindSpeed, b.WindSpeed, k); m.WeatherTint = LerpF(a.WeatherTint, b.WeatherTint, k);
	m.ShapeSmoothing = LerpF(a.ShapeSmoothing, b.ShapeSmoothing, k); m.CumulusShape = LerpF(a.CumulusShape, b.CumulusShape, k);
	m.TypeBias = LerpF(a.TypeBias, b.TypeBias, k); m.DetailMix = LerpF(a.DetailMix, b.DetailMix, k); m.Darkness = LerpF(a.Darkness, b.Darkness, k);
	for (int i = 0; i < 3; i++) m.Tint[i] = LerpF(a.Tint[i], b.Tint[i], k);
	lookNow = m;
	const bool shapesDiffer = fadeT >= 0.0f && lookB && (lookB->shape != lookA->shape || lookB->detail != lookA->detail);
	Constants.Blend = D3DXVECTOR4(k, shapesDiffer ? 1.0f : 0.0f, 0.0f, 0.0f);
	// cirrus: each slot's own density (0 when the look has none); the shader lerps them by the fade
	{
		const Look* cb = fadeT >= 0.0f && lookB ? lookB : lookA;
		Constants.Cirrus = D3DXVECTOR4(lookA->cirrus ? lookA->params.CirrusDensity * Settings.CirrusStrength : 0.0f,
			cb->cirrus ? cb->params.CirrusDensity * Settings.CirrusStrength : 0.0f, Settings.CirrusAltitude, Settings.CirrusSize);
	}
}

// WeatherTint. The share of each of the weather's six time-of-day colours at this hour, as the game blends its sky colours:
// night until the sunrise colours begin, night to sunrise to day, day with high noon (index 4) peaking at 12:00, then day to
// sunset to night.
static void TimeWeights(Sky* sky, float hour, float weights[6]) {
	const float a = sky->GetSunriseColorBegin(), b = sky->GetSunriseEnd(), c = sky->GetSunsetBegin(), d = sky->GetSunsetColorEnd();
	const float riseMid = 0.5f * (a + b), setMid = 0.5f * (c + d), noon = std::clamp(12.0f, b, (std::max)(b, c));
	const int highNoon = 4;
	for (int t = 0; t < 6; t++) weights[t] = 0.0f;
	auto blend = [&](int from, int to, float t) { t = std::clamp(t, 0.0f, 1.0f); weights[from] = 1.0f - t; weights[to] = t; };
	if (hour < a || hour >= d) weights[TESWeather::eTime_Night] = 1.0f;
	else if (hour < riseMid) blend(TESWeather::eTime_Night, TESWeather::eTime_Sunrise, (hour - a) / (std::max)(riseMid - a, 1e-3f));
	else if (hour < b) blend(TESWeather::eTime_Sunrise, TESWeather::eTime_Day, (hour - riseMid) / (std::max)(b - riseMid, 1e-3f));
	else if (hour < noon) blend(TESWeather::eTime_Day, highNoon, (hour - b) / (std::max)(noon - b, 1e-3f));
	else if (hour < c) blend(TESWeather::eTime_Day, highNoon, (c - hour) / (std::max)(c - noon, 1e-3f));
	else if (hour < setMid) blend(TESWeather::eTime_Day, TESWeather::eTime_Sunset, (hour - c) / (std::max)(setMid - c, 1e-3f));
	else blend(TESWeather::eTime_Sunset, TESWeather::eTime_Night, (hour - setMid) / (std::max)(d - setMid, 1e-3f));
}

static float SrgbToLinear(float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }

// The weather's cloud colour at these time weights: its layers that show something, each by how much of the sky its
// texture covers where measured. Linear.
D3DXVECTOR3 VolumetricCloudsEffect::CloudColourOf(TESWeather* weather, const float weights[6]) {
	D3DXVECTOR3 sum(0, 0, 0);
	float total = 0.0f;
	for (int i = 0; i < 4; i++) {
		const std::string path = NormalTexturePath(weather->textureLayers[i].ddsPath.m_data);
		if (path.empty() || path == "sky\\alpha.dds") continue;
		auto fill = textureFill.find(path);
		if (fill != textureFill.end() && fill->second >= 0.0f && fill->second < 0.01f) continue;	// measured empty
		const float w = fill != textureFill.end() && fill->second >= 0.0f ? fill->second : 0.5f;
		D3DXVECTOR3 colour(0, 0, 0);
		for (int t = 0; t < 6; t++) {
			const RGBA& c = *(const RGBA*)&weather->cloudColor[i][t];
			colour += D3DXVECTOR3(c.r, c.g, c.b) * (weights[t] / 255.0f);
		}
		sum += D3DXVECTOR3(SrgbToLinear(colour.x), SrgbToLinear(colour.y), SrgbToLinear(colour.z)) * w;
		total += w;
	}
	return total > 0.0f ? sum / total : D3DXVECTOR3(1, 1, 1);
}

D3DXVECTOR3 VolumetricCloudsEffect::WeatherCloudColour(Sky* sky, float hour) {
	TESWeather* current = sky ? sky->firstWeather : nullptr;
	if (!current) return D3DXVECTOR3(1, 1, 1);
	float weights[6];
	TimeWeights(sky, hour, weights);
	D3DXVECTOR3 colour = CloudColourOf(current, weights);
	if (sky->secondWeather && sky->secondWeather != current) {
		const D3DXVECTOR3 before = CloudColourOf(sky->secondWeather, weights);
		colour = before + (colour - before) * std::clamp(sky->weatherPercent, 0.0f, 1.0f);
	}
	return colour;
}

void VolumetricCloudsEffect::UpdateConstants() {
	Sky* sky = Tes ? Tes->sky : nullptr;
	// once a frame: the frame time since the last update (0 on a second call in the same frame)
	const double now = TheFrameRateManager->Time;
	float dt = lastUpdateTime >= 0.0 ? (float)std::clamp(now - lastUpdateTime, 0.0, 0.25) : 0.0f;
	// not updated for a while (switched back on, a long menu): the clouds start on their weather's look at once
	if (lastUpdateTime < 0.0 || now - lastUpdateTime > 60.0) coverage = -1.0f;	// (a short menu or pause keeps the ramp going)
	// a big camera jump (fast travel, a door to another exterior): start over where the camera is now
	const D3DXVECTOR4& camera = TheRenderManager->CameraPosition;
	const float jumpX = camera.x - lastCamera.x, jumpY = camera.y - lastCamera.y, jumpZ = camera.z - lastCamera.z;
	const bool jumped = lastUpdateTime >= 0.0 && jumpX * jumpX + jumpY * jumpY + jumpZ * jumpZ > 8192.0f * 8192.0f;
	lastCamera = D3DXVECTOR3(camera.x, camera.y, camera.z);
	cameraJumped = jumped;
	lastUpdateTime = now;
	UpdateLightningGlow(dt);

	// The current weather's look (coverage, rain darkening, cloud type). A change of it (a new weather, its cloud textures
	// measured, a setting) is not followed at the game's blend speed, which can be a few seconds: the clouds move from where
	// they are to the new look along a smooth ramp of TransitionSeconds. They snap only when nothing was shown before (load,
	// switched on, back from a long menu or a big camera jump).
	if (dt > 0.0f) LearnWeatherFill(sky);
	TESWeather* current = sky ? sky->firstWeather : nullptr;
	if (current != lastWeather) { learnTries = 0; lastWeather = current; }
	float targetCoverage = Settings.Coverage[0], targetRain = 0.0f, targetType = Settings.TypeBias[0];
	if (current) WeatherLook(current, targetCoverage, targetRain, targetType);
	if (coverage < 0.0f || jumped) {
		if (fabsf(coverage - targetCoverage) > 0.01f)
			Logger::Log("VolumetricClouds: coverage snaps %.2f -> %.2f (weather %08X, type index %d, learned fill %.2f)", coverage, targetCoverage,
				current ? current->refID : 0, WeatherIndex(current), current && weatherFill.count(current) ? weatherFill[current] : -1.0f);
		coverage = rampTo[0] = targetCoverage; rain = rampTo[1] = targetRain; typeBias = rampTo[2] = targetType;
		rampT = 1.0f;
	}
	else if (fabsf(targetCoverage - rampTo[0]) > 0.005f || fabsf(targetRain - rampTo[1]) > 0.005f || fabsf(targetType - rampTo[2]) > 0.005f) {
		// a new look: ramp from where the clouds are now
		Logger::Log("VolumetricClouds: coverage %.2f -> %.2f over %.0f s (weather %08X, type index %d, learned fill %.2f)", coverage, targetCoverage,
			Settings.TransitionSeconds, current ? current->refID : 0, WeatherIndex(current), current && weatherFill.count(current) ? weatherFill[current] : -1.0f);
		rampFrom[0] = coverage; rampFrom[1] = rain; rampFrom[2] = typeBias;
		rampTo[0] = targetCoverage; rampTo[1] = targetRain; rampTo[2] = targetType;
		rampT = 0.0f;
	}
	if (rampT < 1.0f) {
		rampT = Settings.TransitionSeconds > 0.0f ? (std::min)(1.0f, rampT + dt / Settings.TransitionSeconds) : 1.0f;
		const float k = rampT * rampT * (3.0f - 2.0f * rampT);	// smoothstep: eases in and out
		coverage = std::lerp(rampFrom[0], rampTo[0], k);
		rain = std::lerp(rampFrom[1], rampTo[1], k);
		typeBias = std::lerp(rampFrom[2], rampTo[2], k);
	}

	UpdateLooks(sky, dt);

	// Wind: the sky's own wind direction and speed move the clouds; the detail drifts on its own so they also change shape.
	// Faster than real wind at that height, as the game's own cloud layers scroll.
	const float windSpeed = sky ? std::clamp(sky->windSpeed, 0.0f, 1.0f) : 0.2f;
	const float windAngle = sky ? sky->windDirection : 0.0f;
	const float speed = Settings.WindSpeed * lookNow.WindSpeed * (15.0f + 45.0f * windSpeed);	// metres per second
	// GameTime: the clouds move by the game's clock (in seconds at the normal time scale): a pause or a menu stops them,
	// waiting or sleeping moves them on, and the first frame after a load places them from the game's date. The game keeps
	// its day count in a float (coarse after many days), so the clouds run on their own smooth clock held to the game's.
	float advance = dt;
	if (Settings.GameTime) {
		TimeGlobals* clock = TimeGlobals::Get();
		const double days = clock && clock->GameDaysPassed ? (double)clock->GameDaysPassed->data : -1.0;
		const double timeScale = clock && clock->TimeScale && clock->TimeScale->data > 0.0f ? (double)clock->TimeScale->data : 30.0;
		if (days >= 0.0) {
			const double gameNow = days * 86400.0 / timeScale;
			const float dayCount = (float)days;
			const double quantum = (double)(nextafterf(dayCount, FLT_MAX) - dayCount) * 86400.0 / timeScale;
			const double lead = (std::max)(0.25, 2.0 * quantum);
			if (lastCloudTime < 0.0 || gameNow < lastCloudTime - 60.0 - lead || gameNow - lastCloudTime > 30.0 * 86400.0) {
				// from the date: the wind as it stands now, carried over the whole time since the game began
				const double total = fmod(gameNow, 1.0e7);
				windX = fmod(cos((double)windAngle) * speed * total, 900000.0);
				windY = fmod(sin((double)windAngle) * speed * total, 900000.0);
				windZ = fmod(Settings.Evolution * total, 900000.0);
				lastCloudTime = gameNow;
				advance = 0.0f;
			}
			else if (gameNow - lastCloudTime > (std::max)(2.0, 4.0 * quantum) + dt) {
				advance = (float)(gameNow - lastCloudTime);	// a wait, sleep or travel: move on with it
				lastCloudTime = gameNow;
			}
			else {
				double next = lastCloudTime + dt;
				if (next > gameNow + lead) next = (std::max)(lastCloudTime, gameNow + lead);	// paused: hold
				else if (next < gameNow - lead) next += (gameNow - lead - next) * (std::min)(1.0, 2.0 * dt);	// behind: catch up gently
				advance = (float)(next - lastCloudTime);
				lastCloudTime = next;
			}
		}
	}
	// wrapped at 900 km, a whole number of tiles of every noise texture, so the wrap never shows (doubles: no uneven steps)
	const double lastX = windX, lastY = windY;
	windX = fmod(windX + cos((double)windAngle) * speed * advance, 900000.0);
	windY = fmod(windY + sin((double)windAngle) * speed * advance, 900000.0);
	windZ = fmod(windZ + Settings.Evolution * advance, 900000.0);
	wind = D3DXVECTOR3((float)windX, (float)windY, (float)windZ);
	// this frame's move of the cloud pattern, for the history's reprojection (a wrap is not a move)
	double moveX = windX - lastX, moveY = windY - lastY;
	if (fabs(moveX) > 450000.0) moveX -= copysign(900000.0, moveX);
	if (fabs(moveY) > 450000.0) moveY -= copysign(900000.0, moveY);
	if (dt > 0.0f) { Constants.Motion.x = (float)moveX; Constants.Motion.y = (float)moveY; }
	Constants.Motion.w = Settings.Sharpness;

	// the look's multipliers / offsets (neutral without a library: the default look)
	const float finalCoverage = std::clamp(coverage * Settings.CoverageScale * lookNow.CoverageScale, 0.0f, 1.0f);
	Constants.Shape = D3DXVECTOR4(Settings.Base * lookNow.Base, Settings.Thickness * lookNow.Thickness, finalCoverage, Settings.Density * lookNow.Density);
	Constants.Noise = D3DXVECTOR4(Settings.ShapeSize * lookNow.ShapeSize, Settings.DetailSize, Settings.Erosion, Settings.WeatherSize * lookNow.WeatherTile);
	Constants.Light = D3DXVECTOR4(Settings.SunStrength, Settings.AmbientStrength, Settings.Forward, (std::max)(rain, std::clamp(lookNow.Darkness, 0.0f, 1.0f)));
	Constants.Wind = D3DXVECTOR4(wind.x, wind.y, wind.z, typeBias + lookNow.TypeBias);
	Constants.March.x = (float)Settings.Steps;
	Constants.March.y = Settings.MaxDistance;
	Constants.March.w = Settings.HazeDistance;
	Constants.Layout.w = Settings.Brightness;
	Constants.Look = D3DXVECTOR4(Settings.EdgeSharpness, std::clamp(Settings.ShapeSmoothing + lookNow.ShapeSmoothing, 0.0f, 3.0f), Settings.Turbulence * lookNow.Turbulence,
		std::clamp(Settings.DetailSmoothness + lookNow.DetailMix, 0.0f, 1.0f));
	// x: storm darkness 0..1, the look's Darkness above 0.4 (a heavy rain deck: the shader takes the light under thick cloud down much further than rain alone does)
	Constants.Detail = D3DXVECTOR4(std::clamp((lookNow.Darkness - 0.4f) / 0.5f, 0.0f, 1.0f), Settings.GlowCap, 0.0f, std::clamp(Settings.CumulusShape + lookNow.CumulusShape, 0.0f, 1.0f));
	// WeatherTint: the weather's cloud colour with its brightness taken out (the clouds keep the light they get from the
	// sun and sky; only the colour moves), its strongest channel held to twice the brightness.
	Constants.Tint = D3DXVECTOR4(1.0f, 1.0f, 1.0f, 0.0f);
	const float tintShare = std::clamp(Settings.WeatherTint * lookNow.WeatherTint, 0.0f, 1.0f);
	if (tintShare > 0.0f && sky) {
		const D3DXVECTOR3 colour = WeatherCloudColour(sky, TheShaderManager->ShaderConst.GameTime.y);
		const float luma = colour.x * 0.2126f + colour.y * 0.7152f + colour.z * 0.0722f;
		if (luma > 1e-4f) {
			D3DXVECTOR3 tint = colour / luma;
			const float peak = (std::max)({ tint.x, tint.y, tint.z });
			if (peak > 2.0f) tint = D3DXVECTOR3(1, 1, 1) + (tint - D3DXVECTOR3(1, 1, 1)) * ((2.0f - 1.0f) / (peak - 1.0f));
			Constants.Tint = D3DXVECTOR4(tint.x, tint.y, tint.z, tintShare);
		}
		static int tintLogs = 0;
		static TESWeather* tintWeather = nullptr;
		static float tintHour = -100.0f;
		const float hour = TheShaderManager->ShaderConst.GameTime.y;
		if (tintLogs < 12 && (sky->firstWeather != tintWeather || fabsf(hour - tintHour) > 1.0f)) {
			tintLogs++; tintWeather = sky->firstWeather; tintHour = hour;
			Logger::Log("VolumetricClouds: hour %.2f weather %08X: cloud colour %.3f %.3f %.3f -> tint %.2f %.2f %.2f (WeatherTint %.2f), coverage %.2f",
				hour, sky->firstWeather ? sky->firstWeather->refID : 0, colour.x, colour.y, colour.z, Constants.Tint.x, Constants.Tint.y, Constants.Tint.z, Settings.WeatherTint, finalCoverage);
		}
	}

	// the look's own tint multiplies the colour (the shader lerps 1 -> rgb by w: folded so w = 1)
	if (lookNow.Tint[0] != 1.0f || lookNow.Tint[1] != 1.0f || lookNow.Tint[2] != 1.0f) {
		const float w = Constants.Tint.w;
		Constants.Tint = D3DXVECTOR4((1.0f + (Constants.Tint.x - 1.0f) * w) * lookNow.Tint[0], (1.0f + (Constants.Tint.y - 1.0f) * w) * lookNow.Tint[1],
			(1.0f + (Constants.Tint.z - 1.0f) * w) * lookNow.Tint[2], 1.0f);
	}

	// The game's layers are hidden only while these clouds are really drawn (effects on, no menu overlay, exterior).
	const bool drawn = TheSettingManager->SettingsMain.Main.RenderEffects && Player && Player->parentCell &&
		!(TheShaderManager->GameState.OverlayIsOn && TESMain::IsMenuBackgroundReady());
	// Cloud shadows: strength fainter at night and gone with a low sun (the map's light is held to 0.25 high, about 14 degrees)
	Constants.Shadow = D3DXVECTOR4(0.0f, Settings.ShadowRange, (float)shadowMapSize, (float)Settings.ReflectionDebug);
	if (Enabled && Effect && Settings.Shadows > 0.0f && drawn && ShouldRender()) Constants.Shadow.x = ShadowStrength();
	HideGameClouds = (Enabled && Effect && Settings.HideGameClouds && drawn && ShouldRender()) ? 1.0f : 0.0f;
}

float VolumetricCloudsEffect::ShadowStrength() {
	const D3DXVECTOR4& sun = TheShaderManager->ShaderConst.SunDir;
	const float length = sqrtf(sun.x * sun.x + sun.y * sun.y + sun.z * sun.z);
	const float z = length > 0.0f ? sun.z / length : 0.0f;
	const float t = std::clamp((z - 0.08f) / (0.35f - 0.08f), 0.0f, 1.0f);
	const float day = std::clamp(TheShaderManager->ShaderConst.SunAmount.x, 0.0f, 1.0f);
	return Settings.Shadows * (0.3f + 0.7f * day) * t * t * (3.0f - 2.0f * t);
}

// The cloud shadow map, once a frame, before SunShadows (ShaderManager.cpp) reads it.
void VolumetricCloudsEffect::RenderShadowMap(IDirect3DDevice9* Device) {
	if (shadowMapFrame == frame || Constants.Shadow.x <= 0.0f || !Textures.ShadowSurface || !Enabled || !Effect || !ShouldRender()) return;
	GpuScope gpu(Device, "Clouds.ShadowMap");
	TheShaderManager->RenderEffectToRT(Textures.ShadowSurface, this, false, 5);
	shadowMapFrame = frame;
}

bool VolumetricCloudsSkyTexConflict() { return VolumetricCloudsEffect::SkyTexState == 2; }

namespace {
	struct CulledLayer { NiAVObject* object; UInt32 flags; };
	CulledLayer culled[4];
	Clouds* culledClouds = nullptr;
}

void VolumetricCloudsEffect::CullGameClouds() {
	if (culledClouds || SkyTexState != 2 || HideGameClouds <= 0.0f) return;
	Sky* sky = Tes ? Tes->sky : nullptr;
	Clouds* clouds = sky ? sky->clouds : nullptr;
	if (!clouds) return;
	for (int i = 0; i < 4; i++) {
		culled[i].object = (NiAVObject*)clouds->layers[i];	// NiTriStrips is only forward-declared here
		if (!culled[i].object) continue;
		culled[i].flags = culled[i].object->m_flags;
		culled[i].object->m_flags |= NiAVObject::APP_CULLED;
	}
	culledClouds = clouds;
}

void VolumetricCloudsEffect::RestoreGameClouds() {
	if (!culledClouds) return;
	Sky* sky = Tes ? Tes->sky : nullptr;
	// only touch layers that are still the sky's own
	if (sky && sky->clouds == culledClouds)
		for (int i = 0; i < 4; i++)
			if (culled[i].object && culled[i].object == (NiAVObject*)culledClouds->layers[i]) culled[i].object->m_flags = culled[i].flags;
	culledClouds = nullptr;
}

float VolumetricCloudsEffect::HideForCurrentDraw(const void* Shader) {
	if (!Enabled || !Effect || HideGameClouds <= 0.0f || !Shader) return 0.0f;
	// in the water reflection: only while these clouds are drawn into it (the reflection target is smaller than the screen)
	const bool reflection = InReflections > 0;
	if (reflection && !ReflectionWanted()) return 0.0f;
	// only the sky texture shader (SKYTEX.pso) reads TESR_CloudsHide: the render target is checked for its passes only
	static std::unordered_map<const void*, bool> isSkyTex;
	auto known = isSkyTex.find(Shader);
	if (known == isSkyTex.end()) {
		NiD3DPixelShaderEx* pixel = (NiD3DPixelShaderEx*)Shader;
		const char* name = pixel->Name;
		known = isSkyTex.emplace(Shader, name && !_stricmp(name, "SKYTEX.pso")).first;
		if (known->second) {
			// does the shader in use (ours or another mod's) read TESR_CloudsHide?
			bool found = false;
			for (int t = 0; t < 3 && !found; t++) {
				ShaderRecordPixel* record = pixel->GetShaderRecord((ShaderRecordType)t);
				for (UInt32 i = 0; record && i < record->FloatShaderValuesCount; i++)
					if (!strcmp(record->FloatShaderValues[i].Name, "TESR_CloudsHide")) { found = true; break; }
			}
			SkyTexState = found ? 1 : 2;
			if (!found) Logger::Log("VolumetricClouds: the SKYTEX shader in use has no TESR_CloudsHide (another mod's file wins): the game's flat clouds are hidden by culling their layers instead. Remove that file or put NVR above it to hide them in the shader.");
		}
	}
	if (!known->second) return 0.0f;
	IDirect3DSurface9* target = nullptr;
	D3DSURFACE_DESC desc = {};
	if (FAILED(TheRenderManager->device->GetRenderTarget(0, &target)) || !target) return 0.0f;
	const bool ok = SUCCEEDED(target->GetDesc(&desc));
	target->Release();
	if (reflection) return ok ? 1.0f : 0.0f;
	return ok && desc.Width == TheRenderManager->width && desc.Height == TheRenderManager->height ? 1.0f : 0.0f;
}

bool VolumetricCloudsEffect::ShouldRender() {
	return !TheSettingManager->Original() && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater &&
		Textures.CurrentSurface && Textures.HistorySurface[0] && Textures.HistorySurface[1];
}

// Weather sync: measures one queued game cloud texture (LayerProbe, technique 3): its mean alpha into a 1 x 1 target, read
// back to the CPU a few frames later (so the GPU has long finished it). One texture at a time, once per texture per session.
void VolumetricCloudsEffect::ProbeLayer(IDirect3DDevice9* Device) {
	if (!Textures.ProbeSurface || !probeReadback) return;
	if (probeBusy) {
		if (frame - probeFrame < 3) return;
		float fill = -1.0f;
		D3DLOCKED_RECT locked;
		if (SUCCEEDED(Device->GetRenderTargetData(Textures.ProbeSurface, probeReadback)) && SUCCEEDED(probeReadback->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
			fill = (float)(*(const UInt32*)locked.pBits >> 24) / 255.0f;
			probeReadback->UnlockRect();
		}
		probePending.texture->Release();
		textureFill[probePending.path] = fill;
		Logger::Log("VolumetricClouds: cloud texture %s (%ux%u, read at mip %.0f): %.0f%% cloud%s", probePending.path.c_str(), probePending.width,
			probePending.height, probePending.lod, fill * 100.0f, fill < 0.0f ? " (could not be read: left out)" : "");
		probePending = {};
		probeBusy = false;
		return;	// one probe step per frame
	}
	if (probeQueue.empty()) return;
	probePending = probeQueue.front();
	probeQueue.erase(probeQueue.begin());
	Device->SetTexture(14, probePending.texture);
	const DWORD states[][2] = { {D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP},
		{D3DSAMP_MAGFILTER, D3DTEXF_LINEAR}, {D3DSAMP_MINFILTER, D3DTEXF_LINEAR}, {D3DSAMP_MIPFILTER, D3DTEXF_LINEAR} };
	for (const auto& state : states) TheRenderManager->SetSamplerState(14, (D3DSAMPLERSTATETYPE)state[0], state[1]);
	Constants.Motion.z = probePending.lod;
	{
		GpuScope gpu(Device, "Clouds.LayerProbe");
		TheShaderManager->RenderEffectToRT(Textures.ProbeSurface, this, false, 3);
	}
	Device->SetTexture(14, nullptr);
	probeFrame = frame;
	probeBusy = true;
}

void VolumetricCloudsEffect::RenderClouds(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget,
	IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) return;
	GpuScope gpuAll(Device, Name);	// the passes below (Render opens the same name: counted once)
	// The history is kept only across consecutive frames in the same place: after a cell change or a pause in the clouds
	// (indoors, a menu), it starts over from this frame's march.
	const D3DXMATRIX viewProj = TheRenderManager->ViewProjMatrix;
	const double now = TheFrameRateManager->Time;
	const bool continuous = lastRenderTime >= 0.0 && now - lastRenderTime < 0.25 && !cameraJumped;
	static const float order[4][2] = { {0, 0}, {1, 1}, {1, 0}, {0, 1} };
	Constants.PrevViewProj = continuous ? lastViewProj : viewProj;
	Constants.Layout.z = continuous && !resetHistory ? Settings.History : 0.0f;
	resetHistory = false;
	Constants.Blocks.z = order[frame % 4][0];
	Constants.Blocks.w = order[frame % 4][1];
	// The march jitter is frac(noise + March.z * 0.618) in 32-bit floats: wrapped at 4096 (a multiple of 4, so the 2 x 2
	// order stays in step) so it keeps fine offsets however long the session runs.
	Constants.March.z = (float)(frame % 4096);

	Textures.HistoryRead = Textures.HistoryTexture[read];
	ProbeLayer(Device);
	const UINT marchTechnique = Settings.FixedMarchExit ? 4 : 1;
	{
		GpuScope gpu(Device, "Clouds.March");
		TheShaderManager->RenderEffectToRT(Textures.CurrentSurface, this, false, marchTechnique);
	}
	{
		GpuScope gpu(Device, "Clouds.Temporal");
		TheShaderManager->RenderEffectToRT(Textures.HistorySurface[1 - read], this, false, 2);
	}
	read = 1 - read;
	Textures.HistoryRead = Textures.HistoryTexture[read];
	Device->SetRenderTarget(0, RenderTarget);
	{
		GpuScope gpu(Device, "Clouds.Composite");
		Render(Device, RenderTarget, RenderedSurface, 0, false, SourceSurface);	// composite into the frame chain
	}
	lastViewProj = viewProj;
	lastRenderTime = now;
	frame++;
}

// ---- The clouds in the water reflection ----
// (After Vegas Shaders' CaptureReflection / EndReflectionPass / DrawIntoReflection, no StretchRect hook: drawn right after the
// game's reflection pass. If the game resolves a multisampled reflection inside the pass, nothing shows: see the log line.)

bool VolumetricCloudsEffect::ReflectionWanted() const {
	return Enabled && Effect && Settings.WaterReflections > 0.0f && TheShaderManager->GameState.isExterior &&
		!TheShaderManager->GameState.isUnderwater && lastRenderTime >= 0.0 && TheFrameRateManager->Time - lastRenderTime < 0.25;
}

// At the first shader bind in the reflection pass: its target, depth buffer and camera (later targets in the pass are other work).
void VolumetricCloudsEffect::CaptureReflection(IDirect3DDevice9* Device) {
	if (reflectNoted || !ReflectionWanted()) return;
	reflectNoted = true;
	if (FAILED(Device->GetRenderTarget(0, &reflectTarget))) { reflectTarget = nullptr; return; }
	if (FAILED(Device->GetDepthStencilSurface(&reflectDepth))) reflectDepth = nullptr;
	if (FAILED(Device->GetTransform(D3DTS_VIEW, &reflectView)) || FAILED(Device->GetTransform(D3DTS_PROJECTION, &reflectProj)) || !reflectDepth) {
		reflectTarget->Release(); reflectTarget = nullptr;
		if (reflectDepth) { reflectDepth->Release(); reflectDepth = nullptr; }
	}
}

void VolumetricCloudsEffect::EndReflectionPass(IDirect3DDevice9* Device) {
	DrawIntoReflection(Device);
	reflectNoted = false;
}

// A quad at the far plane over the reflection, depth-tested against the pass's own depth buffer (only the sky is still at the far
// plane), blended over it. Every device state is put back as it was (a state block), then NVR's render-state cache is told.
void VolumetricCloudsEffect::DrawIntoReflection(IDirect3DDevice9* Device) {
	if (!reflectTarget) return;
	IDirect3DSurface9* target = reflectTarget; IDirect3DSurface9* depth = reflectDepth;
	reflectTarget = nullptr; reflectDepth = nullptr;
	D3DSURFACE_DESC desc;
	if (ReflectionWanted() && SUCCEEDED(target->GetDesc(&desc)) && (reflectState || SUCCEEDED(Device->CreateStateBlock(D3DSBT_ALL, &reflectState)))) {
		GpuScope gpu(Device, "Clouds.Reflection");
		const bool reversed = TheRenderManager->IsReversedDepth();
		// The reflection camera's clip space -> world direction: its view without the translation (directions only).
		D3DXMATRIX rotation = reflectView;
		rotation._41 = rotation._42 = rotation._43 = 0.0f;
		D3DXMATRIX viewProj;
		D3DXMatrixMultiply(&viewProj, &rotation, &reflectProj);
		if (D3DXMatrixInverse(&Constants.ReflectInvVP, nullptr, &viewProj)) {
			Constants.HistoryViewProj = lastViewProj;
			Constants.ReflectData = D3DXVECTOR4(std::clamp(Settings.WaterReflections, 0.0f, 1.0f), (float)desc.Width, (float)desc.Height, reversed ? 0.0f : 1.0f);
			if (!reflectLogged) {
				reflectLogged = true;
				Logger::Log("VolumetricClouds: drawing the clouds into the water reflection (%ux%u, format %u, multisample %u, %s depth). If ReflectionDebug 1 shows no red/blue in the water, the game resolves the reflection inside its pass (needs the StretchRect hook).",
					desc.Width, desc.Height, (unsigned)desc.Format, (unsigned)desc.MultiSampleType, reversed ? "reversed" : "normal");
			}
			reflectState->Capture();
			IDirect3DSurface9* oldTarget = nullptr; IDirect3DSurface9* oldDepth = nullptr;
			Device->GetRenderTarget(0, &oldTarget);
			Device->GetDepthStencilSurface(&oldDepth);
			Device->SetRenderTarget(0, target);
			Device->SetDepthStencilSurface(depth);
			D3DVIEWPORT9 viewport = { 0, 0, desc.Width, desc.Height, 0.0f, 1.0f };
			Device->SetViewport(&viewport);
			Device->SetStreamSource(0, TheShaderManager->FrameVertex, 0, 5 * sizeof(float));
			Device->SetFVF(FrameFVF);
			Effect->SetTechnique(Effect->GetTechnique(6));
			SetCT();
			UINT passes = 0;
			if (SUCCEEDED(Effect->Begin(&passes, 0))) {
				Effect->BeginPass(0);
				Device->SetRenderState(D3DRS_ZENABLE, Settings.ReflectionDebug == 2 ? D3DZB_FALSE : D3DZB_TRUE);	// debug 2: no depth test
				Device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
				Device->SetRenderState(D3DRS_ZFUNC, reversed ? D3DCMP_GREATEREQUAL : D3DCMP_LESSEQUAL);
				Device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
				Device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				Device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				Device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
				Device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
				Device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				Device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
				Device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
				Device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
				Device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
				Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
				Effect->EndPass();
				Effect->End();
			}
			Device->SetRenderTarget(0, oldTarget);
			Device->SetDepthStencilSurface(oldDepth);
			if (oldTarget) oldTarget->Release();
			if (oldDepth) oldDepth->Release();
			reflectState->Apply();
			// SetCT wrote our textures and sampler states through the game's render-state cache, and the state block has just put the
			// device back behind its back: the cache still holds ours. A later draw that wants exactly our value would be skipped and
			// keep the device's restored one (a terrain layer drawn clamped, its edge texels smeared into stripes). Tell the cache what
			// the device really holds again.
			for (UInt32 c = 0; c < TextureShaderValuesCount; c++) {
				const UInt32 stage = TextureShaderValues[c].RegisterIndex;
				if (stage >= 16) continue;
				IDirect3DBaseTexture9* texture = nullptr;
				Device->GetTexture(stage, &texture);
				TheRenderManager->renderState->SetTexture(stage, texture);
				if (texture) texture->Release();
				for (int i = 1; i < SamplerStatesMax; i++) {
					DWORD value = 0;
					if (SUCCEEDED(Device->GetSamplerState(stage, (D3DSAMPLERSTATETYPE)i, &value)))
						TheRenderManager->SetSamplerState(stage, (D3DSAMPLERSTATETYPE)i, value);
				}
			}
		}
	}
	target->Release();
	if (depth) depth->Release();
}

// ---- Lightning: the glow, the strike points, the Storminess key (cloud phase 5, LIGHTNING_PLAN.md) ----

int VolumetricCloudsEffect::CurrentStorminess() const {
	const Look* look = fadeT >= 0.5f && lookB ? lookB : lookA;
	return look ? look->params.Storminess : -1;
}

// The light a strike (or the engine's own weather flash) throws into the cloud layer: a point in the layer, a radius, a colour and a share
// that lights every cloud evenly. Read by CompositePS (added at full resolution every frame: the march is one pixel in four plus a history, too
// slow for a flash of 60 ms).
void VolumetricCloudsEffect::UpdateLightningGlow(float dt) {
	LightningEffect* lightning = TheShaderManager->Effects.Lightning;
	D3DXVECTOR3 position(0, 0, 0), colour(0, 0, 0);
	float radius = 3000.0f, intensity = 0.0f, global = 0.0f;
	if (lightning && lightning->Enabled && lightning->GlowState.intensity > 0.001f) {
		position = lightning->GlowState.position; colour = lightning->GlowState.colour;
		radius = lightning->GlowState.radius; intensity = lightning->GlowState.intensity; global = lightning->GlowState.global;
	}
	// the engine's flash (Sky + 0x100): set only when a weather's thunder sound plays. Ours switches it off (multipliers) but leaves the value, so it counts here only when ours is not running.
	Sky* sky = Tes ? Tes->sky : nullptr;
	const float engine = sky && TheShaderManager->GameState.isExterior ? std::clamp(sky->lightningFxPerc, 0.0f, 1.0f) : 0.0f;
	if (engine > 0.01f && !(lightning && lightning->Enabled && lightning->EngineFlashMuted())) {
		if (engineFlashSeen <= 0.01f) {		// a new flash: a spot in the cloud layer within 6 km of the camera
			static unsigned spin = 12345u;
			spin = spin * 1664525u + 1013904223u;
			const float a = (spin >> 8 & 0xFFFF) / 65536.0f * 6.2831853f, d = 800.0f + ((spin >> 4 & 0xFFF) / 4096.0f) * 5200.0f;
			engineFlashSpot = D3DXVECTOR3(TheRenderManager->CameraPosition.x / 70.0f + cosf(a) * d, TheRenderManager->CameraPosition.y / 70.0f + sinf(a) * d, 0.0f);
		}
		if (engine * 2.0f > intensity) {
			intensity = engine * 2.0f;
			position = D3DXVECTOR3(engineFlashSpot.x, engineFlashSpot.y, Constants.Shape.x + 0.3f * Constants.Shape.y);
			colour = D3DXVECTOR3(0.8f, 0.86f, 1.0f); radius = 3500.0f; global = 0.2f;
		}
	}
	engineFlashSeen = engine;
	// Night storm sky stays dark between strikes (revision 2.7 G): the glow is a flash, not a state. (1) A glow that has been on for more than
	// a stroke's time fades out whatever the source still says (a stuck engine flash value, a long restrike chain); (2) the share that lights
	// every cloud evenly is capped; (3) the colour is pulled toward a cold white, so a violet strike colour does not turn the cloud deck pink.
	if (intensity > 0.02f) glowOn += dt; else if (glowOn > 0.0f) glowOn = (std::max)(0.0f, glowOn - dt * 4.0f);
	intensity *= 1.0f - std::clamp((glowOn - 0.8f) / 0.7f, 0.0f, 1.0f);
	global = (std::min)(global, 0.1f);
	const float luma = colour.x * 0.2126f + colour.y * 0.7152f + colour.z * 0.0722f;
	colour = colour + (D3DXVECTOR3(0.86f, 0.92f, 1.0f) * luma - colour) * 0.55f;
	Glow.Position = D3DXVECTOR4(position.x, position.y, position.z, (std::max)(radius, 100.0f));
	Glow.Colour = D3DXVECTOR4(colour.x * intensity, colour.y * intensity, colour.z * intensity, global);
}

// Coverage copies: Maps\<name>.cov next to each look's map (Maps4K\ falls back to Maps\), the default map's copy next to CloudWeather.dds.
const std::vector<unsigned char>& VolumetricCloudsEffect::CoverFor(const Look* look) {
	std::string key = look && !look->weatherMap.empty() ? look->weatherMap : std::string("");
	std::string path = "Data\\Textures\\Effects\\CloudWeather.cov";
	if (!key.empty()) {
		std::string stem = key;
		const size_t dot = stem.rfind('.');
		if (dot != std::string::npos) stem.resize(dot);
		path = "Data\\Textures\\Effects\\Clouds\\Maps\\" + stem + ".cov";
	}
	auto found = coverCache.find(path);
	if (found != coverCache.end()) return found->second;
	std::vector<unsigned char> data(64 * 64);
	std::ifstream file(path, std::ios::binary);
	if (!file.read((char*)data.data(), (std::streamsize)data.size())) {
		data.clear();
		Logger::Log("VolumetricClouds: no coverage copy %s (tools\\CloudNoise --cover): lightning strikes anywhere under cloud-free sky too", path.c_str());
	}
	return coverCache.emplace(path, std::move(data)).first->second;
}

bool VolumetricCloudsEffect::CoverAt(float xMetres, float yMetres) {
	const Look* look = fadeT >= 0.5f && lookB ? lookB : lookA;
	const std::vector<unsigned char>& cover = CoverFor(look);
	const float coverage = std::clamp(Constants.Shape.z, 0.0f, 1.0f);
	if (cover.size() != 64 * 64) return coverage > 0.4f;
	const float tile = (std::max)(Constants.Noise.w, 100.0f);
	float u = (xMetres + Constants.Wind.x) / tile, v = (yMetres + Constants.Wind.y) / tile;
	u -= floorf(u); v -= floorf(v);
	const int x = std::clamp((int)(u * 64.0f), 0, 63), y = std::clamp((int)(v * 64.0f), 0, 63);
	const float r = cover[(size_t)y * 64 + (size_t)x] / 255.0f;
	return r > (1.0f - coverage) + 0.15f * coverage;
}
