#pragma once

// Volumetric light (sun shafts shaded by the sun shadow maps), ported from NVR Unofficial Optimized (p84), GPL.
// Native D3D9 path only (half-resolution march, temporal keep, blur, composite); the froxel grid and fog-volume parts were not ported.
class VolumetricLightEffect : public EffectRecord
{
public:
	VolumetricLightEffect() : EffectRecord("VolumetricLight") {};

	struct LookStruct {
		float	Strength;
		float	Darken;
		float	Density;
		float	MaxDistance;
		float	Anisotropy;
	};
	struct SettingsStruct {
		LookStruct	Day;
		LookStruct	Night;
		int		Steps;
		float	Temporal;
		float	BlurRadius;
		float	RainStrength;
		float	CloudShafts;
		float	CloudShaftRange;
	};
	SettingsStruct	Settings = {};

	struct ConstantsStruct {
		D3DXVECTOR4	Data = {};
		D3DXVECTOR4	Data2 = {};
		D3DXVECTOR4	Data3 = {};
		D3DXVECTOR4	Layout = {};
		D3DXVECTOR4	Clouds = {};	// x cloud shafts (0 = off), y range (m)
		D3DXMATRIX	Reproject;
	};
	ConstantsStruct	Constants;

	struct TexturesStruct {
		IDirect3DTexture9* MarchTexture = nullptr;
		IDirect3DSurface9* MarchSurface = nullptr;
		IDirect3DTexture9* BlurTexture = nullptr;
		IDirect3DSurface9* BlurSurface = nullptr;
		IDirect3DTexture9* TempTexture = nullptr;
		IDirect3DSurface9* TempSurface = nullptr;
		IDirect3DTexture9* HistoryTexture = nullptr;
		IDirect3DSurface9* HistorySurface = nullptr;
	};
	TexturesStruct	Textures;

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	void	RenderBuffers(IDirect3DDevice9* Device);

private:
	D3DXMATRIX	lastView, lastInvView, lastProj;
	unsigned	frame = 0, lastRenderedFrame = 0;
	bool		haveHistory = false;
};
