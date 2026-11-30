#pragma once

/*
* Heat haze (ported from NVR Unofficial Optimized p84, GPL; credit in THIRD-PARTY-NOTICES): distant ground ripples in the
* hot air near the horizon. Strongest on clear afternoons (PeakHour), gone at night and in rain/snow. One full-screen pass.
* Off by default (Status Enabled = false) and with Compat.OriginalBehaviour: no pass.
*/
class HeatHazeEffect : public EffectRecord
{
public:
	HeatHazeEffect() : EffectRecord("HeatHaze") { ZeroMemory(&Constants, sizeof(Constants)); };

	struct HeatHazeSettingsStruct {
		float	Strength = 2.5f;
		float	StartDistance = 1500.0f;
		float	FullDistance = 12000.0f;
		float	HorizonBand = 0.25f;
		float	NoiseScale = 40.0f;
		float	Speed = 0.6f;
		float	PeakHour = 14.5f;
		float	CloudyScale = 0.35f;
	};
	HeatHazeSettingsStruct	Settings;

	struct HeatHazeStruct {
		D3DXVECTOR4	Data;	// x = strength * heat / 1080, y = start distance, z = full distance, w = horizon band
		D3DXVECTOR4	Noise;	// x = noise scale, y = speed, z = time, w = heat
	};
	HeatHazeStruct	Constants;

	float	Heat = 0.0f;
	float	WeatherHeat = 1.0f;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();

private:
	double	LastFrameTime = -1.0;
};
