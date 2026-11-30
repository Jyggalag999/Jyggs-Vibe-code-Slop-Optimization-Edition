#pragma once

// Physical sky table, ported from NVR Unofficial Optimized (p84), GPL: a 128x64 look-up of sky radiance that SKY.pso reads when
// [Shaders.Sky.Physical] Enabled. Native D3D9 only, single-scattering technique only.
class SkyViewEffect : public EffectRecord
{
public:
	SkyViewEffect() : EffectRecord("SkyView") {};

	struct TexturesStruct {
		IDirect3DTexture9* TableTexture = nullptr;
		IDirect3DSurface9* TableSurface = nullptr;
	};
	TexturesStruct	Textures;

	void	UpdateConstants() {};
	void	RegisterTextures();
	bool	ShouldRender();
	void	RenderTable(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);

private:
	float	builtSunZ = -2.0f, builtHaze = -1.0f;
	unsigned framesSinceBuilt = 0;
};
