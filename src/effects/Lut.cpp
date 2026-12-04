#include "Lut.h"
#include <cmath>
#include <fstream>

void LutEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_LutData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_LutBlend", &Constants.Blend);
	TheShaderManager->RegisterConstant("TESR_LutSizes", &Constants.Sizes);
}

void LutEffect::RegisterTextures() {
	TheTextureManager->RegisterTexture("TESR_LutA", &LutA);
	TheTextureManager->RegisterTexture("TESR_LutB", &LutB);
	TheTextureManager->RegisterTexture("TESR_LutN", &LutN);
	TheTextureManager->RegisterTexture("TESR_LutI", &LutI);
}

/* ---------------------------------------------------------------- grade math (gamma-encoded RGB 0..1) */

bool LutEffect::Grade::Neutral() const {
	return Exposure == 0.0f && Temperature == 0.0f && Tint == 0.0f && Contrast == 1.0f && Saturation == 1.0f && Vibrance == 0.0f &&
		Fade == 0.0f && ShadowAmount == 0.0f && HighlightAmount == 0.0f;
}

bool LutEffect::Grade::operator==(const Grade& o) const {
	return !memcmp(this, &o, sizeof(Grade));
}

namespace {
	inline float Luma(const float c[3]) { return c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f; }
	inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

	// Chroma of a fully saturated hue (luma removed), for split toning.
	void HueChroma(float afHue, float aOut[3]) {
		float h = fmodf(fmodf(afHue, 360.0f) + 360.0f, 360.0f) / 60.0f;
		float x = 1.0f - fabsf(fmodf(h, 2.0f) - 1.0f);
		float r = 0, g = 0, b = 0;
		if (h < 1) { r = 1; g = x; } else if (h < 2) { r = x; g = 1; } else if (h < 3) { g = 1; b = x; }
		else if (h < 4) { g = x; b = 1; } else if (h < 5) { r = x; b = 1; } else { r = 1; b = x; }
		float c[3] = { r, g, b };
		float y = Luma(c);
		aOut[0] = r - y; aOut[1] = g - y; aOut[2] = b - y;
	}

	struct GradeTables {
		float wb[3];
		float expo;
		float shadow[3], highlight[3];
	};

	void ApplyGrade(const LutEffect::Grade& g, const GradeTables& t, float c[3]) {
		// linear: exposure and white balance
		for (int i = 0; i < 3; i++) c[i] = powf(c[i] > 0.0f ? c[i] : 0.0f, 2.2f) * t.expo * t.wb[i];
		for (int i = 0; i < 3; i++) c[i] = powf(c[i], 1.0f / 2.2f);
		// contrast: s-curve around 0.5 that keeps 0 and 1
		if (g.Contrast != 1.0f) {
			for (int i = 0; i < 3; i++) {
				float y = Clamp01(c[i]), over = c[i] - y;
				float k = g.Contrast > 0.05f ? g.Contrast : 0.05f;
				c[i] = (y < 0.5f ? 0.5f * powf(2.0f * y, k) : 1.0f - 0.5f * powf(2.0f * (1.0f - y), k)) + over;
			}
		}
		for (int i = 0; i < 3; i++) c[i] = g.Fade + c[i] * (1.0f - g.Fade);
		float y = Luma(c);
		for (int i = 0; i < 3; i++) c[i] = y + (c[i] - y) * g.Saturation;
		if (g.Vibrance != 0.0f) {
			float mx = fmaxf(c[0], fmaxf(c[1], c[2])), mn = fminf(c[0], fminf(c[1], c[2]));
			float k = 1.0f + g.Vibrance * (1.0f - Clamp01(mx - mn));
			for (int i = 0; i < 3; i++) c[i] = y + (c[i] - y) * k;
		}
		if (g.ShadowAmount != 0.0f || g.HighlightAmount != 0.0f) {
			float yy = Clamp01(Luma(c));
			float wHi = Clamp01((yy - 0.5f + 0.5f * g.SplitBalance) * 2.0f + 0.5f);
			for (int i = 0; i < 3; i++) c[i] += t.shadow[i] * (1.0f - wHi) + t.highlight[i] * wHi;
		}
		for (int i = 0; i < 3; i++) c[i] = Clamp01(c[i]);
	}

