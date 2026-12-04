#pragma once

// Sandstorm: weather-driven dust (rolling clouds, haze, streaks, sun scattering, lamps through the dust). Ported from NVR Unofficial
// Optimized (p84), GPL, itself a port of Physically-Based-Reloaded. Native D3D9 only: no dust grid / fast path, no grass and tree wind,
// no see-through-blended depth change, no underwater storm.
// Two ways to draw it: HalfRes (needs Textures\Effects\SandNoise3D.dds) marches at half resolution with a temporal history and upsamples
// by depth; otherwise the ported single full-resolution pass.
class SandstormEffect : public EffectRecord
{
public:
	static constexpr UINT	FieldRes = 256;			// must match the shader
	static constexpr float	FieldSize = 12000.0f;	// units the field map covers; must match the shader
	static constexpr float	NearTile = 600.0f;		// must match the shader
	static constexpr float	GroundDust = 1.5f;		// extra density of the dust hugging the ground
	static constexpr float	CreepTile = 140.0f;		// must match the shader: the sand photo's size on the ground
	static constexpr float	CreepSpeed = 0.3f;		// creeping sand's speed as a share of the dust's
	SandstormEffect() : EffectRecord("Sandstorm") {};

	struct SandstormSettingsStruct {
		char	Keyword[128] = "sandstorm,duststorm";
		float	Visibility = 1300.0f;
		float	HeightFalloff = 2500.0f;
		float	Plumes = 0.7f;				// contrast of the dust field: 0 an even haze, 1 thick plumes with clear gaps
		float	PlumeScale = 2500.0f;		// width of the plumes across the wind, units
		float	Warmth = 0.25f;				// how far the dust's albedo leans from white toward DustColor (0.25 = DustColor)
		float	FogTint = 0.3f;				// share of the weather's fog colour in the dust's ambient light
		float	MaxSaturation = 0.45f;		// most colour the dust may add, as a share of its brightness
		float	WindSpeed = 2000.0f;
		float	MinWindSpeed = 700.0f;
		float	Stretch = 3.0f;				// how much the dust clouds are drawn out along the wind
		float	Churn = 0.6f;				// billows rolling up and over as they travel
		float	WallDensity = 1.0f;			// how solid the storm front's wall is
		float	DustColor[3] = { 0.97f, 0.89f, 0.83f };	// a grain's single scattering albedo
		float	SunScattering = 1.5f;
		float	Brightness = 1.0f;
		float	GradeInStorm = 0.5f;		// share of the colour grade left in the full storm
		float	FadeSpeed = 0.25f;
		float	LightScattering = 1.0f;
		float	EmissiveThreshold = 3.0f;
		float	EmissiveDistance = 400.0f;
		float	Steps = 12.0f;
		bool	SoftEdges = true;
		bool	ForceStorm = false;
		float	FixedTime = -1.0f;
		// half resolution path
		bool	HalfRes = false;	// off until see-through smoke and terrain edges are checked
		float	HalfResSteps = 12.0f;		// taps of the dust field along each ray
		float	Temporal = 0.9f;
		float	SunDim = 0.85f;
		float	GroundSand = 1.0f;
		int		Debug = 0;			// dev builds only: shows an inner value of the half resolution composite
		// movement and lighting
		float	GustStrength = 0.5f;		// how much gusts swing density, speed and sheets
		float	GustPeriod = 7.0f;			// seconds from one gust to the next, about
		bool	Front = true;				// a wall rolls in when the weather turns to a sandstorm and leaves when it ends
		float	FrontDistance = 80000.0f;	// where the wall starts, game units upwind
		float	FrontHeight = 20000.0f;
		float	ForceFront = 0.0f;			// testing, one-shot: seconds one front takes to arrive (positive) or to leave (negative)
		int		DryLightning = 0;			// storminess the sandstorm gives Lightning, 0..3
		float	LampBeams = 0.0f;			// extra forward scatter around lamps
	};
	SandstormSettingsStruct	Settings;

