#pragma once
#include <string>
#include <vector>
#include <random>

// UNOFFICIAL: Lightning (Effects\Lightning.fx.hlsl). Our own strikes: a bolt shape built on the CPU per strike (ten kinds, Bolts.toml),
// drawn as camera-facing ribbons in the HDR chain (depth tested by hand against TESR_DepthBuffer), a screen-space light pass that lights
// the scene from the bolt for the length of its flash, a sky flash, the clouds' glow (VolumetricClouds reads GlowState), thunder through
// the game's audio after distance / 343 seconds, and a hold on the exposure adaptation while a strike is bright. See _PLAN/LIGHTNING_PLAN.md.
// Visual only: no damage, no fires. Real time, not game time. Exteriors only.
class LightningEffect : public EffectRecord
{
public:
	LightningEffect() : EffectRecord("Lightning") {};

	struct SettingsStruct {
		int		Quality = 1;				// 0: fewer segments / branches / light samples, 1: full
		float	Rate = 1.0f;				// multiplier on the strike rate
		float	Brightness = 1.0f;			// bolt and flash brightness
		float	LightStrength = 1.0f;		// how strongly the strike lights the scene
		float	MinDistance = 250.0f;		// metres
		float	MaxDistance = 8000.0f;
		float	ThunderVolume = 1.0f;
		bool	YieldToWeatherMods = false;	// no strikes of ours while the weather has its own thunder (the engine's flash is left alone)
		int		StormOverride = -1;			// testing: -1 follows the weather, 0..3 runs the random strikes at that storminess anywhere
		float	MaxBoltAngle = 24.0f;	// degrees: how high above the horizon a bolt's top reaches (keeps distant strikes small)
		float	ForceDistance = 2000.0f;	// metres, for ForceStrike
		std::string	ForceStrike;			// a kind name (or "random"): strikes once ahead of the camera, then the setting is cleared
		float	HoldStroke = 0.0f;			// testing: seconds the first return stroke is held at its peak (so a screenshot catches it)
		bool	ExposureFreeze = true;		// hold the eye adaptation (AvgLuma) while a strike is bright
		bool	InCloud = true;				// strikes (also forced ones) only where the look's coverage has cloud; the bolt's top is inside the layer
		float	NightFlashCap = 0.55f;		// share of the strike's light and sky flash left in the dark (eye adaptation boosts the night picture)
		float	HaloPx = 28.0f;				// the bolt's halo width in screen pixels (any distance)
		float	Thickness = 1.0f;			// multiplies the bolt's core and glow widths (world and pixel minimums, photo bolts too); 1 = the stock look
		float	HaloGain = 10.0f;			// the halo's strength
		float	ForceStorm = 0.0f;			// testing: seconds between strikes straight ahead, with the storm look forced (0 = off)
		std::string	StormLook;				// the cloud look ForceStorm shows (default overcast_low)
		std::string	StormKind;				// the kind ForceStorm strikes ("random" or a kind name)
		// [Shaders.Lightning.Colour]: all numeric, so Weather_<id> presets blend them
		int			ColourMode = 0;			// 0: cold blue-white, 1: the weather's lightning colour, 2: the palette below
		D3DXVECTOR3	Palette[4];				// 0..255 per channel, as picked
		float		PaletteWeight[4] = {};	// chance weight of each slot, 0 = unused
		float		Variation = 0.15f;		// palette mode: random shift per strike 0..1
		float		CoreTint = 0.0f;		// modes 1 and 2: how far the bolt's white core takes the strike's colour
	};
	SettingsStruct	Settings;

	// One kind of bolt (Bolts.toml [Kind.<name>]; the defaults below work with no file).
	struct Kind {
		std::string name;
		float	weight[3] = { 1, 1, 1 };	// chance weights at storminess 1, 2, 3
		int		levels = 6;					// midpoint displacement levels (segments = 2^levels, capped by Quality)
		float	jag = 0.20f;				// sideways displacement as a share of segment length
		float	branchChance = 0.10f;		// per main-channel vertex
		int		branchDepth = 1;
		float	branchAngle = 35.0f;		// degrees from the parent
		float	branchLength = 0.35f;		// share of the parent's remaining length
		int		strokesMin = 1, strokesMax = 2;
		float	gapMs = 90.0f;				// between restrikes
		float	leaderMs = 35.0f;			// the dim leader growing down
		float	strokeMs = 70.0f;			// return stroke decay time constant
		float	glowMs = 220.0f;			// afterglow of the channel and the light
		float	brightness = 1.0f;
		float	widthM = 1.2f;				// core width, metres (a 2 pixel minimum applies on screen)
		float	halo = 7.0f;				// halo ribbon width as a multiple of the core
		float	tint[3] = { 0.0f, 0.0f, 0.0f };	// random shift of the colour around the weather's lightning colour
		float	distMin = 0.0f, distMax = 1.0f;	// share of the Min..Max distance range
		int		shape = 0;					// 0 vertical, 1 fork, 2 from the blue, 3 positive, 4 cloud to cloud, 5 spider, 6 sheet (no bolt), 7 heat (no bolt)
		bool	thunder = true;
		bool	groundHit = true;
		float	lightRadiusM = 90.0f;		// the bolt's light falls to half at this distance
		float	skyShare = 1.0f;			// how much it lifts the sky / ambient
	};

