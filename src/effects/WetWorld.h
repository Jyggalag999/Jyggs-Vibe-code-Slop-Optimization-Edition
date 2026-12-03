#pragma once

#include <unordered_map>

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
		D3DXVECTOR4		Look;	// x: PuddleWater, y: PuddleTint, z: wave scale, w: wave strength (TESR_WetWorldLook)
		D3DXVECTOR4		Wet;	// x: WetLook, y: WetDarkening, z: WetSaturation, w: WetSheen (TESR_WetWorldWet)
		D3DXVECTOR4		Tint;	// rgb: puddle water tint, w: ReflectionMode (TESR_WetWorldTint)
		D3DXVECTOR4		Level;	// puddle water level: x: PuddleDepth, y: low ground reach, z: patch noise size, w: PuddleMaxRise (TESR_WetWorldLevel)
		D3DXVECTOR4		Ray;	// x: screen-space reflection ray length (TESR_WetWorldRay)
		D3DXVECTOR4		Lights;	// x: valid shadow-casting lights, y: valid plain lights (TESR_WetWorldLights)
		D3DXVECTOR4		Steps[16];	// footstep rings: x, y, feet z, age 0-1 (TESR_WetWorldSteps; size must match the shader)
		D3DXVECTOR4		StepData;	// x: rings in use, y: spread, z: strength (TESR_WetWorldStepData)
	};
	WetWorldStruct	Constants;

	bool keepComposite = true;
	bool footstepRipples = true;

	// Footstep rings in puddles: actors are followed like the snow footprints; each stride puts a ring in a small ring buffer.
	static constexpr int	StepSlots = 16;
	static constexpr double	StepLife = 1.4;		// seconds a ring lasts
	struct StepTrack { float x, y; bool left; };
	struct StepRing { float x, y, z; double born; };
	std::unordered_map<UInt32, StepTrack>	stepTracks;
	StepRing	stepRings[StepSlots] = {};
	int			stepNext = 0;
	double		lastStepWalk = 0.0;
	bool		stepLogged = false;
	void		TrackStep(UInt32 id, float x, float y, float z, float heading, float size, double now);
	void		UpdateSteps();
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
