#pragma once

class VolumetricFogEffect : public EffectRecord
{
public:
	VolumetricFogEffect() : EffectRecord("VolumetricFog") {};

	struct VolumetricFogStruct {
		D3DXVECTOR4		LowFog;
		D3DXVECTOR4		HighFog;
		D3DXVECTOR4		SimpleFog;
		D3DXVECTOR4		Blend;
		D3DXVECTOR4		Height;
		D3DXVECTOR4		Data;
		D3DXVECTOR4		Scatter;	// scatter height fog: x amount (0 = off), y density, z height falloff, w base height
		D3DXVECTOR4		Scatter2;	// x sun scatter, y anisotropy, z start distance
		D3DXVECTOR4		Modern[6];	// p84 fog model (Modern = true), see the shader
	};
	VolumetricFogStruct	Constants;

	float	Amount;
	float	AmountInteriors;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();

	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface,
		UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;
	bool	CanComposite();
	bool	compositeShadow = false;
	bool	compositeAO = false;
	bool	compositeApplied = false;
	bool	compositeFailed = false;
	IDirect3DTexture9* compositeAOTexture = nullptr;
};