	GradeTables MakeTables(const LutEffect::Grade& g) {
		GradeTables t;
		t.expo = powf(2.0f, g.Exposure);
		float wb[3] = { 1 + 0.25f * g.Temperature + 0.05f * g.Tint, 1 - 0.12f * g.Tint, 1 - 0.25f * g.Temperature + 0.05f * g.Tint };
		float l = Luma(wb);
		for (int i = 0; i < 3; i++) t.wb[i] = wb[i] / (l > 0.01f ? l : 0.01f);
		HueChroma(g.ShadowHue, t.shadow);
		HueChroma(g.HighlightHue, t.highlight);
		for (int i = 0; i < 3; i++) { t.shadow[i] *= g.ShadowAmount * 0.25f; t.highlight[i] *= g.HighlightAmount * 0.25f; }
		return t;
	}
}

/* ---------------------------------------------------------------- textures */

// A strip image (.png/.bmp/.jpg/.tga, also a 2-D .dds): N*N wide, N high, blue cell left to right, red across each
// cell, green down. The usual ReShade/Unity layout. Converted once to an N^3 volume texture, kept in StripCache.
IDirect3DBaseTexture9* LutEffect::LoadStrip(const std::string& asPath, float& arSize) {
	auto cached = StripCache.find(asPath);
	if (cached != StripCache.end()) {
		D3DVOLUME_DESC desc;
		cached->second->GetLevelDesc(0, &desc);
		arSize = (float)desc.Width;
		return cached->second;
	}
	IDirect3DDevice9* device = TheRenderManager ? TheRenderManager->device : nullptr;
	if (!device) return nullptr;
	IDirect3DTexture9* image = nullptr;
	if (FAILED(D3DXCreateTextureFromFileExA(device, asPath.c_str(), D3DX_DEFAULT_NONPOW2, D3DX_DEFAULT_NONPOW2, 1, 0, D3DFMT_A8R8G8B8,
		D3DPOOL_SCRATCH, D3DX_FILTER_NONE, D3DX_FILTER_NONE, 0, nullptr, nullptr, &image))) return nullptr;
	D3DSURFACE_DESC sd;
	image->GetLevelDesc(0, &sd);
	const UInt32 n = sd.Height;
	IDirect3DVolumeTexture9* volume = nullptr;
	D3DLOCKED_RECT src;
	if (n < 2 || n > 128 || sd.Width != n * n) {
		Logger::Log("[Lut] %s is %ux%u; a strip LUT must be N*N wide and N high (e.g. 1024x32)", asPath.c_str(), sd.Width, sd.Height);
	}
	else if (SUCCEEDED(device->CreateVolumeTexture(n, n, n, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &volume, nullptr)) &&
		SUCCEEDED(image->LockRect(0, &src, nullptr, D3DLOCK_READONLY))) {
		D3DLOCKED_BOX dst;
		if (SUCCEEDED(volume->LockBox(0, &dst, nullptr, 0))) {
			for (UInt32 b = 0; b < n; b++)
				for (UInt32 g = 0; g < n; g++) {
					const UInt32* in = (const UInt32*)((const UInt8*)src.pBits + g * src.Pitch) + b * n;
					UInt32* out = (UInt32*)((UInt8*)dst.pBits + b * dst.SlicePitch + g * dst.RowPitch);
					for (UInt32 r = 0; r < n; r++) out[r] = in[r] | 0xFF000000;
				}
			volume->UnlockBox(0);
		}
		image->UnlockRect(0);
	}
	image->Release();
	if (!volume) return nullptr;
	StripCache[asPath] = volume;
	arSize = (float)n;
	Logger::Log("[Lut] converted strip %s to %ux%ux%u", asPath.c_str(), n, n, n);
	return volume;
}

