#pragma once

// Blood on the first-person weapon, gloves and hands ([Shaders.HandBlood]). Idea and shader ported from Vegas Shaders by
// adeesababa (https://github.com/adeesababa/VegasShaders, commit 4d06d96), after mrfury97's HUD raindrops. The trigger is our
// own: BloodStains' actor watch (health lost near the camera). No hook or patch of its own, no engine write; it sets pixel
// constants c218-c219 around the first-person render and zeroes them after.
class HandBloodShaders : public ShaderCollection
{
public:
	HandBloodShaders() : ShaderCollection("HandBlood") {};

	struct HandBloodSettingsStruct {
		float	PerHit = 0.35f;
		float	Reach = 220.0f;
		float	DryTime = 90.0f;
		float	FadeTime = 600.0f;
		float	CellSize = 1.5f;
		float	Color[3] = { 0.11f, 0.012f, 0.012f };
		float	Brightness = 1.0f;
		float	Run = 1.0f;
		float	RunTime = 4.0f;
		bool	DebugView = false;
	};
	HandBloodSettingsStruct	Settings;

	void	UpdateConstants();
	void	UpdateSettings();

	static bool	CompiledIn();		// [Shaders.HandBlood.Status] Enabled at start: the object shaders carry the code
	bool	Active();				// compiled in, switched on, not OriginalBehaviour
	void	OnHit(float x, float y, float z, float scale);	// an actor (not the player) lost health there

	void	BeginFirstPerson(IDirect3DDevice9* Device);
	void	OnBind(IDirect3DDevice9* Device, const char* PixelShader, const char* VertexShader, const char* Geometry);
	void	EndFirstPerson(IDirect3DDevice9* Device);

private:
	float	amount = 0.0f;
	float	wet = 0.0f;
	float	seed = 0.0f;
	float	sinceHit = 1e6f;
	float	draw[8] = {};			// c218, c219
	bool	firstPerson = false;
	bool	set = false;
	double	lastFrameTime = -1.0;
	float	lastHour = -1.0f;
	UInt32	random = 0x1B873593u;
	GameTimeJump	timeJump;
};
