#pragma once

// Sandstorm: weather-driven dust (rolling clouds, haze, streaks, sun scattering, lamps through the dust). Ported from NVR Unofficial
// Optimized (p84), GPL, itself a port of Physically-Based-Reloaded. Native D3D9 single full-screen pass only: no dust grid / fast path, no
// grass and tree wind, no see-through-blended depth change, no underwater storm.
class SandstormEffect : public EffectRecord
{
public:
	SandstormEffect() : EffectRecord("Sandstorm") {};

	struct SandstormSettingsStruct {
		char	Keyword[128] = "sandstorm,duststorm";
		float	Visibility = 2200.0f;
		float	HeightFalloff = 2500.0f;
		float	Billowing = 0.7f;
		float	NoiseScale = 900.0f;
		float	WindSpeed = 2000.0f;
		float	MinWindSpeed = 700.0f;
		float	StreakStrength = 1.0f;
		float	DustColor[3] = { 0.86f, 0.68f, 0.48f };
		float	SunScattering = 1.5f;
		float	Brightness = 1.0f;
		float	FadeSpeed = 0.25f;
		float	LightScattering = 1.0f;
		float	EmissiveThreshold = 3.0f;
		float	EmissiveDistance = 400.0f;
		float	Steps = 12.0f;
		float	Octaves = 3.0f;
		bool	SoftEdges = true;
		bool	FineShelter = true;
		bool	ForceStorm = false;
		float	FixedTime = -1.0f;
	};
	SandstormSettingsStruct	Settings;

	struct SandstormStruct {
		D3DXVECTOR4	Data = {};
		D3DXVECTOR4	Wind = {};
		D3DXVECTOR4	Shape = {};
		D3DXVECTOR4	Color = {};
		D3DXVECTOR4	Cover = {};
		D3DXVECTOR4	Lights = {};
		D3DXVECTOR4	Emissive = {};
		D3DXVECTOR4	Water = {};
		D3DXVECTOR4	Quality = {};
	};
	SandstormStruct	Constants;

	float	Intensity = 0.0f;
	double	Time = 0.0;
	double	LastFrameTime = -1.0;
	void*	LastWeather = nullptr;
	void*	LastSecond = nullptr;
	bool	FirstIsStorm = false;
	bool	SecondIsStorm = false;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();
	bool	IsSandstorm(TESWeather* Weather);
};
