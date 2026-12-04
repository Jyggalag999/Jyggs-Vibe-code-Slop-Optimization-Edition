// UNOFFICIAL: storm wind sounds and snow footsteps. See StormAudio.h. Original code.
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>
#include "StormAudio.h"
#include "OurFeatures.h"
#include "WeatherClass.h"

namespace StormAudio {

namespace {
	// Engine calls (all __thiscall; the handle calls take a BSSoundHandle). itr-nvse hooks the entries of
	// GetSoundHandleByFilePath and SetVolume: calling them normally goes through its handler, as intended.
	constexpr UInt32 kAudioManager		= 0x011F6EF0;
	constexpr UInt32 kGetHandleByPath	= 0x00AE5A50;
	constexpr UInt32 kPlay				= 0x00AD8830;	// (bool loop)
	constexpr UInt32 kPause				= 0x00AD88B0;
	constexpr UInt32 kStop				= 0x00AD88F0;
	constexpr UInt32 kIsPlaying			= 0x00AD8930;
	constexpr UInt32 kSetVolume			= 0x00AD89E0;
	constexpr UInt32 kRelease			= 0x00AD8D10;
	constexpr UInt32 kSetPosition		= 0x00AD8B60;	// (float x, y, z); itr-nvse hooks its entry too
	constexpr UInt32 kSetMinMax			= 0x00AD8BE0;	// (float min, max distance)
	constexpr UInt32 kFlag3D			= 0x02;
	constexpr UInt32 kIsInMenuMode		= 0x00702360;	// bool __cdecl Interface::IsInMenuMode
	constexpr UInt32 kAddResetCallback	= 0x0086BAE0;	// NiDX9Renderer: add a device reset notification
	constexpr UInt32 kFlag2D			= 0x01;
	constexpr UInt32 kFlagLoop			= 0x10;			// never 0x40000000: other plugins purge those after a load

	constexpr int kSets = 2, kSand = 0, kSnow = 1;
	constexpr int kLayers = 3;
	constexpr int kShots = 3;
	const char* const kSetName[kSets] = { "sand", "snow" };
	const char* const kFolder = "Data\\Sound\\fx\\NVR\\Wind\\";
	const char* const kPathPrefix = "fx\\NVR\\Wind\\";

	struct Handle {		// BSSoundHandle (12 bytes)
		UInt32 id = 0xFFFFFFFF; UInt8 assumeSuccess = 0; UInt8 pad[3] = {}; UInt32 state = 0;
		bool Loaded() const { return id != 0xFFFFFFFF; }
	};
	struct Voice {
		Handle		handle;
		float		sent = -1.0f;	// the volume last handed to the game
		float		base = 0.0f;	// one-shots: volume before the menu fade
		ULONGLONG	started = 0;
		bool		paused = false;
		bool		heard = false;	// steps: the game reported it playing
	};

	// snow footsteps
	constexpr int kStepVoices = 12;
	constexpr int kStepActors = 6;			// NPCs and creatures followed besides the player (the nearest)
	constexpr float kStepReach = 1500.0f;
	constexpr float kRunSpeed = 200.0f;		// units a second: faster is the run set
	const char* const kStepFolder = "Data\\Sound\\fx\\NVR\\Snow\\";
	const char* const kStepPrefix = "fx\\NVR\\Snow\\";

	struct Track {
		float	x = 0.0f, y = 0.0f, z = 0.0f;
		float	walked = 0.0f, speed = 0.0f;
		double	sampled = -1.0;
		double	logged = -10.0;
		bool	left = false;
	};
	struct Step {
		UInt32	id;
		float	x, y, z, volume, speed, stride, distance;
		UInt32	flags;
		bool	player, run, sneak, left, log;
	};

	struct SettingsStruct {
		bool	Enabled = false;
		float	WindVolume = 0.7f;
		float	GustVolume = 0.7f;
		float	InteriorVolume = 0.25f;
		bool	SnowSteps = false;
		float	SnowStepVolume = 1.0f;
		float	SnowStepMin = 0.3f;
	} Settings;