// A LUT from the LUT folder: a volume DDS (cached by the texture manager) or a strip image (LoadStrip). Null if missing.
IDirect3DBaseTexture9* LutEffect::Load(const std::string& asFile, float& arSize) {
	if (asFile.empty() || asFile.find("..") != std::string::npos) return nullptr;
	const size_t dot = asFile.find_last_of('.');
	const std::string ext = dot == std::string::npos ? std::string() : asFile.substr(dot);
	if (_stricmp(ext.c_str(), ".dds")) return TheSettingManager->Original() ? nullptr : LoadStrip(std::string(Folder()) + asFile, arSize);
	D3DXIMAGE_INFO info;	// a 2-D DDS is a strip too
	if (SUCCEEDED(D3DXGetImageInfoFromFileA((std::string(Folder()) + asFile).c_str(), &info)) && info.ResourceType == D3DRTYPE_TEXTURE)
		return TheSettingManager->Original() ? nullptr : LoadStrip(std::string(Folder()) + asFile, arSize);
	IDirect3DBaseTexture9* texture = TheTextureManager->GetFileTexture(std::string(Folder()) + asFile, TextureRecord::TextureRecordType::VolumeBuffer);
	if (!texture || texture->GetType() != D3DRTYPE_VOLUMETEXTURE) return nullptr;
	D3DVOLUME_DESC desc;
	if (FAILED(((IDirect3DVolumeTexture9*)texture)->GetLevelDesc(0, &desc)) || desc.Width < 2) return nullptr;
	arSize = (float)desc.Width;
	return texture;
}

// p84 presets name their neutral LUT neutral_lut.png; ours is neutral_32.dds.
static std::string MapP84Name(const std::string& asFile) {
	return !_stricmp(asFile.c_str(), "neutral_lut.png") ? std::string("neutral_32.dds") : asFile;
}

// One extra slot: "" (or a failed load) = none. Logs once per change.
IDirect3DBaseTexture9* LutEffect::LoadSlot(const std::string& asFile, std::string& arCurrent, std::string& arFailed, float& arSize) {
	static std::map<std::string, IDirect3DBaseTexture9*> loaded;
	if (!_stricmp(asFile.c_str(), arCurrent.c_str())) { auto it = loaded.find(arCurrent); return it == loaded.end() ? nullptr : it->second; }
	if (!arFailed.empty() && !_stricmp(asFile.c_str(), arFailed.c_str())) return nullptr;
	if (asFile.empty()) { arCurrent.clear(); return nullptr; }
	float size = 32.0f;
	IDirect3DBaseTexture9* tex = Load(asFile, size);
	if (!tex) { Logger::Log("[Lut] could not load slot LUT '%s%s'", Folder(), asFile.c_str()); arFailed = asFile; return nullptr; }
	arFailed.clear();
	arCurrent = asFile;
	arSize = size;
	loaded[asFile] = tex;
	Logger::Log("[Lut] slot LUT %s (%gx%gx%g)", asFile.c_str(), size, size, size);
	return tex;
}