	// One real-photo bolt: its own texture (Data\Lightning\Bolt_NN.dds, 2048x4096 or 4096x2048 DXT1), listed in Data\Lightning\BoltTextures.toml (both written by tools/Bolts).
	struct PhotoBolt {
		std::string	kind;				// single | branched | forked | multi | c2c
		int			photo = 0;			// index in the photo credits list
		float		rect[4] = {};		// u0, v0, u1, v1 of the cell's inner area (what the quad shows)
		float		top[2] = {}, ground[2] = {};	// the traced main channel's first and last point (u, v)
		float		pts[16][2] = {};	// the traced channel, top to ground (c2c: left to right)
		bool		landscape = false;
		std::string	file;				// Data\Lightning\Bolt_NN.dds
		float		texW = 1024.0f, texH = 2048.0f;	// the texture's size in texels (the u, v of the points run 0..1 across it)
		IDirect3DBaseTexture9*	texture = nullptr;	// loaded on first use
	};

	// The light and glow the strike gives right now (read by VolumetricClouds for the glow, by the exposure hold).
	struct GlowStateStruct {
		D3DXVECTOR3	position = D3DXVECTOR3(0, 0, 0);	// world, metres: in the cloud above the strike
		float		radius = 3000.0f;					// metres
		D3DXVECTOR3	colour = D3DXVECTOR3(1, 1, 1);
		float		intensity = 0.0f;					// 0..~3
		float		global = 0.0f;						// share of the glow that lights every cloud evenly (far strikes, engine flashes)
	};
	GlowStateStruct	GlowState;

	struct ConstantsStruct {
		D3DXVECTOR4	Data = {};			// x: flash 0..1+, y: light sample count, z: LightStrength, w: sky share
		D3DXVECTOR4	Colour = {};		// xyz: flash colour (linear), w: bolt brightness scale
		D3DXVECTOR4	Impact = {};		// xyz: impact point relative to the camera (units), w: strength (0 = none)
		D3DXVECTOR4	Sky = {};			// xyz: direction to the strike (world, unit), w: sky flash strength
		D3DXVECTOR4	Light = {};			// x: light radius (units), y: total channel length (units), z: night 0..1 w: underwater dim
		D3DXVECTOR4	Photo = {};			// photo bolt: x, y: the reveal axis start / end (v, or u for c2c), z: top fade length 0..1 of the axis, w: 1 when the axis is u
		D3DXVECTOR4	Photo2 = {};		// photo bolt: x, y: the texture's size in texels, z: halo width in screen pixels, w: halo gain
		D3DXVECTOR4	Points[17] = {};	// the channel's light points, relative to the camera (units); xyz, w = 1 for a used point
	};
	ConstantsStruct	Constants;

	bool	ShouldRender() override;
	void	UpdateSettings() override;
	void	UpdateConstants() override;
	void	RegisterConstants() override;
	void	Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) override;

	// For the rest of the pipeline.
	bool	FreezesExposure() const;			// a strike is bright (or just was): AvgLuma holds its value
	void	Strike(const std::string& kind, float distanceMetres);	// "random" or a kind name; ahead of the camera (the menu / ForceStrike)
	std::vector<std::string>	KindNames() const;
	bool	Active() const;						// a strike is showing
	bool	EngineFlashMuted() const { return engineFlashMuted; }	// ours has switched the engine's weather flash off
	float	LastFlash() const { return flashNow; }
	void	LoadKinds();
	std::string	Describe() const;			// one line for the menu: the last strike and the weather's storminess

