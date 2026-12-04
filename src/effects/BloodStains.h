#pragma once
#include <unordered_map>
#include <vector>

// Blood that shows in snow and in puddles. This effect only keeps a world map of stains (wrapped around the player like the
// snow footprint map, same range); the snow overlay and WetWorld read it. Stains come from watching actors' health: a drop
// splats at the feet, death leaves a growing pool, a badly hurt actor drips as it walks. Reads only: no hook, no engine write.
// The same watch tells HandBlood about hits (effects/HandBlood.h), also indoors and with this effect off (nothing is stamped then).
class BloodStainsEffect : public EffectRecord
{
public:
	BloodStainsEffect() : EffectRecord("BloodStains") {};

	struct BloodSettingsStruct {
		float	Strength = 1.0f;
		float	LifetimeHours = 12.0f;	// game hours until a full stain has faded
		float	RainWash = 4.0f;		// fades this many times faster in rain
		float	SnowBury = 2.0f;		// game hours of snowfall that bury a stain (0 = snow does not bury)
		bool	Drips = true;
		bool	DeathPool = true;
		float	Color[3] = { 0.42f, 0.015f, 0.01f };
		bool	ForceSplat = false;		// testing, one-shot: a pool and splats ahead of the player
	};
	BloodSettingsStruct	Settings;

	static constexpr UINT	MapRes = 1024;
	static constexpr float	MapRange = 3072.0f;		// must equal SnowAccumulationEffect::PrintRange (the snow shader shares 1 / range)
	static constexpr int	Batch = 16;				// stamps one update can take (must match the shader)

	struct BloodStruct {
		D3DXVECTOR4	Params = {};	// x strength (0 = not read), y 1 / range, z rain 0..1
		D3DXVECTOR4	Color = {};		// rgb: blood colour
		D3DXVECTOR4	Update = {};	// x fade, y ageing, z stamp count, w 1 = clear
		D3DXVECTOR4	Stamps[Batch] = {};	// x, y world position, z ground height, w radius
	};
	BloodStruct	Constants;

	struct Track {
		float	x, y;			// where the last drip was
		int		health;
		float	hurt;			// damage not yet shown as a splat
		bool	dead;
		double	poolStart;		// when the death pool starts growing, < 0 = none
		float	px, py, pz;		// pool centre
		float	size;
		double	poolNext;
	};

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender();
	void	UpdateMap(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget);	// before the snow overlay and WetWorld
	float	Strength();			// 0 while off or before the map holds anything
	void	Walk(double now);	// the actor watch, at most ten times a second whoever calls it
	void	ForgetActors();		// after a load: no hits from health that differs between saves

private:
	void	Watch(TESObjectREFR* ref, double now);
	void	Stamp(float x, float y, float z, float radius);
	void	Splat(float x, float y, float z, float size, float share);
	float	Random(float from, float to);

	IDirect3DTexture9*	Texture[2] = {};
	IDirect3DSurface9*	Surface[2] = {};
	IDirect3DTexture9*	ReadTexture = nullptr;
	int		read = 0;
	std::unordered_map<UInt32, Track>	tracks;
	std::vector<D3DXVECTOR4>	pending;
	GameTimeJump	TimeJump;
	void*	mapWorld = nullptr;
	bool	clear = true;
	bool	stamping = false;	// this walk draws stains (the effect on, exterior)
	bool	valid = false;
	float	lastHours = -1.0f;
	float	pendingFade = 0.0f;
	float	pendingAge = 0.0f;
	double	lastFrameTime = -1.0;
	double	lastWalk = 0.0;
	UInt32	seed = 0x5EEDB10Du;
};
