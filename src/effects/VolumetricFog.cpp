#include <cmath>
#include "VolumetricFog.h"
#include "../core/GpuProfiler.h"

void VolumetricFogEffect::UpdateConstants() {}

void VolumetricFogEffect::UpdateSettings(){

	char SettingCategory[50] = "Shaders.VolumetricFog.";
	
	if (TheShaderManager->GameState.isExterior) 
		strcat(SettingCategory, "Main");
	else
		strcat(SettingCategory, "Interiors");

	Constants.Data.x = TheSettingManager->GetSettingF(SettingCategory, "MinimumBaseFog");
	//Constants.Data.y = TheSettingManager->GetSettingF(SettingCategory, "ColorCoeff");
	//Constants.Data.w = TheSettingManager->GetSettingF(SettingCategory, "MaxDistance");
	Constants.Data.z = TheSettingManager->GetSettingF(SettingCategory, "Amount");

	Constants.LowFog.x = TheSettingManager->GetSettingF(SettingCategory, "FogSaturation");
	Constants.LowFog.y = TheSettingManager->GetSettingF(SettingCategory, "WeatherImpact");

	Constants.HighFog.x = TheSettingManager->GetSettingF(SettingCategory, "HeightFogDensity");
	Constants.HighFog.y = TheSettingManager->GetSettingF(SettingCategory, "HeightFogFalloff");
	Constants.HighFog.z = TheSettingManager->GetSettingF(SettingCategory, "HeightFogDist");

	Constants.Height.y = TheSettingManager->GetSettingF(SettingCategory, "HeightFogHeight");
	Constants.Height.z = TheSettingManager->GetSettingF(SettingCategory, "SimpleFogHeight");
	Constants.Height.w = TheShaderManager->GameState.isExterior ? 1.0f : 0.0f;

	Constants.SimpleFog.x = TheSettingManager->GetSettingF(SettingCategory, "Extinction");
	Constants.SimpleFog.y = TheSettingManager->GetSettingF(SettingCategory, "Inscattering");

	Constants.Blend.y = TheSettingManager->GetSettingF(SettingCategory, "HeightFogBlend");
	Constants.Blend.z = TheSettingManager->GetSettingF(SettingCategory, "HeightFogRolloff");
	Constants.Blend.w = TheSettingManager->GetSettingF(SettingCategory, "SimpleFogBlend");

	if (TheShaderManager->GameState.isExterior) {
		Constants.Height.x = TheSettingManager->GetSettingF(SettingCategory, "DistantFogHeight");
		Constants.LowFog.z = TheSettingManager->GetSettingF(SettingCategory, "DistantFogRange");
		Constants.Blend.x = TheSettingManager->GetSettingF(SettingCategory, "DistantFogBlend");

		Constants.LowFog.w = TheSettingManager->GetSettingF(SettingCategory, "SunPower");
		Constants.SimpleFog.z = TheSettingManager->GetSettingF(SettingCategory, "FogNight");
		Constants.SimpleFog.w = TheSettingManager->GetSettingF(SettingCategory, "SimpleFogSkyColor");
		Constants.HighFog.w = TheSettingManager->GetSettingF(SettingCategory, "HeightFogSkyColor");

		// Optional analytic height fog with a sun lobe (exteriors). Amount 0 = off, the shader skips it.
		Constants.Scatter.x = TheSettingManager->GetSettingF(SettingCategory, "ScatterFogAmount");
		Constants.Scatter.y = TheSettingManager->GetSettingF(SettingCategory, "ScatterFogDensity");
		Constants.Scatter.z = TheSettingManager->GetSettingF(SettingCategory, "ScatterFogFalloff");
		Constants.Scatter.w = TheSettingManager->GetSettingF(SettingCategory, "ScatterFogBaseHeight");
		Constants.Scatter2.x = TheSettingManager->GetSettingF(SettingCategory, "ScatterFogSun");
		Constants.Scatter2.y = TheSettingManager->GetSettingF(SettingCategory, "ScatterFogAnisotropy");
		Constants.Scatter2.z = TheSettingManager->GetSettingF(SettingCategory, "ScatterFogStart");
	}
	else {
		// these settings don't do anything in interiors
		Constants.Height.x = 0.0;
		Constants.LowFog.z = 0.0;
		Constants.Blend.x = 0.0;

		Constants.LowFog.w = 0.0;
		Constants.SimpleFog.z = 1.0;
		Constants.SimpleFog.w = 0.0;
		Constants.HighFog.w = 0.0;
		Constants.Scatter = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
		Constants.Scatter2 = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	}

	// p84 fog model (UNOFFICIAL, off by default): Modern = true switches the fog pass to the ported p84 model.
	{
		const bool ext = TheShaderManager->GameState.isExterior;
		const bool original = TheSettingManager->Original();
		const bool p84Preset = OurFeatures::Active(OurFeatures::FogAliases) && TheSettingManager->HasUserKey(SettingCategory, "LegacyFog");	// only a p84 preset (it has this key) feeds aliases
		// p84 preset keys: a Modern* key that is absent from the user's toml reads the p84 name (Modern prefix dropped) from it.
		// Night keys live in p84's own [Night] section. Never written. A p84 preset with LegacyFog = true runs our stock fog.
		auto F = [&](const char* key) {
			if (p84Preset && !TheSettingManager->HasUserKey(SettingCategory, key)) {
				static const struct { const char* ours; const char* section; const char* p84; } alias[] = {
					{ "ModernDensity", "", "BaseDensity" }, { "ModernMorningFogDip", "", "MorningFogDip" }, { "ModernSunriseSunsetBoost", "", "SunriseSunsetBoost" },
					{ "ModernHeightFalloff", "", "HeightFalloff" }, { "ModernMaxHeight", "", "MaxHeight" }, { "ModernHeightInfluence", "", "HeightInfluence" },
					{ "ModernMinDensityFloor", "", "MinDensityFloor" }, { "ModernExtinction", "", "Extinction" }, { "ModernInscattering", "", "Inscattering" },
					{ "ModernNoiseStrength", "", "NoiseStrength" }, { "ModernNoiseScale", "", "NoiseScale" }, { "ModernWindAngle", "", "WindAngle" },
					{ "ModernWindSpeed", "", "WindSpeed" }, { "ModernPhaseAsymmetry", "", "PhaseAsymmetry" }, { "ModernSunGlow", "", "SunGlow" },
					{ "ModernAerialStrength", "", "AerialStrength" }, { "ModernAerialRangeStart", "", "AerialRangeStart" },
					{ "ModernAerialDayFadeStart", "", "AerialDayFadeStart" }, { "ModernEdgeAA", "", "EdgeAA" },
					{ "ModernNightDensityScale", ".Night", "DensityScale" }, { "ModernNightAmbientStrength", ".Night", "NightAmbientStrength" } };
				for (const auto& a : alias) {
					if (strcmp(a.ours, key)) continue;
					std::string section = a.section[0] ? "Shaders.VolumetricFog.Night" : SettingCategory;
					float v;
					if (TheSettingManager->GetAliasF(section.c_str(), a.p84, v)) return v;
					break;
				}
			}
			return TheSettingManager->GetSettingF(SettingCategory, key);
		};
		bool modern = !original && TheSettingManager->GetSettingI(SettingCategory, "Modern") != 0;
		bool legacyAlias;
		if (p84Preset && !TheSettingManager->HasUserKey(SettingCategory, "Modern") && TheSettingManager->GetAliasB(SettingCategory, "LegacyFog", legacyAlias)) modern = !legacyAlias;
		const float wind = F("ModernWindAngle") * 3.14159265f / 180.0f;
		const float speed = F("ModernWindSpeed");
		Constants.Modern[0] = D3DXVECTOR4(modern ? 1.0f : 0.0f, F("ModernDensity"), F("ModernMorningFogDip"), F("ModernSunriseSunsetBoost"));
		Constants.Modern[1] = D3DXVECTOR4(F("ModernHeightFalloff"), F("ModernMaxHeight"), F("ModernHeightInfluence"), F("ModernMinDensityFloor"));
		Constants.Modern[2] = D3DXVECTOR4(F("ModernExtinction"), F("ModernInscattering"), F("ModernNoiseStrength"), F("ModernNoiseScale"));
		Constants.Modern[3] = D3DXVECTOR4(cosf(wind) * speed, sinf(wind) * speed, F("ModernPhaseAsymmetry"), ext ? F("ModernSunGlow") : 0.0f);
		Constants.Modern[4] = D3DXVECTOR4(ext ? F("ModernAerialStrength") : 0.0f, F("ModernAerialRangeStart"), F("ModernAerialDayFadeStart"), ext ? F("ModernEdgeAA") : 0.0f);
		Constants.Modern[5] = D3DXVECTOR4(F("ModernSkyExclusion"), F("ModernNightDensityScale"), F("ModernNightAmountScale"), F("ModernNightAmbientStrength"));
	}


}