	std::unordered_map<UInt32, Track> Tracks;
	std::vector<Step>	StepQueue;
	Voice		Steps[kStepVoices];
	int			NextStep = 0;
	std::vector<std::string> WalkFiles, RunFiles;
	bool		StepsScanned = false;
	size_t		LastStepFile = 0;
	double		LastTrack = -1.0;
#ifdef NVR_DEV
	struct StepCount { unsigned walk, run, sneak; } PlayerSteps = {}, ActorSteps = {};
	unsigned	StepsPlayed = 0, StepsRefused = 0, StepsHeard = 0;
	int			StepsFollowed = 0;
	ULONGLONG	StepLogTick = 0;
#endif

	// from Update (the weather)
	float		Target[kSets] = {};		// storm strength heard now, 0..1 (interiors scaled)
	float		Outside[kSets] = {};	// the strength last seen outdoors, remembered indoors
	float		GustNow[kSets] = {};	// 0..1
	bool		GustArmed[kSets] = { true, true };
	float		PendingGust[kSets] = {};
	float		SnowFade = 0.0f;
	double		Clock = 0.0;
	double		LastGust = -10.0;
	double		LastTime = -1.0;
	ULONGLONG	UpdateTick = 0;
	bool		Interior = false;

	// mixer
	Voice		Loops[kSets][kLayers];
	Voice		Shots[kShots];
	int			NextShot = 0;
	float		Amount[kSets] = {};		// Target, smoothed
	float		Master = 0.0f;			// 1 playing, 0 faded out (menus, no world)
	ULONGLONG	MixTick = 0;
	std::vector<std::string> LoopFiles[kSets];
	std::vector<std::string> GustFiles;
	bool		Scanned = false;
	bool		ResetRegistered = false;
	unsigned	Random = 0x2545F491;
	size_t		LastShotFile = 0;
#ifdef NVR_DEV
	ULONGLONG	LogTick = 0;
	int			LoggedState = -1;
#endif

	void Event(const char* what, const char* detail, float volume) {
#ifdef NVR_DEV
		Logger::Log("StormAudio: %s %s (volume %.2f)", what, detail, volume);
#endif
	}

	bool IsPlaying(Handle& h) { return (UInt8)ThisCall(kIsPlaying, &h) != 0; }

	void Drop(Voice& v) {
		if (v.handle.Loaded()) {
			ThisCall(kStop, &v.handle);
			ThisCall(kRelease, &v.handle);
		}
		v = Voice();
	}

	void SetVolume(Voice& v, float volume) {
		volume = std::clamp(volume, 0.0f, 1.0f);
		if (fabs(volume - v.sent) < 0.004f && (volume > 0.0f || v.sent == 0.0f)) return;
		ThisCall(kSetVolume, &v.handle, volume);
		v.sent = volume;
	}

	bool Start(Voice& v, const std::string& file, float volume, bool loop) {
		Handle h;
		ThisCall(kGetHandleByPath, (void*)kAudioManager, &h, file.c_str(), (UInt32)(loop ? kFlag2D | kFlagLoop : kFlag2D), (void*)nullptr);
		v = Voice();
		v.handle = h;
		v.started = GetTickCount64();
		if (!h.Loaded()) {
			static bool warned = false;
			if (!warned) { warned = true; Logger::Log("[ERROR] StormAudio: the game's audio refused %s", file.c_str()); }
			return false;
		}
		SetVolume(v, volume);
		ThisCall(kPlay, &v.handle, (UInt32)(loop ? 1 : 0));
		return true;
	}

	void Pause(Voice& v) {
		if (!v.handle.Loaded() || v.paused) return;
		ThisCall(kPause, &v.handle);
		v.paused = true;
	}