// The file LUT itself lives in D3DPOOL_DEFAULT (not lockable), so the CPU copy comes from a transient SCRATCH load of the same
// file, released right away.
bool LutEffect::ReadFileData(const std::string& asFile, UInt32 aiSize) {
	FileData.clear();
	IDirect3DDevice9* device = TheRenderManager ? TheRenderManager->device : nullptr;
	if (!device) return false;
	IDirect3DVolumeTexture9* vol = nullptr;
	if (FAILED(D3DXCreateVolumeTextureFromFileExA(device, (std::string(Folder()) + asFile).c_str(), D3DX_DEFAULT, D3DX_DEFAULT, D3DX_DEFAULT, 1, 0,
		D3DFMT_UNKNOWN, D3DPOOL_SCRATCH, D3DX_FILTER_NONE, D3DX_FILTER_NONE, 0, nullptr, nullptr, &vol)) || !vol) return false;
	struct Releaser { IDirect3DVolumeTexture9* v; ~Releaser() { v->Release(); } } releaser{ vol };
	D3DVOLUME_DESC desc;
	if (FAILED(vol->GetLevelDesc(0, &desc)) || (desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8) ||
		desc.Width != aiSize || desc.Height != aiSize || desc.Depth != aiSize) return false;
	D3DLOCKED_BOX box;
	if (FAILED(vol->LockBox(0, &box, nullptr, D3DLOCK_READONLY))) return false;
	FileData.resize((size_t)aiSize * aiSize * aiSize * 3);
	size_t o = 0;
	for (UInt32 b = 0; b < aiSize; b++)
		for (UInt32 g = 0; g < aiSize; g++) {
			const UInt8* row = (const UInt8*)box.pBits + b * box.SlicePitch + g * box.RowPitch;
			for (UInt32 r = 0; r < aiSize; r++, o += 3) { FileData[o] = row[r * 4 + 2]; FileData[o + 1] = row[r * 4 + 1]; FileData[o + 2] = row[r * 4]; }
		}
	vol->UnlockBox(0);
	return true;
}

// File LUT (or identity) + grade -> Graded[aiSlot]. A few ms for 32^3; runs only when File or a grade value changes.
bool LutEffect::Rebuild(int aiSlot) {
	IDirect3DDevice9* device = TheRenderManager ? TheRenderManager->device : nullptr;
	if (!device) return false;
	const UInt32 n = (UInt32)SizeB;
	if (Graded[aiSlot]) {
		D3DVOLUME_DESC desc;
		if (FAILED(Graded[aiSlot]->GetLevelDesc(0, &desc)) || desc.Width != n) { Graded[aiSlot]->Release(); Graded[aiSlot] = nullptr; }
	}
	if (!Graded[aiSlot] && FAILED(device->CreateVolumeTexture(n, n, n, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &Graded[aiSlot], nullptr))) {
		Logger::Log("[Lut] could not create the graded LUT texture");
		return false;
	}
	auto timer = TimeLogger();
	const GradeTables t = MakeTables(CurrentGrade);
	GradedData.resize((size_t)n * n * n * 3);
	GradedSize = n;
	D3DLOCKED_BOX box;
	if (FAILED(Graded[aiSlot]->LockBox(0, &box, nullptr, 0))) return false;
	const bool identity = FileData.size() != GradedData.size();
	size_t o = 0;
	for (UInt32 b = 0; b < n; b++)
		for (UInt32 g = 0; g < n; g++) {
			UInt8* row = (UInt8*)box.pBits + b * box.SlicePitch + g * box.RowPitch;
			for (UInt32 r = 0; r < n; r++, o += 3) {
				float c[3];
				if (identity) { c[0] = r / (float)(n - 1); c[1] = g / (float)(n - 1); c[2] = b / (float)(n - 1); }
				else for (int i = 0; i < 3; i++) c[i] = FileData[o + i] / 255.0f;
				ApplyGrade(CurrentGrade, t, c);
				for (int i = 0; i < 3; i++) GradedData[o + i] = (UInt8)(c[i] * 255.0f + 0.5f);
				row[r * 4] = GradedData[o + 2]; row[r * 4 + 1] = GradedData[o + 1]; row[r * 4 + 2] = GradedData[o]; row[r * 4 + 3] = 255;
			}
		}
	Graded[aiSlot]->UnlockBox(0);
	const float ms = timer.LogTime("LutEffect::Rebuild");
	static unsigned long long lastLog = 0;	// at most once per second (a blend rebuilds at BlendHz)
	if (GetTickCount64() - lastLog > 1000) { lastLog = GetTickCount64(); Logger::Log("[Lut] grade rebuilt in %.2f ms (%ux%ux%u)", ms, n, n, n); }
	return true;
}

