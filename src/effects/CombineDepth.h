#pragma once

class CombineDepthEffect : public EffectRecord
{
public:
	CombineDepthEffect() : EffectRecord("CombineDepth") {
		Constants.viewNearZ = 0.0f;
		Constants.ScopeLens = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	};

	HMODULE johnnyguitar = nullptr;
	bool(__cdecl* JG_SetClipDist)(float) = nullptr;
	float(__cdecl* JG_GetClipDist)() = nullptr;

	struct CombineDepthStruct {
		float viewNearZ;
		D3DXVECTOR4 ScopeLens;	// x,y: scope lens centre (uv), z: radius in screen heights (0: none), w: aspect
	};
	CombineDepthStruct	Constants;

	struct CombineDepthTextures {
		IDirect3DTexture9* CombinedDepthTexture;
		IDirect3DSurface9* CombinedDepthSurface;
	};
	CombineDepthTextures	Textures;

	float	viewModelNear = 0.0f;	// near plane of the first person camera, 0 while no custom near plane is set

	void	BeginFrame();
	void	OnFirstPersonRendered(NiCamera* camera);
	void	UpdateScope(NiCamera* camera);
	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
};