	void Resume(Voice& v, bool loop) {
		if (!v.handle.Loaded() || !v.paused) return;
		ThisCall(kPlay, &v.handle, (UInt32)(loop ? 1 : 0));
		v.paused = false;
		v.started = GetTickCount64();	// give it time before the "still playing?" check
	}

	void Scan() {
		if (Scanned) return;
		Scanned = true;
		const char* const patterns[3] = { "sand_loop_*.ogg", "snow_loop_*.ogg", "gust_*.ogg" };
		for (int i = 0; i < 3; i++) {
			std::vector<std::string>& list = i < kSets ? LoopFiles[i] : GustFiles;
			WIN32_FIND_DATAA data;
			HANDLE find = FindFirstFileA((std::string(kFolder) + patterns[i]).c_str(), &data);
			if (find == INVALID_HANDLE_VALUE) continue;
			do { list.push_back(std::string(kPathPrefix) + data.cFileName); } while (FindNextFileA(find, &data));
			FindClose(find);
			std::sort(list.begin(), list.end());
		}
		Logger::Log("StormAudio: %u sand loops, %u snow loops, %u gusts in %s", (unsigned)LoopFiles[kSand].size(), (unsigned)LoopFiles[kSnow].size(), (unsigned)GustFiles.size(), kFolder);
	}

	bool __cdecl OnDeviceReset(bool beforeReset, void*) {
		if (beforeReset) Reset("device reset");
		return true;
	}

	// How loud each layer is for the gust g and a slow swell s (files in name order: see tools/StormSounds).
	float LayerWeight(int set, int layer, float g, float s) {
		if (set == kSand) {
			if (layer == 0) return 0.5f + 0.3f * g;		// heavy wind
			if (layer == 1) return 0.2f + 0.8f * g;		// gusting sand grain
			return 0.4f + 0.3f * s;						// sand bed
		}
		if (layer == 0) return 0.15f + 0.7f * g;		// howl
		if (layer == 1) return 0.65f + 0.15f * s;		// storm bed
		return 0.2f + 0.35f * g;						// fine snow hiss
	}

	float Smooth(double x) {	// smooth value noise 0..1
		const double i = floor(x);
		const float f = (float)(x - i);
		auto at = [](double n) { const double v = sin(n * 91.7 + 47.3) * 43758.5453; return (float)(v - floor(v)); };
		const float a = at(i), b = at(i + 1.0);
		return a + (b - a) * f * f * (3.0f - 2.0f * f);
	}

	float Approach(float value, float target, float step) {
		return value < target ? (std::min)(target, value + step) : (std::max)(target, value - step);
	}

	// ---- snow footsteps ----

	float SnowCover() {
		SnowAccumulationEffect* snow = TheShaderManager->Effects.SnowAccumulation;
		return (snow && snow->Enabled) ? snow->Constants.Data.w : 0.0f;
	}