/*
* Settings changed (menu, presets, Locations blends). A new File starts a crossfade from what is shown now; a grade
* change re-bakes B in place (presets blend the grade values themselves).
*/
void LutEffect::UpdateSettings() {
	char file[80];
	TheSettingManager->GetSettingS("Shaders.Lut.Main", "File", file);
	Strength = TheSettingManager->GetSettingF("Shaders.Lut.Main", "Strength");
	std::string nightWant, interiorWant;
	HdrCompat = false;
	if (OurFeatures::Active(OurFeatures::LutSlots)) {	// p84 preset keys, read only when ours are absent from the user's toml
		std::string alias;
		if (!TheSettingManager->HasUserKey("Shaders.Lut.Main", "File") && TheSettingManager->GetAliasS("Shaders.LUT.Main", "DayLUT", alias) && alias.size() < 80)
			strcpy(file, MapP84Name(alias).c_str());
		if (!TheSettingManager->HasUserKey("Shaders.Lut.Main", "Strength")) TheSettingManager->GetAliasF("Shaders.LUT.Main", "Strength", Strength);
		char slot[80];
		TheSettingManager->GetSettingS("Shaders.Lut.Main", "NightFile", slot);
		nightWant = slot[0] == '"' ? std::string() : std::string(slot);
		if (!TheSettingManager->HasUserKey("Shaders.Lut.Main", "NightFile") && TheSettingManager->GetAliasS("Shaders.LUT.Main", "NightLUT", alias)) nightWant = MapP84Name(alias);
		TheSettingManager->GetSettingS("Shaders.Lut.Main", "InteriorFile", slot);
		interiorWant = slot[0] == '"' ? std::string() : std::string(slot);
		if (!TheSettingManager->HasUserKey("Shaders.Lut.Main", "InteriorFile") && TheSettingManager->GetAliasS("Shaders.LUT.Main", "InteriorLUT", alias)) interiorWant = MapP84Name(alias);
		HdrCompat = TheSettingManager->GetSettingI("Shaders.Lut.Main", "HDRCompat") != 0;
		if (!TheSettingManager->HasUserKey("Shaders.Lut.Main", "HDRCompat")) TheSettingManager->GetAliasB("Shaders.LUT.Main", "HDRCompat", HdrCompat);
	}
	FadeSeconds = TheSettingManager->GetSettingF("Shaders.Lut.Main", "FadeSeconds");
	Grade grade;
	const char* gs = "Shaders.Lut.Grade";
	grade.Exposure = TheSettingManager->GetSettingF(gs, "Exposure");
	grade.Temperature = TheSettingManager->GetSettingF(gs, "Temperature");
	grade.Tint = TheSettingManager->GetSettingF(gs, "Tint");
	grade.Contrast = TheSettingManager->GetSettingF(gs, "Contrast");
	grade.Saturation = TheSettingManager->GetSettingF(gs, "Saturation");
	grade.Vibrance = TheSettingManager->GetSettingF(gs, "Vibrance");
	grade.Fade = TheSettingManager->GetSettingF(gs, "Fade");
	grade.ShadowHue = TheSettingManager->GetSettingF(gs, "ShadowHue");
	grade.ShadowAmount = TheSettingManager->GetSettingF(gs, "ShadowAmount");
	grade.HighlightHue = TheSettingManager->GetSettingF(gs, "HighlightHue");
	grade.HighlightAmount = TheSettingManager->GetSettingF(gs, "HighlightAmount");
	grade.SplitBalance = TheSettingManager->GetSettingF(gs, "SplitBalance");
	if (!TheRenderManager || !TheRenderManager->device) return;	// textures load on the first change after the device exists
	NightTex = LoadSlot(nightWant, FileN, FailedN, SizeN);
	InteriorTex = LoadSlot(interiorWant, FileI, FailedI, SizeI);

	const std::string want = file[0] == '"' ? std::string() : std::string(file);
	const bool fileChanged = _stricmp(want.c_str(), FileB.c_str()) != 0 && (Failed.empty() || _stricmp(want.c_str(), Failed.c_str()));
	if (fileChanged) {
		float size = 32.0f;
		IDirect3DBaseTexture9* texture = Load(want, size);
		if (!texture) {
			if (Failed != want) { Logger::Log("[Lut] could not load '%s%s' (needs a volume DDS or an N*N x N strip image); keeping the current LUT", Folder(), want.c_str()); Failed = want; }
		}
		else {
			Failed.clear();
			IDirect3DBaseTexture9* shown = LutB;
			const float shownSize = SizeB;
			FileTexture = texture;
			FileB = want;
			SizeB = size;
			if (!ReadFileData(want, (UInt32)size) && !grade.Neutral())
				Logger::Log("[Lut] %s is not an uncompressed 8-bit LUT; the grade is applied to a neutral LUT instead", want.c_str());
			CurrentGrade = grade;
			if (!grade.Neutral()) {
				GradedCur ^= 1;	// the old graded LUT stays in A for the crossfade
				LutB = Rebuild(GradedCur) ? (IDirect3DBaseTexture9*)Graded[GradedCur] : texture;
			}
			else LutB = texture;
			if (shown) { LutA = shown; SizeA = shownSize; Mix = 0.0f; }
			else { LutA = LutB; SizeA = SizeB; Mix = 1.0f; }	// first LUT: both slots hold it, the A sampler is never unbound
			Logger::Log("[Lut] %s %s (%gx%gx%g)%s", Mix < 1.0f ? "fading to" : "using", want.c_str(), size, size, size, grade.Neutral() ? "" : " + grade");
			return;
		}
	}
	if (!(grade == CurrentGrade) && FileTexture) {	// grade only: re-bake B in place, no crossfade
		CurrentGrade = grade;
		if (grade.Neutral()) LutB = FileTexture;
		else if (Rebuild(GradedCur)) LutB = Graded[GradedCur];
		if (Mix >= 1.0f) { LutA = LutB; SizeA = SizeB; }
	}
}

