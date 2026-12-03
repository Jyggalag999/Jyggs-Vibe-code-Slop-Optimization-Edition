#include <algorithm>
#include <cmath>

#include "SnowLens.h"
#include "../core/GpuProfiler.h"

void SnowLensEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SnowLensRate", &Constants.Rate);
	TheShaderManager->RegisterConstant("TESR_SnowLensGrid", &Constants.Grid);
	TheShaderManager->RegisterConstant("TESR_SnowLensFlags", &Constants.Flags);
	TheShaderManager->RegisterConstant("TESR_SnowLensLook", &Constants.Look);
}

void SnowLensEffect::RegisterTextures() {
	// Square cells, 14 down the screen (103 px at 1440p): one big and one small flake per cell at most.
	const float aspect = TheRenderManager->height ? (float)TheRenderManager->width / (float)TheRenderManager->height : 16.0f / 9.0f;
	gridHeight = 14;
	gridWidth = (std::max)(1u, (UINT)lroundf(14.0f * aspect));
	TheTextureManager->InitTexture("NVR_SnowLensState0", &Textures.StateTexture[0], &Textures.StateSurface[0], gridWidth, gridHeight, D3DFMT_A32B32G32R32F);
	TheTextureManager->InitTexture("NVR_SnowLensState1", &Textures.StateTexture[1], &Textures.StateSurface[1], gridWidth, gridHeight, D3DFMT_A32B32G32R32F);
	TheTextureManager->InitTexture("NVR_SnowLensFrost0", &Textures.FrostTexture[0], &Textures.FrostSurface[0], 1, 1, D3DFMT_R32F);
	TheTextureManager->InitTexture("NVR_SnowLensFrost1", &Textures.FrostTexture[1], &Textures.FrostSurface[1], 1, 1, D3DFMT_R32F);
	Textures.StateRead = Textures.StateTexture[0];
	Textures.FrostRead = Textures.FrostTexture[0];
	TheTextureManager->RegisterTexture("TESR_SnowLensState", (IDirect3DBaseTexture9**)&Textures.StateRead);
	TheTextureManager->RegisterTexture("TESR_SnowLensFrost", (IDirect3DBaseTexture9**)&Textures.FrostRead);
	Constants.Grid = D3DXVECTOR4((float)gridWidth, (float)gridHeight, 1.0f / gridWidth, 1.0f / gridHeight);
}

void SnowLensEffect::UpdateSettings() {
	const char* main = "Shaders.SnowLens.Main";
	Settings.Amount = std::clamp(TheSettingManager->GetSettingF(main, "Amount"), 0.0f, 4.0f);
	Settings.FlakeSize = std::clamp(TheSettingManager->GetSettingF(main, "FlakeSize"), 0.3f, 1.5f);
	Settings.MeltSeconds = std::clamp(TheSettingManager->GetSettingF(main, "MeltSeconds"), 1.0f, 60.0f);
	Settings.Frost = std::clamp(TheSettingManager->GetSettingF(main, "Frost"), 0.0f, 1.0f);
	Settings.FrostSpeed = std::clamp(TheSettingManager->GetSettingF(main, "FrostSpeed"), 0.0f, 5.0f);
	Settings.WindInfluence = std::clamp(TheSettingManager->GetSettingF(main, "WindInfluence"), 0.0f, 3.0f);
}

