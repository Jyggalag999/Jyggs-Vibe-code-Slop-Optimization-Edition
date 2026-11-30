#pragma once

class WetWorldEffect : public EffectRecord
{
public:
	WetWorldEffect() : EffectRecord("WetWorld") {
		Constants.Data.x = 0.0f;
		Constants.Data.y = 0.0f;
		Constants.Data.z = 0.0f;
		Constants.PuddlesAnimator.Initialize(0);
	};

	struct WetWorldStruct {
		Animator		PuddlesAnimator;
		D3DXVECTOR4		Coeffs;
		D3DXVECTOR4		Data;
		D3DXVECTOR4		Lights;	// x: valid shadow-casting lights, y: valid plain lights (TESR_WetWorldLights)
	};
	WetWorldStruct	Constants;

	bool keepComposite = true;
	float increaseRate;
	float decreaseRate;

	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	void	RegisterTextures();
	bool	ShouldRender();
	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;
	const char*	PassProfileName(UINT Pass) override { return "WetWorld.Wet"; }

	// Puddle mask, in ortho map UV space, ortho map size. Rebuilt only when the ortho map was redrawn or the puddle amount moved.
	IDirect3DTexture9*	MaskTexture = nullptr;
	IDirect3DSurface9*	MaskSurface = nullptr;
	IDirect3DTexture9*	TempTexture = nullptr;
	IDirect3DSurface9*	TempSurface = nullptr;
	int					maskResolution = 0;
	UInt32				lastOrthoRedraw = 0;
	float				lastPuddleAmount = -1.0f;
	bool				maskValid = false;

	bool	EnsureMask(IDirect3DDevice9* Device, int Resolution);
	void	ReleaseMask();
	void	UpdateMask(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);
};