void LutEffect::UpdateConstants() {
	if (!LutB) {	// not loaded yet (no device at registration) or the file failed
		UpdateSettings();
		if (!LutB) return;
	}
	unsigned long long now = GetTickCount64();
	float dt = LastTick ? (now - LastTick) / 1000.0f : 0.0f;
	LastTick = now;
	if (Mix < 1.0f) {
		Mix = FadeSeconds > 0.001f ? Mix + dt / FadeSeconds : 1.0f;
		if (Mix > 1.0f) Mix = 1.0f;
	}
	Constants.Data.x = Strength * TheShaderManager->Effects.Sandstorm->GradeKeep();	// Strength also scales the baked-in grade
	Constants.Data.y = Mix;
	Constants.Data.z = SizeB;
	Constants.Data.w = SizeA;
	// p84 slots: a slot that is empty (or failed) uses the day LUT. Nothing is sampled extra unless one is set.
	const bool slots = NightTex || InteriorTex;
	const bool exterior = TheShaderManager->GameState.isExterior;
	Constants.Blend.x = exterior ? TheShaderManager->GameState.transitionCurve : 1.0f;
	Constants.Blend.y = exterior ? 0.0f : 1.0f;
	Constants.Blend.z = HdrCompat ? 1.0f : 0.0f;
	Constants.Blend.w = slots ? 1.0f : 0.0f;
	Constants.Sizes.x = NightTex ? SizeN : SizeB;
	Constants.Sizes.y = InteriorTex ? SizeI : SizeB;
	LutN = NightTex ? NightTex : LutB;	// samplers are never unbound; the shader reads these only when slots are in use
	LutI = InteriorTex ? InteriorTex : LutB;
}

/* ---------------------------------------------------------------- bake / reset */