void VolumetricFogEffect::RegisterConstants(){
	TheShaderManager->RegisterConstant("TESR_VolumetricFogLow", &Constants.LowFog);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogHigh", &Constants.HighFog);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogSimple", &Constants.SimpleFog);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogBlend", &Constants.Blend);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogHeight", &Constants.Height);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogScatter", &Constants.Scatter);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogScatter2", &Constants.Scatter2);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogModern", &Constants.Modern[0]);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogModern2", &Constants.Modern[1]);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogModern3", &Constants.Modern[2]);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogModern4", &Constants.Modern[3]);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogModern5", &Constants.Modern[4]);
	TheShaderManager->RegisterConstant("TESR_VolumetricFogModern6", &Constants.Modern[5]);
}


bool VolumetricFogEffect::ShouldRender()
{
	return !TheShaderManager->GameState.isUnderwater;
};


bool VolumetricFogEffect::CanComposite() {
	return !compositeFailed && TheSettingManager->SettingsMain.Main.CompositeFog && Enabled && Effect && ShouldRender() &&
		Effect->GetTechniqueByName("CompositeFog") && Effect->GetParameterByName(NULL, "NVR_CompositeFlags") &&
		TheShaderManager->Chain.IsActive();
}

void VolumetricFogEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface,
	UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) {
	if (!compositeShadow && !compositeAO) {
		EffectRecord::Render(Device, RenderTarget, RenderedSurface, techniqueIndex, ClearRenderTarget, SourceBuffer);
		return;
	}
	if (!Enabled || !Effect || !ShouldRender()) { renderTime = 0; return; }

	FrameChain& chain = TheShaderManager->Chain;
	D3DXHANDLE technique = Effect->GetTechniqueByName("CompositeFog");
	D3DXHANDLE flagsHandle = Effect->GetParameterByName(NULL, "NVR_CompositeFlags");
	if (compositeFailed || !technique || !flagsHandle || (compositeAO && !compositeAOTexture) || !chain.Owns(RenderTarget, RenderedSurface))
		return;

	auto timer = TimeLogger();
	GpuScope gpuScope(TheRenderManager->device, Name);
	D3DXVECTOR4 flags(compositeShadow ? 1.0f : 0.0f, compositeAO ? 1.0f : 0.0f, 0.0f, 0.0f);
	HRESULT result = Effect->SetTechnique(technique);
	if (SUCCEEDED(result)) {
		SetCT();
		result = Effect->SetVector(flagsHandle, &flags);
	}
	UINT passes = 0;
	if (SUCCEEDED(result)) result = Effect->Begin(&passes, 0);
	if (SUCCEEDED(result)) {
		Device->SetTexture(5, nullptr);
		result = Device->SetRenderTarget(0, chain.Output());
		if (SUCCEEDED(result)) result = Effect->BeginPass(0);
		if (SUCCEEDED(result)) {
			RebindSlotTextures();
			Device->SetTexture(5, compositeAO ? compositeAOTexture : nullptr);
			result = Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			HRESULT endResult = Effect->EndPass();
			if (SUCCEEDED(result)) result = endResult;
		}
		Effect->End();
	}
	Device->SetTexture(5, nullptr);
	Device->SetRenderTarget(0, RenderTarget);
	if (FAILED(result)) {
		compositeFailed = true;
		Logger::Log("Composite fog failed (%08lx); shadows, AO and fog use their own passes until restart.", result);
		return;
	}
	chain.Commit();
	compositeApplied = true;

	static bool reported = false;
	if (!reported) {
		Logger::Log("Composite fog active: the sun-shadow composite and the AO combine are applied in the fog pass.");
		reported = true;
	}
	renderTime = timer.LogTime("VolumetricFog::Composite");
}