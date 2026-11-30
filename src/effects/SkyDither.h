#pragma once

/*
* Sky dither (ported from NVR Unofficial Optimized p84, GPL; credit in THIRD-PARTY-NOTICES): a faint, ever-changing noise
* added just before the picture goes to the screen, so the smooth gradients of the sky don't band. SkyOnly limits it to
* sky pixels. AtToneMap also adds it inside the game's tonemap shader (where the HDR picture is rounded to 8 bits).
* Off (Enabled = false) or Compat.OriginalBehaviour: no pass and no tonemap noise.
*/
class SkyDitherEffect : public EffectRecord
{
public:
	SkyDitherEffect() : EffectRecord("SkyDither") {};

	struct SettingsStruct {
		float	Strength = 1.0f;
		bool	SkyOnly = true;
		bool	AtToneMap = true;
		int		Pattern = 0;
	};
	SettingsStruct	Settings;

	struct ConstantsStruct {
		D3DXVECTOR4	Data;	// x = strength / 255, y = sky only, z = frame
	};
	ConstantsStruct	Constants;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender() { return Settings.Strength > 0.0f && !TheSettingManager->Original(); };

private:
	UINT	frame = 0;
};