	// One actor's position: a step each time it has covered a stride on the ground. The stride grows with the speed, so a
	// run does not rattle and a slow walk does not lag.
	void TrackSteps(TESObjectREFR* ref, float distance, float size, float cover, double now) {
		Track& t = Tracks[ref->refID];
		const float x = ref->pos.x, y = ref->pos.y, z = ref->pos.z;
		const double dt = now - t.sampled;
		const float dx = x - t.x, dy = y - t.y, dz = z - t.z;
		const bool fresh = t.sampled < 0.0 || dt > 0.3 || dt <= 0.0;	// new, or not followed for a while
		t.x = x; t.y = y; t.z = z;
		t.sampled = now;
		const float moved = sqrtf(dx * dx + dy * dy);
		if (fresh || moved > 1200.0f * (float)dt + 40.0f) {	// the second: moved by a script or a door
			t.walked = 30.0f * size;
			t.speed = 0.0f;
			return;
		}
		const float speed = moved / (float)dt;
		t.speed = t.speed > 0.0f ? 0.5f * (t.speed + speed) : speed;

		Actor* actor = (Actor*)ref;
		const UInt32 flags = actor->actorMover ? actor->actorMover->GetMovementFlags() : 0;
		const bool down = actor->lifeState >= 1 && actor->lifeState <= 3;	// dying, dead, unconscious
		const bool airborne = fabsf(dz) > moved && fabsf(dz) > 150.0f * (float)dt;
		if (down || airborne || (flags & 0x800) || speed < 25.0f) {	// 0x800 swimming
			t.walked = 30.0f * size;	// standing: the next step comes soon after setting off
			if (speed < 25.0f) t.speed = 0.0f;
			return;
		}

		const float stride = std::clamp(35.0f + 0.25f * t.speed, 40.0f, 120.0f) * size;
		t.walked += moved;
		if (t.walked < stride) return;
		t.walked = fmodf(t.walked, stride);	// at most one step a sample
		if (StepQueue.size() >= kStepVoices) return;

		Step s = {};
		s.id = ref->refID;
		s.player = ref == (TESObjectREFR*)Player;
		s.run = t.speed > kRunSpeed;
		s.sneak = (flags & 0x400) != 0;
		s.left = t.left;
		t.left = !t.left;
		const float side = (s.left ? 8.0f : -8.0f) * size;	// beside the path
		s.x = x - dy / moved * side;
		s.y = y + dx / moved * side;
		s.z = z;
		const float amount = std::clamp((cover - Settings.SnowStepMin) / (std::max)(1.0f - Settings.SnowStepMin, 0.05f), 0.0f, 1.0f);
		s.volume = Settings.SnowStepVolume * (0.45f + 0.55f * amount) * (s.run ? 1.0f : 0.8f) * (s.sneak ? 0.35f : 1.0f);
		s.speed = t.speed;
		s.stride = stride;
		s.distance = distance;
		s.flags = flags;
		s.log = now - t.logged >= 1.0;
		if (s.log) t.logged = now;
		StepQueue.push_back(s);
#ifdef NVR_DEV
		StepCount& count = s.player ? PlayerSteps : ActorSteps;
		(s.run ? count.run : count.walk)++;
		if (s.sneak) count.sneak++;
#endif
	}