private:
	// ---- one strike ----
	struct Vertex { float x, y, z, side, bright, halo, pad; };	// FVF: XYZ (relative to the camera) | TEX2: (side, brightness), (halo 0/1, unused). Photo quad: (u, v), (brightness, reveal)
	struct Path {
		std::vector<D3DXVECTOR3>	pts;	// world units
		float	width = 1.0f;				// relative thickness
		float	bright = 1.0f;				// relative brightness
		float	startAt = 0.0f;				// growth: share of the strike's leader where this path begins to appear 0..1
		float	endAt = 1.0f;
	};
	struct StrikeData {
		bool		live = false;
		const Kind*	kind = nullptr;
		unsigned	seed = 0;
		double		start = 0.0;			// the clock when the leader began (seconds)
		float		leader = 0.035f;		// seconds
		std::vector<float>	strokeAt;		// seconds after start: each return stroke
		std::vector<float>	strokePeak;		// each stroke's brightness
		float		decay = 0.07f, glow = 0.22f, total = 1.0f;
		D3DXVECTOR3	top = D3DXVECTOR3(0, 0, 0), ground = D3DXVECTOR3(0, 0, 0);	// world units
		bool		hasGround = false;
		D3DXVECTOR3	colour = D3DXVECTOR3(1, 1, 1);
		float		brightness = 1.0f;
		float		distanceM = 0.0f;
		D3DXVECTOR3	centre = D3DXVECTOR3(0, 0, 0);	// where the light / the thunder come from (world units)
		std::vector<Path>	paths;
		std::vector<D3DXVECTOR3>	lightPts;	// the main channel for the light pass (up to 16 points)
		float		channelLength = 1.0f;
		// photo bolt (photo >= 0): one upright quad, hung on the anchor
		int			photo = -1;
		bool		mirror = false;
		float		unitsPerPixel = 1.0f, stretch = 1.0f;	// world units per atlas pixel (vertical), horizontal stretch
		float		anchorUV[2] = {};
		D3DXVECTOR3	anchorWorld = D3DXVECTOR3(0, 0, 0);
		float		fadeLength = 0.0f;			// share of the axis over which the top fades in (the part inside the cloud)
		float		axisStart = 0.0f, axisEnd = 1.0f; bool axisU = false;
	};
	StrikeData		strike;
	std::vector<Kind>	kinds;
	std::vector<PhotoBolt>	photos;
	bool			atlasTried = false;
	int				lastPhoto = -1;
	double			nextForcedStorm = 0.0;
	bool			stormLookForced = false;
	bool			photoDraw = false;			// this frame's vertices are the photo quad
	void			LoadAtlas();
	int				PickPhoto(const Kind& kind, std::mt19937& rng);
	void			BuildPhotoGeometry(StrikeData& s, std::mt19937& rng);
	void			BuildPhotoQuad();
	D3DXVECTOR3		PhotoToWorld(const StrikeData& s, float u, float v, const D3DXVECTOR3& right) const;
	bool			kindsTried = false;
	std::vector<Vertex>	vertices;		// this frame's ribbons
	double			clock = 0.0, lastTime = -1.0, nextStrike = 0.0;
	float			flashNow = 0.0f, boltNow = 0.0f, growthNow = 0.0f, holdUntil = -1.0f;
	unsigned		counter = 0;
	float			holdLeft = 0.0f; bool holdDone = false;
	std::string		lastForce;
	float			savedFlashAmbient = -1.0f, savedFlashDirectional = -1.0f;	// the engine's weather flash multipliers while ours runs
	bool			engineFlashMuted = false;
	std::string		pendingForceKind; float pendingForceDistance = -1.0f;

	// thunder
	struct Thunder { double at; D3DXVECTOR3 position; float volume; int cls; bool played; };
	std::vector<Thunder>	thunderQueue;
	std::vector<std::string> thunderFiles[3];	// near, mid, far (paths under Data\Sound\)
	bool			thunderScanned = false;
	void			ScanThunder();
	void			PlayThunder(const Thunder& t);
	void			QueueThunder(const StrikeData& s);

	int				Storminess();
	bool			dryStorm = false;		// the storminess comes from the sandstorm's dry lightning: strikes need no cloud
	const Kind*		PickKind(int storm, std::mt19937& rng);
	const Kind*		FindKind(const std::string& name) const;
	bool			PickStrikePoint(const Kind& kind, std::mt19937& rng, D3DXVECTOR3& groundOut, bool& hasGround, float forcedDistanceM);
	void			StartStrike(const Kind* kind, float forcedDistanceM, unsigned seed);
	void			BuildPaths(StrikeData& s, std::mt19937& rng);
	void			ApplyColourMode(StrikeData& s, unsigned seed);	// modes 1 and 2 replace the stock colour
	void			UpdateTimeline();
	void			BuildRibbons();
	void			UpdateEngineFlash(bool ours);
	float			GroundHeight(float x, float y, bool& found);
	float			CloudBaseUnits();
	float			CloudTopUnits();
	void			UpdateGlow(const StrikeData* s);
};