void SnowLensEffect::UpdateConstants() {
	const double now = TheFrameRateManager->Time;
	const auto& state = TheShaderManager->GameState;
	// Snow reaches the lens outdoors while it snows (the shader also tests shelter above the camera with the ortho map).
	const bool reach = state.isSnow && state.isExterior && !state.isUnderwater;

	// The manager calls this twice a frame (before the world and again before the image-space effects) and resets orthoRequired each
	// time. Everything timed is worked out once: a second pass with no elapsed time used to zero the spawn, melt and frost steps,
	// so nothing ever landed.
	if (reach && ShouldRender()) TheShaderManager->orthoRequired = true;
	if (now == LastFrameTime) return;
	LastFrameTime = now;
	const float dt = std::clamp((float)TheFrameRateManager->ElapsedTime, 0.0f, 0.1f);

	Intensity = reach ? (std::min)(1.0f, Intensity + dt / 8.0f) : (std::max)(0.0f, Intensity - dt / 3.0f);
	if (Intensity > 0.0f) LastSnowTime = now;

	// Wind: strong wind and facing where it comes from bring more flakes; looking up too.
	// ASSUMPTION (check in game): (sin, cos) of Sky::windDirection is where the wind blows to, as the Sandstorm streaks use it.
	Sky* sky = Tes ? Tes->sky : nullptr;
	float windDirection = sky ? sky->windDirection : 0.0f;
	if (windDirection > 6.3f) windDirection *= 0.0174532925f;
	const float windSpeed = sky ? std::clamp(sky->windSpeed, 0.0f, 1.0f) : 0.0f;
	const D3DXVECTOR4& forward = TheRenderManager->CameraForward;
	const float flat = sqrtf(forward.x * forward.x + forward.y * forward.y);
	const float facing = flat > 0.01f ? std::clamp(-(forward.x * sinf(windDirection) + forward.y * cosf(windDirection)) / flat, 0.0f, 1.0f) : 0.0f;
	const float lookUp = std::clamp(forward.z, 0.0f, 1.0f);
	Exposure = Intensity * Settings.Amount * (0.4f + Settings.WindInfluence * windSpeed * (0.3f + 0.7f * facing) + 0.8f * lookUp);

	// About 0.012 new flakes a second per cell and layer at exposure 1: calm snow keeps some 10 big and 18 small ones on screen.
	Constants.Rate.x = (std::min)(1.0f / 64.0f, 0.012f * Exposure * dt);
	Constants.Rate.y = dt / Settings.MeltSeconds;
	// Frost follows the storm, only a little the wind: about 40 s to full. R32F: a 16-bit float level stops rising at high frame rates.
	Constants.Rate.z = dt * Settings.FrostSpeed * 0.025f * Intensity * (0.85f + 0.15f * (std::min)(Exposure, 2.0f));
	Constants.Rate.w = dt * (state.isExterior ? 0.05f : 0.12f);							// clears in 20 s under cover, 8 s indoors

	ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors;
	const bool shelterTest = reach && shadows && shadows->Enabled;
	if (reach && ShouldRender()) TheShaderManager->orthoRequired = true;	// snow just started: ShouldRender turns true with Intensity
	// Nothing drawn for a long while (indoors long enough, switched off): start empty. Not on a stutter, a teleport or a menu: that
	// would wipe the frost in the middle of a storm (the per-frame steps are clamped, so a gap does not jump it either).
	const bool fresh = now - LastRenderTime > 60.0;
	Constants.Flags = D3DXVECTOR4(fresh ? 1.0f : 0.0f, shelterTest ? 1.0f : 0.0f, reach ? 1.0f : 0.0f, fmodf((float)(frame % 4096) * 0.618034f, 1.0f));
	Constants.Look = D3DXVECTOR4(Settings.FlakeSize, Settings.Frost, 1.0f, gridHeight ? (float)gridWidth / (float)gridHeight : 1.0f);
#ifdef NVR_DEV
	if (now - LastLogTime > 5.0) {
		LastLogTime = now;
		Logger::Log("SnowLens: intensity %.2f exposure %.2f spawn %.6f melt %.5f frost step %.6f shelter test %d fresh %d", Intensity, Exposure,
			Constants.Rate.x, Constants.Rate.y, Constants.Rate.z, shelterTest ? 1 : 0, fresh ? 1 : 0);
	}
#endif
}

bool SnowLensEffect::ShouldRender() {
	// while it snows outdoors, and afterwards while what landed is still melting / the frost clearing (indoors too)
	return !TheSettingManager->Original() && Textures.StateSurface[0] && Textures.StateSurface[1] && Textures.FrostSurface[0] && Textures.FrostSurface[1] &&
		(Intensity > 0.0f || TheFrameRateManager->Time - LastSnowTime < Settings.MeltSeconds + 25.0);
}

void SnowLensEffect::RenderLens(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) return;
	GpuScope gpuAll(Device, Name);	// the passes below (Render opens the same name: counted once)
	Textures.StateRead = Textures.StateTexture[read];
	Textures.FrostRead = Textures.FrostTexture[frostRead];
	{
		GpuScope gpu(Device, "SnowLens.Update");
		TheShaderManager->RenderEffectToRT(Textures.StateSurface[1 - read], this, false, 1);
	}
	{
		GpuScope gpu(Device, "SnowLens.Frost");
		TheShaderManager->RenderEffectToRT(Textures.FrostSurface[1 - frostRead], this, false, 2);
	}
	read = 1 - read;
	frostRead = 1 - frostRead;
	Textures.StateRead = Textures.StateTexture[read];
	Textures.FrostRead = Textures.FrostTexture[frostRead];
	Device->SetRenderTarget(0, RenderTarget);
	{
		GpuScope gpu(Device, "SnowLens.Composite");
		Render(Device, RenderTarget, RenderedSurface, 0, false, SourceSurface);
	}
	LastRenderTime = TheFrameRateManager->Time;
	frame++;
}
