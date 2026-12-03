#pragma once

// SnowLens (NVGX, our own): during a snowstorm, flakes land on the lens, stick, melt into blurry refracting drops and fade,
// and frost creeps in from the screen edges as the storm goes on. More flakes when the wind is strong and you face into it, or
// when you look up. Under cover (the ortho map above the camera) or indoors no new flakes land and the rest melts.
// State lives on the GPU: a small grid of cells (one big and one small flake per cell: life and seed), ping-pong, and a 1 x 1
// frost level, also ping-pong. Three techniques: 0 the full-screen composite (in the frame chain, next to WaterLens), 1 the cell
// update, 2 the frost update. No hook, patch or engine write.
class SnowLensEffect : public EffectRecord
{
public:
	SnowLensEffect() : EffectRecord("SnowLens") { usesSourceBuffer = false; };

	struct SnowLensSettingsStruct {
		float	Amount = 1.0f;			// how many flakes land
		float	FlakeSize = 1.0f;
		float	MeltSeconds = 7.0f;		// a flake's life: flake, then drop, then gone (real seconds)
		float	Frost = 0.7f;			// frost strength (0 = none)
		float	FrostSpeed = 1.0f;		// how fast it creeps in
		float	WindInfluence = 1.0f;	// how much wind speed and facing into the wind add
	};
	SnowLensSettingsStruct	Settings;

	struct SnowLensStruct {
		D3DXVECTOR4	Rate = {};		// x spawn chance per cell this frame, y melt this frame, z frost growth this frame, w frost clear this frame
		D3DXVECTOR4	Grid = {};		// x cells across, y cells down, z 1/x, w 1/y
		D3DXVECTOR4	Flags = {};		// x 1 = start empty, y 1 = shelter test with the ortho map, z 1 = snow can reach the lens, w frame seed
		D3DXVECTOR4	Look = {};		// x flake size, y frost strength, z drop refraction, w aspect
	};
	SnowLensStruct	Constants;

	struct SnowLensTexturesStruct {
		IDirect3DTexture9*	StateTexture[2] = {};
		IDirect3DSurface9*	StateSurface[2] = {};
		IDirect3DTexture9*	StateRead = nullptr;
		IDirect3DTexture9*	FrostTexture[2] = {};
		IDirect3DSurface9*	FrostSurface[2] = {};
		IDirect3DTexture9*	FrostRead = nullptr;
	};
	SnowLensTexturesStruct	Textures;

	float	Intensity = 0.0f;		// snowfall reaching the lens, 0..1 (fades in and out in real time)
	float	Exposure = 0.0f;		// this frame: Intensity x amount x wind/facing/look-up (shelter is tested on the GPU)
	double	LastFrameTime = -1.0;
	double	LastSnowTime = -1e9;	// real time snow could last reach the lens (exterior, snowing)
	double	LastRenderTime = -1e9;	// real time of the last draw (a long gap restarts the state empty)
	double	LastLogTime = -1e9;	// dev build: 5 s status log
	int		read = 0;
	int		frostRead = 0;
	UINT	gridWidth = 0, gridHeight = 0;
	UInt32	frame = 0;

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	void	RenderLens(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface);
};
