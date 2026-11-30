#pragma once

/*
* LUT color grading (off by default). A 3-D lookup texture (volume DDS, e.g. 32x32x32) from Data\Textures\Effects\LUT,
* rendered right after Coloring. Shaders.Lut.Main File is a plain setting, so Locations presets (per location, weather
* or time slot) can switch it: on a change the shown LUT moves to slot A, the new one loads into B and the shader
* crossfades A -> B over FadeSeconds. Strength mixes the graded color with the original.
*
* In-game grade (Shaders.Lut.Grade): exposure, white balance, contrast, saturation, fade and split toning applied on
* top of the file's LUT. When any of it is not neutral, the effect bakes File + grade into its own volume texture on
* the CPU (only when a value changes). The grade values are floats, so presets can blend them per weather/time.
* Bake() saves the result as a new LUT file, switches File to it and resets the grade.
*/
class LutEffect : public EffectRecord
{
public:
	LutEffect() : EffectRecord("Lut") {};

	struct LutStruct {
		D3DXVECTOR4		Data;	// x = Strength, y = Mix (0 = A, 1 = B), z = LUT size of B, w = LUT size of A
		D3DXVECTOR4		Blend;	// p84 slots: x = day weight (exterior), y = interior, z = HDRCompat, w = night/interior slots in use
		D3DXVECTOR4		Sizes;	// x = size of the night LUT, y = size of the interior LUT
	};
	LutStruct	Constants;

	struct Grade {
		float	Exposure = 0.0f, Temperature = 0.0f, Tint = 0.0f, Contrast = 1.0f, Saturation = 1.0f, Vibrance = 0.0f, Fade = 0.0f;
		float	ShadowHue = 200.0f, ShadowAmount = 0.0f, HighlightHue = 35.0f, HighlightAmount = 0.0f, SplitBalance = 0.0f;
		bool	Neutral() const;
		bool	operator==(const Grade& o) const;
	};

	void	UpdateConstants();
	void	RegisterConstants();
	void	RegisterTextures();
	void	UpdateSettings();
	bool	ShouldRender() { return LutB != nullptr; };

	bool	Bake(const std::string& asName, std::string& arMessage);	// save File + grade as <name>.dds, use it, reset the grade
	void	ResetGrade();												// grade values back to neutral

	static const char* Folder() { return "Data\\Textures\\Effects\\LUT\\"; }

private:
	IDirect3DBaseTexture9*	Load(const std::string& asFile, float& arSize);
	IDirect3DBaseTexture9*	LoadStrip(const std::string& asPath, float& arSize);	// 2-D strip image -> volume texture
	// p84-style day/night/interior slots (NightFile / InteriorFile, aliases NightLUT / InteriorLUT; off with OriginalBehaviour)
	IDirect3DBaseTexture9*	LoadSlot(const std::string& asFile, std::string& arCurrent, std::string& arFailed, float& arSize);
	IDirect3DBaseTexture9*	NightTex = nullptr;			// loaded night slot (null = same as the day LUT)
	IDirect3DBaseTexture9*	InteriorTex = nullptr;		// loaded interior slot (null = same as the day LUT)
	IDirect3DBaseTexture9*	LutN = nullptr;				// what the sampler is bound to (the slot, or the day LUT)
	IDirect3DBaseTexture9*	LutI = nullptr;
	std::string				FileN, FileI, FailedN, FailedI;
	float					SizeN = 32.0f, SizeI = 32.0f;
	bool					HdrCompat = false;
	std::map<std::string, IDirect3DVolumeTexture9*> StripCache;					// converted strips, by path
	bool	ReadFileData(const std::string& asFile, UInt32 aiSize);			// FileData from the file LUT (transient SCRATCH load) (A8R8G8B8 / X8R8G8B8)
	bool	Rebuild(int aiSlot);											// bake FileData + CurrentGrade into Graded[aiSlot]

	IDirect3DBaseTexture9*	LutA = nullptr;
	IDirect3DBaseTexture9*	LutB = nullptr;
	IDirect3DBaseTexture9*	FileTexture = nullptr;		// the file LUT of B (LutB is this, or Graded[GradedCur])
	IDirect3DVolumeTexture9* Graded[2] = {};			// ping-pong, so a crossfade keeps the old graded LUT in A
	int						GradedCur = 0;
	std::vector<UInt8>		FileData;					// file LUT as RGB bytes [b][g][r], empty = identity
	std::vector<UInt8>		GradedData;					// last baked LUT as RGB bytes (for Bake)
	UInt32					GradedSize = 0;
	Grade					CurrentGrade;
	std::string				FileB;						// file of B ("" none)
	std::string				Failed;						// last file that did not load (logged once)
	float					SizeA = 32.0f, SizeB = 32.0f;
	float					Strength = 1.0f;
	float					FadeSeconds = 2.0f;
	float					Mix = 1.0f;
	unsigned long long		LastTick = 0;
};