	struct SandstormStruct {
		D3DXVECTOR4	Data = {};
		D3DXVECTOR4	Wind = {};
		D3DXVECTOR4	Shape = {};
		D3DXVECTOR4	Color = {};
		D3DXVECTOR4	Cover = {};
		D3DXVECTOR4	Lights = {};
		D3DXVECTOR4	Emissive = {};
		D3DXVECTOR4	Water = {};
		D3DXVECTOR4	Quality = {};
		D3DXVECTOR4	Tone = {};		// x fog tint, y max saturation, w sun dimming
		D3DXVECTOR4	Layers = {};	// x ground sand, y dust hugging the ground, z march taps, w history weight
		D3DXVECTOR4	Half = {};		// xy: half resolution texel, z: frame number
		D3DXVECTOR4	Drift = {};		// xy: dust pattern phase (wind frame, noise tiles), z: churn phase, w: churn
		D3DXVECTOR4	Field = {};		// xy: field map centre minus camera, z: ground at the camera, w: height map depth scale
		D3DXVECTOR4	Near = {};		// xyz: phase of the dust blowing past
		D3DXVECTOR4	Move = {};		// xyz: camera move minus dust move since the last frame
		D3DXMATRIX	PrevViewProj = {};
		D3DXVECTOR4	Gust = {};		// x: gust distance, w: gust 0..1
		D3DXVECTOR4	Front = {};		// x: distance upwind, y: edge width, z: 1 arriving, -1 leaving, 0 none, w: storm share at the camera
		D3DXVECTOR4	Front2 = {};	// x: wall height, y: wall opacity, z: lamp beams, w: wall density
		D3DXVECTOR4	Flash = {};		// xyz: strike point (camera relative), w: strength
		D3DXVECTOR4	FlashColor = {};	// xyz: strike colour, w: light radius
	};
	SandstormStruct	Constants;

	struct TexturesStruct {
		IDirect3DTexture9* FieldTexture = nullptr;	// the dust field map, FieldRes square
		IDirect3DSurface9* FieldSurface = nullptr;
		IDirect3DTexture9* CurrentTexture = nullptr;
		IDirect3DSurface9* CurrentSurface = nullptr;
		IDirect3DTexture9* HistoryTexture[2] = {};
		IDirect3DSurface9* HistorySurface[2] = {};
		IDirect3DTexture9* HistoryRead = nullptr;	// the slot TESR_SandHistory follows
	};
	TexturesStruct	Textures;

	float	Intensity = 0.0f;
	float	Gust = 0.5f;			// the gust envelope 0..1 right now (picture and, later, the wind sound)
	double	GustClock = 0.0;
	double	GustLogged = -10.0;
	double	GustTravel = 0.0;		// how far the gusts have pushed the dust beyond the steady wind (units)
	float	Share = 1.0f;			// how much of the storm is at the camera (below 1 while a front's wall is elsewhere)
	float	FrontSeconds = 0.0f;	// a forced front: how long it takes, 0 = none
	float	FrontClock = 0.0f;
	float	ForcedSide = 1.0f;		// the forced front: 1 arriving, -1 leaving
	float	FrontSide = 0.0f;		// the front now: 1 arriving, -1 leaving, 0 none
	float	FrontWindX = 0.0f, FrontWindY = 1.0f;	// the wind held while a front is up, so the wall does not swing
	float	PendingFront = 0.0f;
	bool	FrontLogged = false;
	double	Time = 0.0;
	double	LastFrameTime = -1.0;
	void*	LastWeather = nullptr;
	void*	LastSecond = nullptr;
	bool	FirstIsStorm = false;
	bool	SecondIsStorm = false;

	bool	NoiseAvailable = false;
	bool	TargetsFailed = false;
	int		HistoryIndex = 0;
	unsigned	Frame = 0;
	double	LastRenderTime = -1.0;
	D3DXVECTOR3	LastCamera = D3DXVECTOR3(0, 0, 0);
	double	NearPhase[3] = {};
	double	CreepPhase[2] = {};
	double	DustPhase[3] = {};		// pattern phases in noise tiles, wrapped: they follow the camera and the wind, so a
	D3DXVECTOR3	PhaseCamera = D3DXVECTOR3(0, 0, 0);
	D3DXVECTOR3	DriftStep = D3DXVECTOR3(0, 0, 0);	// its move since the last drawn frame
	D3DXMATRIX	LastViewProj = {};

	void	RegisterTextures();
	bool	EnsureTargets();
	void	RenderStorm(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* SourceSurface);
	void	UpdateFlash();
	void	UpdateConstants();
	void	RegisterConstants();
	void	UpdateSettings();
	bool	ShouldRender();
	bool	IsSandstorm(TESWeather* Weather);
	float	GradeKeep();			// what Lut and ImageAdjust scale their grade by (1 outside a storm)
	float	StormAmount();			// 0..1 from the weather alone (and ForceStorm), also with this effect off; -1 indoors
};