void LutEffect::ResetGrade() {
	const Grade neutral;
	const char* gs = "Shaders.Lut.Grade";
	TheSettingManager->SetSettingF(gs, "Exposure", neutral.Exposure);
	TheSettingManager->SetSettingF(gs, "Temperature", neutral.Temperature);
	TheSettingManager->SetSettingF(gs, "Tint", neutral.Tint);
	TheSettingManager->SetSettingF(gs, "Contrast", neutral.Contrast);
	TheSettingManager->SetSettingF(gs, "Saturation", neutral.Saturation);
	TheSettingManager->SetSettingF(gs, "Vibrance", neutral.Vibrance);
	TheSettingManager->SetSettingF(gs, "Fade", neutral.Fade);
	TheSettingManager->SetSettingF(gs, "ShadowAmount", neutral.ShadowAmount);
	TheSettingManager->SetSettingF(gs, "HighlightAmount", neutral.HighlightAmount);
	TheSettingManager->SetSettingF(gs, "SplitBalance", neutral.SplitBalance);
}

/*
* Writes the LUT shown now (File + grade) to the LUT folder as <name>.dds, switches File to it and resets the grade:
* the picture doesn't change, but the grade is now a normal LUT file presets and other players can use.
*/
bool LutEffect::Bake(const std::string& asName, std::string& arMessage) {
	std::string name = asName;
	for (char& c : name) if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
	while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
	if (name.empty()) { arMessage = "Type a name first."; return false; }
	if (name.size() < 4 || _stricmp(name.c_str() + name.size() - 4, ".dds")) name += ".dds";
	if (name.size() >= 80) { arMessage = "Name too long."; return false; }
	if (!_stricmp(name.c_str(), FileB.c_str())) { arMessage = "That is the LUT in use now; pick another name."; return false; }
	if (CurrentGrade.Neutral() || GradedData.empty() || LutB != Graded[GradedCur]) { arMessage = "The grade is neutral: nothing to bake. Move a Grade slider first."; return false; }

	const UInt32 n = GradedSize;
	struct { char magic[4]; UInt32 h[31]; } header = {};
	memcpy(header.magic, "DDS ", 4);
	header.h[0] = 124;
	header.h[1] = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x800000;
	header.h[2] = n; header.h[3] = n; header.h[4] = n * 4; header.h[5] = n; header.h[6] = 0;
	UInt32* pf = &header.h[18];	// pixel format at byte 76
	pf[0] = 32; pf[1] = 0x41; pf[2] = 0; pf[3] = 32; pf[4] = 0x00FF0000; pf[5] = 0x0000FF00; pf[6] = 0x000000FF; pf[7] = 0xFF000000;
	header.h[26] = 0x8 | 0x1000;
	header.h[27] = 0x200000;
	std::vector<UInt8> pixels((size_t)n * n * n * 4);
	for (size_t i = 0, o = 0; i < GradedData.size(); i += 3, o += 4) { pixels[o] = GradedData[i + 2]; pixels[o + 1] = GradedData[i + 1]; pixels[o + 2] = GradedData[i]; pixels[o + 3] = 255; }

	CreateDirectoryA("Data\\Textures\\Effects", nullptr);
	CreateDirectoryA("Data\\Textures\\Effects\\LUT", nullptr);
	const std::string path = std::string(Folder()) + name;
	std::ofstream f(path, std::ios::binary | std::ios::trunc);
	if (!f) { arMessage = "Could not write " + path; return false; }
	f.write((const char*)&header, sizeof(header));
	f.write((const char*)pixels.data(), pixels.size());
	f.close();
	if (!f) { arMessage = "Could not write " + path; return false; }
	Logger::Log("[Lut] baked %s (%ux%ux%u)", path.c_str(), n, n, n);

	TheTextureManager->TextureCache.erase(path);	// a re-bake under the same name loads the new file
	std::string copy = name;
	TheSettingManager->SetSettingS("Shaders.Lut.Main", "File", &copy[0]);
	ResetGrade();
	arMessage = "Saved " + name + " and switched to it; the grade sliders are back at neutral. Pick it per weather or location like any LUT.";
	return true;
}