	// The player and the nearest NPCs and creatures, about 20 times a second.
	void FollowActors(double now) {
		const float cover = SnowCover();
		const bool lies = !TheSettingManager->GameLoading && TheShaderManager->GameState.isExterior
			&& cover > Settings.SnowStepMin && Player && Tes && Tes->gridCellArray;
		if (!lies) {
			Tracks.clear();
#ifdef NVR_DEV
			StepsFollowed = 0;
#endif
			return;
		}
		if (now >= LastTrack && now - LastTrack < 0.05) return;
		LastTrack = now;
		if (Tracks.size() > 256) Tracks.clear();

		const float px = Player->pos.x, py = Player->pos.y, pz = Player->pos.z;
		std::vector<std::pair<float, TESObjectREFR*>> others;
		GridCellArray* cells = Tes->gridCellArray;
		const UInt32 count = cells->size * cells->size;
		for (UInt32 i = 0; i < count; i++) {
			TESObjectCELL* cell = cells->GetCell(i);
			if (!cell || cell->IsInterior()) continue;
			for (TList<TESObjectREFR>::Entry* entry = &cell->objectList.First; entry; entry = entry->next) {
				TESObjectREFR* ref = entry->item;
				if (!ref || ref == (TESObjectREFR*)Player || !ref->baseForm) continue;
				const UInt8 type = ref->baseForm->formType;
				if (type != TESForm::FormType::kFormType_NPC && type != TESForm::FormType::kFormType_Creature) continue;
				const float dx = ref->pos.x - px, dy = ref->pos.y - py, dz = ref->pos.z - pz;
				const float distance = dx * dx + dy * dy + dz * dz;
				if (distance > kStepReach * kStepReach || !ref->GetNode()) continue;
				others.push_back({ distance, ref });
			}
		}
		std::sort(others.begin(), others.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		if (others.size() > (size_t)kStepActors) others.resize(kStepActors);

		TrackSteps((TESObjectREFR*)Player, 0.0f, 1.0f, cover, now);
		for (const auto& n : others) TrackSteps(n.second, sqrtf(n.first), std::clamp(n.second->scale, 0.5f, 2.0f), cover, now);
#ifdef NVR_DEV
		StepsFollowed = (int)others.size();
#endif
	}

	void ScanSteps() {
		if (StepsScanned) return;
		StepsScanned = true;
		for (int i = 0; i < 2; i++) {
			std::vector<std::string>& list = i ? RunFiles : WalkFiles;
			WIN32_FIND_DATAA data;
			HANDLE find = FindFirstFileA((std::string(kStepFolder) + (i ? "run_*.ogg" : "walk_*.ogg")).c_str(), &data);
			if (find == INVALID_HANDLE_VALUE) continue;
			do { list.push_back(std::string(kStepPrefix) + data.cFileName); } while (FindNextFileA(find, &data));
			FindClose(find);
			std::sort(list.begin(), list.end());
		}
		Logger::Log("StormAudio: %u walk and %u run snow steps in %s", (unsigned)WalkFiles.size(), (unsigned)RunFiles.size(), kStepFolder);
	}

	void PlayStep(const Step& s, float master, ULONGLONG now) {
		const std::vector<std::string>& files = (s.run && !RunFiles.empty()) || WalkFiles.empty() ? RunFiles : WalkFiles;
		if (files.empty()) return;
		Random = Random * 1664525u + 1013904223u + (unsigned)now;
		size_t pick = (Random >> 8) % files.size();
		if (pick == LastStepFile) pick = (pick + 1) % files.size();
		LastStepFile = pick;

		Voice& v = Steps[NextStep];
		NextStep = (NextStep + 1) % kStepVoices;
		Drop(v);
		ThisCall(kGetHandleByPath, (void*)kAudioManager, &v.handle, files[pick].c_str(), (UInt32)kFlag3D, (void*)nullptr);
		if (!v.handle.Loaded()) {
			static bool warned = false;
			if (!warned) { warned = true; Logger::Log("[ERROR] StormAudio: the game's audio refused %s", files[pick].c_str()); }
#ifdef NVR_DEV
			StepsRefused++;
#endif
			return;
		}
		v.base = s.volume;
		v.started = now;
		ThisCall(kSetPosition, &v.handle, s.x, s.y, s.z);
		SetVolume(v, s.volume * master);
		ThisCall(kSetMinMax, &v.handle, 150.0f, 1800.0f);
		ThisCall(kPlay, &v.handle, (UInt32)0);
#ifdef NVR_DEV
		StepsPlayed++;
		if (s.log) Logger::Log("SnowSteps: %s %08X %s foot, %s%s, %s volume %.2f, speed %.0f stride %.0f dist %.0f flags %04X, handle %08X",
			s.player ? "player" : "actor", s.id, s.left ? "left" : "right", s.run ? "run" : "walk", s.sneak ? " sneaking" : "",
			files[pick].c_str(), s.volume * master, s.speed, s.stride, s.distance, s.flags, v.handle.id);
#endif
	}
}

void UpdateSettings() {
	Settings.Enabled = OurFeatures::Active(OurFeatures::StormSounds);
	Settings.WindVolume = std::clamp(TheSettingManager->GetSettingF("Shaders.StormAudio.Main", "WindVolume"), 0.0f, 1.0f);
	Settings.GustVolume = std::clamp(TheSettingManager->GetSettingF("Shaders.StormAudio.Main", "GustVolume"), 0.0f, 1.0f);
	Settings.InteriorVolume = std::clamp(TheSettingManager->GetSettingF("Shaders.StormAudio.Main", "InteriorVolume"), 0.0f, 1.0f);
	Settings.SnowSteps = OurFeatures::Active(OurFeatures::SnowSteps);
	Settings.SnowStepVolume = std::clamp(TheSettingManager->GetSettingF("Shaders.StormAudio.Main", "SnowStepVolume"), 0.0f, 1.0f);
	Settings.SnowStepMin = std::clamp(TheSettingManager->GetSettingF("Shaders.StormAudio.Main", "SnowStepMin"), 0.0f, 1.0f);
}

void Update() {
	const double now = TheFrameRateManager->Time;
	if (now == LastTime) return;
	LastTime = now;
	UpdateTick = GetTickCount64();
	if (!Settings.SnowSteps) Tracks.clear();
	if (!Settings.Enabled) Target[kSand] = Target[kSnow] = 0.0f;
	if (!Settings.Enabled && !Settings.SnowSteps) return;

	if (!ResetRegistered) {
		NiDX9Renderer* renderer = NiDX9Renderer::GetSingleton();
		if (renderer) {
			ThisCall(kAddResetCallback, renderer, (void*)OnDeviceReset, (void*)nullptr);
			ResetRegistered = true;
		}
	}

	if (Settings.SnowSteps) FollowActors(now);
	if (!Settings.Enabled) return;

	const float elapsed = std::clamp((float)TheFrameRateManager->ElapsedTime, 0.0f, 0.1f);
	Clock += elapsed;

	Sky* WorldSky = Tes ? Tes->sky : nullptr;
	const float wind = WorldSky ? std::clamp(WorldSky->windSpeed, 0.0f, 1.0f) : 0.0f;
	Interior = !TheShaderManager->GameState.isExterior;

	// sandstorm gusts are the picture's own; snow gusts come quicker and harder with the weather's wind
	SandstormEffect* sandstorm = TheShaderManager->Effects.Sandstorm;
	GustNow[kSand] = sandstorm->Gust;
	const double period = 9.0 - 5.0 * wind;
	const float wave = 0.7f * Smooth(Clock / period) + 0.3f * Smooth(Clock / (period * 0.37) + 17.0);
	const float lift = std::clamp((wave - 0.25f) * 2.0f, 0.0f, 1.0f);
	GustNow[kSnow] = lift * lift * (3.0f - 2.0f * lift);

	if (!Interior && WorldSky) {
		float sand = sandstorm->Enabled ? sandstorm->Intensity : 0.0f;
		if (sandstorm->Constants.Front.z != 0.0f) sand *= 0.15f + 0.85f * std::clamp(sandstorm->Constants.Front.w, 0.0f, 1.0f);	// the wall is far off

		TESWeather* first = WorldSky->firstWeather;
		TESWeather* second = WorldSky->secondWeather;
		const bool transition = second && second != first;
		const float pct = std::clamp(WorldSky->weatherPercent, 0.0f, 1.0f);
		float snow = 0.0f;
		if (first && WeatherClass::IsSnow(first)) snow += transition ? pct : 1.0f;
		else if (TheShaderManager->GameState.isSnow) snow = 1.0f;	// forced snow (testing)
		if (transition && WeatherClass::IsSnow(second)) snow += 1.0f - pct;
		SnowFade = Approach(SnowFade, (std::min)(snow, 1.0f), 0.25f * elapsed);

		Outside[kSand] = std::clamp(sand, 0.0f, 1.0f);
		Outside[kSnow] = SnowFade * (0.35f + 0.65f * wind);
	}

	for (int set = 0; set < kSets; set++) {
		Target[set] = Outside[set] * (Interior ? Settings.InteriorVolume : 1.0f);

		if (GustNow[set] < 0.45f) GustArmed[set] = true;
		else if (GustNow[set] > 0.75f && GustArmed[set]) {
			GustArmed[set] = false;
			if (Target[set] > 0.15f * (Interior ? Settings.InteriorVolume : 1.0f) && Clock - LastGust > 3.0) {
				LastGust = Clock;
				PendingGust[set] = Target[set] * Settings.GustVolume * (0.6f + 0.4f * GustNow[set]);
			}
		}
	}
}

void MainLoop() {
	const ULONGLONG now = GetTickCount64();
	if (now - MixTick < 33) return;
	const float dt = (std::min)((now - MixTick) * 0.001f, 0.1f);
	MixTick = now;

	bool loaded = false;
	for (auto& set : Loops) for (Voice& v : set) loaded |= v.handle.Loaded();
	for (Voice& v : Shots) loaded |= v.handle.Loaded();
	for (Voice& v : Steps) loaded |= v.handle.Loaded();
	if (!Settings.Enabled && !Settings.SnowSteps && !loaded) return;

	const bool menu = ((bool(__cdecl*)())kIsInMenuMode)();
	const bool loading = TheSettingManager->GameLoading;
	const bool stale = now - UpdateTick > 500;	// the world is not being drawn
	const bool silent = menu || loading || stale;	// alt-tab: the game stops its main loop and pauses all audio itself

	Master = Approach(Master, silent ? 0.0f : 1.0f, dt / 0.3f);
	for (int set = 0; set < kSets; set++)
		Amount[set] = Approach(Amount[set], Settings.Enabled ? (silent ? Amount[set] : Target[set]) : 0.0f, dt);
	const bool paused = silent && Master <= 0.0f;

	if (Settings.Enabled) Scan();

	const float slow = Smooth((now % 1000000) * 0.001 / 11.0);
	for (int set = 0; set < kSets; set++) {
		for (int layer = 0; layer < kLayers && layer < (int)LoopFiles[set].size(); layer++) {
			Voice& v = Loops[set][layer];
			const float volume = Amount[set] * LayerWeight(set, layer, GustNow[set], slow) * Settings.WindVolume * Master;
			if (Amount[set] <= 0.001f || Settings.WindVolume <= 0.0f) {
				if (v.handle.Loaded()) { Event("stop", LoopFiles[set][layer].c_str(), 0.0f); Drop(v); }
				continue;
			}
			if (!v.handle.Loaded()) {
				// started: also the retry delay after a refusal
				if (!silent && now - v.started > 2000 && Start(v, LoopFiles[set][layer], volume, true)) Event("start", LoopFiles[set][layer].c_str(), volume);
				continue;
			}
			if (paused) { if (!v.paused) Event("pause", LoopFiles[set][layer].c_str(), volume); Pause(v); continue; }
			if (v.paused) { Resume(v, true); Event("resume", LoopFiles[set][layer].c_str(), volume); }
			SetVolume(v, volume);
			if (now - v.started > 2000 && !IsPlaying(v.handle)) {	// the engine dropped it: start it again on the next pass
				Event("lost", LoopFiles[set][layer].c_str(), volume);
				Drop(v);
			}
		}

		if (PendingGust[set] > 0.0f) {
			const float base = PendingGust[set];
			PendingGust[set] = 0.0f;
			if (!silent && !GustFiles.empty()) {
				Random = Random * 1664525u + 1013904223u + (unsigned)now;
				size_t pick = (Random >> 8) % GustFiles.size();
				if (pick == LastShotFile) pick = (pick + 1) % GustFiles.size();
				LastShotFile = pick;
				Voice& v = Shots[NextShot];
				NextShot = (NextShot + 1) % kShots;
				Drop(v);
				if (Start(v, GustFiles[pick], base * Master, false)) {
					v.base = base;
					Event("gust", GustFiles[pick].c_str(), base);
				}
			}
		}
	}

	for (Voice& v : Shots) {
		if (!v.handle.Loaded()) continue;
		if (paused) { Pause(v); continue; }
		Resume(v, false);
		if (now - v.started > 2000 && !IsPlaying(v.handle)) { Drop(v); continue; }	// played out
		SetVolume(v, v.base * Master);
	}

	if (Settings.SnowSteps) ScanSteps();
	if (!silent && Settings.SnowSteps)
		for (const Step& s : StepQueue) PlayStep(s, Master, now);
	StepQueue.clear();	// a step that could not be heard on time is not played late

	for (Voice& v : Steps) {
		if (!v.handle.Loaded()) continue;
		if (paused) { Pause(v); continue; }
		Resume(v, false);
		if (!v.heard && IsPlaying(v.handle)) {
			v.heard = true;
#ifdef NVR_DEV
			StepsHeard++;
#endif
		}
		if (now - v.started > 1500) { Drop(v); continue; }	// the clips are well under a second
		SetVolume(v, v.base * Master);
	}

#ifdef NVR_DEV
	if (Settings.SnowSteps && now - StepLogTick >= 5000) {
		StepLogTick = now;
		Logger::Log("SnowSteps: 5 s: cover %.2f (min %.2f) exterior %d menu %d followed %d, player walk %u run %u (sneaking %u), actors walk %u run %u (sneaking %u), played %u playing seen %u refused %u",
			SnowCover(), Settings.SnowStepMin, TheShaderManager->GameState.isExterior ? 1 : 0, menu, StepsFollowed,
			PlayerSteps.walk, PlayerSteps.run, PlayerSteps.sneak, ActorSteps.walk, ActorSteps.run, ActorSteps.sneak, StepsPlayed, StepsHeard, StepsRefused);
		PlayerSteps = ActorSteps = {};
		StepsPlayed = StepsHeard = StepsRefused = 0;
	}

	const int state = (menu ? 1 : 0) | (loading ? 4 : 0) | (Interior ? 8 : 0);
	bool audible = false;
	for (auto& set : Loops) for (Voice& v : set) audible |= v.handle.Loaded();
	if ((state != LoggedState || now - LogTick >= 5000) && (audible || Target[kSand] > 0.0f || Target[kSnow] > 0.0f)) {
		LoggedState = state;
		LogTick = now;
		std::string layers;
		for (int set = 0; set < kSets; set++)
			for (int layer = 0; layer < kLayers; layer++) {
				Voice& v = Loops[set][layer];
				if (!v.handle.Loaded()) continue;
				char text[96];
				snprintf(text, sizeof(text), " %s%d[id %08X v %.2f playing %d%s]", kSetName[set], layer + 1, v.handle.id, v.sent, IsPlaying(v.handle) ? 1 : 0, v.paused ? " paused" : "");
				layers += text;
			}
		int shots = 0;
		for (Voice& v : Shots) if (v.handle.Loaded()) shots++;
		Logger::Log("StormAudio: menu %d loading %d interior %d stale %d master %.2f, sand %.2f gust %.2f, snow %.2f gust %.2f, gusts held %d, layers:%s",
			menu, loading, Interior, stale, Master, Amount[kSand], GustNow[kSand], Amount[kSnow], GustNow[kSnow], shots, layers.empty() ? " none" : layers.c_str());
	}
#endif
}

void Reset(const char* reason) {
	int released = 0;
	for (auto& set : Loops) for (Voice& v : set) { if (v.handle.Loaded()) released++; Drop(v); }
	for (Voice& v : Shots) { if (v.handle.Loaded()) released++; Drop(v); }
	for (Voice& v : Steps) { if (v.handle.Loaded()) released++; Drop(v); }
	Tracks.clear();
	StepQueue.clear();
	for (int set = 0; set < kSets; set++) { Amount[set] = Target[set] = Outside[set] = PendingGust[set] = 0.0f; }
	Master = SnowFade = 0.0f;
#ifdef NVR_DEV
	Logger::Log("StormAudio: reset (%s), %d handles released", reason, released);
	LoggedState = -1;
#endif
}

}
