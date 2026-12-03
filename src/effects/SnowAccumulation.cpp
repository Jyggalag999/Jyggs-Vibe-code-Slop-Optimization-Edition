#include <algorithm>
#include <cmath>

#include "SnowAccumulation.h"
#include "../core/GpuProfiler.h"

bool SnowAccumulationEffect::DepthActive() {
	return Depth.Enabled && DepthSurface[0] && DepthSurface[1] && !TheSettingManager->Original();
}

bool SnowAccumulationEffect::PrintsActive() {
	return Depth.Footprints && DepthActive() && PrintSurface[0] && PrintSurface[1];
}

// One actor's position: a print each time it has walked a stride, left and right of its path in turn.
void SnowAccumulationEffect::TrackActor(UInt32 id, float x, float y, float heading, float size) {
	auto found = printTracks.find(id);
	if (found == printTracks.end()) {
		printTracks[id] = { x, y, false };
		return;
	}
	PrintTrack& track = found->second;
	const float stride = Depth.PrintStride * size;
	float dx = x - track.x, dy = y - track.y;
	float dist = sqrtf(dx * dx + dy * dy);
	if (dist < stride) return;
	if (dist > stride * 6.0f) {	// moved by a script or fast travel: no trail across the jump
		track.x = x;
		track.y = y;
		return;
	}
	dx /= dist;
	dy /= dist;
	while (dist >= stride && pendingPrints.size() < 128) {
		track.x += dx * stride;
		track.y += dy * stride;
		dist -= stride;
		const float side = (track.left ? -8.0f : 8.0f) * size;	// beside the path
		track.left = !track.left;
		// toes point where the actor faces (heading is clockwise from +Y), also when walking sideways
		pendingPrints.push_back(D3DXVECTOR4(track.x + dy * side, track.y - dx * side, sinf(heading) * size, cosf(heading) * size));
	}
}

// Footprints: collect new prints from the player and loaded actors near them, and how much the old ones have filled.
void SnowAccumulationEffect::UpdatePrints(float dHours, bool snowing, double frameTime) {
	const bool exterior = TheShaderManager->GameState.isExterior;
	void* world = Tes ? (void*)Tes->worldSpace : nullptr;
	if (!PrintsActive() || !exterior || world != printWorld) {	// not kept across interiors or worldspaces (that needs a save file of its own)
		printWorld = world;
		printTracks.clear();
		pendingPrints.clear();
		printClear = true;
		printValid = false;
		printFill = 0.0f;
		PrintParams = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
		if (!PrintsActive() || !exterior) return;
	}
	if (snowing) printFill += dHours / Depth.PrintFillHours;

	const bool snowLies = Constants.Data.w > 0.05f || cpuMax > 0.1f;
	if (snowLies && frameTime - lastPrintWalk >= 0.05 && Player && Tes && Tes->gridCellArray) {
		lastPrintWalk = frameTime;
		if (printTracks.size() > 512) printTracks.clear();
		const float px = Player->pos.x, py = Player->pos.y, reach = PrintRange * 0.45f;
		TrackActor(Player->refID, px, py, Player->rot.z, 1.0f);
		GridCellArray* cells = Tes->gridCellArray;
		const UInt32 count = cells->size * cells->size;
		for (UInt32 i = 0; i < count; i++) {
			TESObjectCELL* cell = cells->GetCell(i);
			if (!cell || cell->IsInterior()) continue;
			for (TList<TESObjectREFR>::Entry* entry = &cell->objectList.First; entry; entry = entry->next) {
				TESObjectREFR* ref = entry->item;
				if (!ref || ref == Player || !ref->baseForm) continue;
				const UInt8 type = ref->baseForm->formType;
				if (type != TESForm::FormType::kFormType_NPC && type != TESForm::FormType::kFormType_Creature) continue;
				if (fabsf(ref->pos.x - px) > reach || fabsf(ref->pos.y - py) > reach || !ref->GetNode()) continue;
				TrackActor(ref->refID, ref->pos.x, ref->pos.y, ref->rot.z, std::clamp(ref->scale, 0.5f, 2.0f));
			}
		}
	}

	PrintParams = D3DXVECTOR4(printValid ? 1.0f : 0.0f, 1.0f / PrintRange, Depth.PrintDepth, printClear ? 1.0f : 0.0f);
}

// Object-top snow: the nearest actors, as upright cylinders the shader leaves bare.
void SnowAccumulationEffect::UpdateObjectSnow() {
	ObjectParams = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	if (objectSnow <= 0.0f || TheSettingManager->Original() || !TheShaderManager->GameState.isExterior || Constants.Data.w <= 0.0f && cpuMax <= 0.0f) return;
	if (!Player || !Tes || !Tes->gridCellArray) return;

	std::vector<std::pair<float, D3DXVECTOR4>> shapes;
	auto add = [&](TESObjectREFR* ref) {
		NiNode* node = ref->GetNode();
		if (!node) return;
		const float dx = ref->pos.x - Player->pos.x, dy = ref->pos.y - Player->pos.y;
		const float distance = dx * dx + dy * dy;
		if (distance > 6000.0f * 6000.0f) return;
		const float radius = std::clamp(node->GetWorldBoundRadius() * 0.6f, 35.0f, 250.0f);
		shapes.push_back({ distance, D3DXVECTOR4(ref->pos.x, ref->pos.y, ref->pos.z, radius) });
	};
	add(Player);	// third person
	GridCellArray* cells = Tes->gridCellArray;
	const UInt32 count = cells->size * cells->size;
	for (UInt32 i = 0; i < count; i++) {
		TESObjectCELL* cell = cells->GetCell(i);
		if (!cell || cell->IsInterior()) continue;
		for (TList<TESObjectREFR>::Entry* entry = &cell->objectList.First; entry; entry = entry->next) {
			TESObjectREFR* ref = entry->item;
			if (!ref || ref == Player || !ref->baseForm) continue;
			const UInt8 type = ref->baseForm->formType;
			if (type == TESForm::FormType::kFormType_NPC || type == TESForm::FormType::kFormType_Creature) add(ref);
		}
	}
	std::sort(shapes.begin(), shapes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	const int used = (int)(std::min)(shapes.size(), (size_t)ActorSlots);
	for (int i = 0; i < ActorSlots; i++) ActorShapes[i] = i < used ? shapes[i].second : D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	ObjectParams = D3DXVECTOR4(objectSnow, (float)used, 0.0f, 0.0f);
}

void SnowAccumulationEffect::UpdateConstants() {
	const bool snow = TheShaderManager->GameState.isSnow;
	const float hours = TimeGlobals::Get()->GameDaysPassed->data * 24.0f;

	// A game-time jump (a load, a wait, fast travel): no fade from where it was, the cover is where it would be by now.
	// Forwards: built up over the skipped hours at the Increase rate (snowing) or melted at the Decrease rate (not snowing).
	// Backwards (an older save) or the first frame: full cover if it snows (how long it had snowed is unknown), else none.
	if (TimeJump.Check(1.0f)) {
		const float now = Constants.SnowAccumulationAnimator.GetValue();
		float level;
		if (TimeJump.forward > 0.0f)
			level = snow ? (increaseRate > 0.0f ? now + TimeJump.forward / increaseRate : 1.0f) : (decreaseRate > 0.0f ? now - TimeJump.forward / decreaseRate : 0.0f);
		else
			level = snow ? 1.0f : 0.0f;
		level = std::clamp(level, 0.0f, 1.0f);
		Constants.SnowAccumulationAnimator.switched = snow;
		Constants.SnowAccumulationAnimator.Initialize(level);
		Constants.SnowAccumulationAnimator.running = false;
		if (!snow && level > 0.0f) Constants.SnowAccumulationAnimator.Start(decreaseRate * level, 0);	// the rest keeps melting
		else if (snow && level < 1.0f) Constants.SnowAccumulationAnimator.Start(increaseRate * (1.0f - level), 1);	// and keeps building
		Logger::Log("SnowAccumulation: game time jump (%s %.2f h), cover set to %.2f (%s)", TimeJump.forward > 0.0f ? "forwards" : "backwards or first frame", TimeJump.forward, level, snow ? "snowing" : "not snowing");
		// tier B: every texel of the depth map starts again from the global amount
		refillNext = true;
		cpuMax = level;
		printWorld = nullptr;	// and the footprints are gone
	}


	// Snow Accumulation
	if (TheShaderManager->GameState.isSnow && !Constants.SnowAccumulationAnimator.switched) {
		// it just started snowing
		Constants.SnowAccumulationAnimator.switched = true;
		Constants.SnowAccumulationAnimator.Start(increaseRate, 1);
	}
	else if (!TheShaderManager->GameState.isSnow && Constants.SnowAccumulationAnimator.switched) {
		// it just stopped snowing
		Constants.SnowAccumulationAnimator.switched = false;
		Constants.SnowAccumulationAnimator.Start(decreaseRate, 0);
	}

	Constants.Data.w = Constants.SnowAccumulationAnimator.GetValue();

	// ---- Tier B: the depth map's frame constants
	const double frameTime = TheFrameRateManager->Time;
	const bool newFrame = frameTime != lastFrameTime;
	lastFrameTime = frameTime;
	const float dHours = (newFrame && lastHours >= 0.0f) ? std::clamp(hours - lastHours, 0.0f, 1.0f) : 0.0f;
	lastHours = hours;

	const bool depth = DepthActive();
	if (depth) {
		const float inc = (std::max)(increaseRate, 0.01f), dec = (std::max)(decreaseRate, 0.01f);
		const float maxFactor = 1.0f + Depth.Drift * 1.0f;	// the most a texel can gain per hour (upper bound for cpuMax)
		if (snow) cpuMax = (std::min)(Depth.MaxDepth, cpuMax + dHours / inc * Depth.Rate * maxFactor);
		else cpuMax = (std::max)(0.0f, cpuMax - dHours / dec);
		cpuMax = (std::max)(cpuMax, Constants.Data.w);	// never below the global cover

		Sky* sky = Tes ? Tes->sky : nullptr;
		float windDirection = sky ? sky->windDirection : 0.0f;
		if (windDirection > 6.3f) windDirection *= 0.0174532925f;
		// ortho map: depth 0..1 spans 2 x the cascade radius (see ShadowsExteriorEffect::GetCascadeViewProj)
		ShadowsExteriorEffect* shadows = TheShaderManager->Effects.ShadowsExteriors;
		const float orthoRadius = shadows ? shadows->ShadowMaps[ShadowsExteriorEffect::MapOrtho].ShadowMapCascadeCenterRadius.w : 0.0f;
		DepthConst.Params = D3DXVECTOR4(1.0f / DepthRange, DepthRange * 0.5f, Depth.Parallax, 1.0f);
		// UpdateConstants runs twice a frame (RenderHook and again before the effects); the second call sees dHours = 0, so the
		// hours are kept until the map update uses them, or the map would never build up or melt.
		const bool refill = refillNext || TheFrameRateManager->Time - lastMapTime > 0.5;
		pendingHours = refill ? 0.0f : (std::min)(pendingHours + dHours, 1.0f);	// a refill starts from the global amount, which already has them
		DepthConst.Rate = D3DXVECTOR4(snow ? pendingHours / inc * Depth.Rate : 0.0f, pendingHours / dec, Depth.MaxDepth, Depth.Drift);
		DepthConst.Flags = D3DXVECTOR4(refill ? 1.0f : 0.0f, Depth.SunMelt, Depth.LightMelt,
			orthoRadius > 1.0f ? orthoRadius * 2.0f : 6000.0f);
		// ASSUMPTION as in SnowLens: (sin, cos) of Sky::windDirection is where the wind blows to.
		DepthConst.Wind = D3DXVECTOR4(sinf(windDirection), cosf(windDirection), sky ? std::clamp(sky->windSpeed, 0.0f, 1.0f) : 0.0f, (float)Depth.Debug);
		static double lastLog = 0.0;
		if (Depth.Debug > 0 && frameTime - lastLog > 5.0) { lastLog = frameTime; Logger::Log("SnowDepth: snow %d G %.3f cpuMax %.3f dH %.5f rate.x %.5f rate.y %.6f refill %.0f ortho2R %.0f", snow ? 1 : 0, Constants.Data.w, cpuMax, dHours, DepthConst.Rate.x, DepthConst.Rate.y, DepthConst.Flags.x, DepthConst.Flags.w); }
	}
	else {
		DepthConst.Params = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);	// w = 0: the overlay does not read the map
		cpuMax = Constants.Data.w;
	}

	if (newFrame) {
		UpdatePrints(dHours, snow, frameTime);
		UpdateObjectSnow();
	}

	// Melt to wet (B6): while the snow melts after a storm the ground is wet: quick rise, steady, then it follows the cover down
	// (WetWorld takes the larger of this and its own puddles). Not while it rains or snows.
	{
		const float g = Constants.Data.w;
		const bool melting = !snow && !TheShaderManager->GameState.isRainy && TheShaderManager->GameState.isExterior;
		meltWet = (depth && melting && Depth.MeltToWet > 0.0f) ? Depth.MeltToWet * std::clamp((1.0f - g) / 0.15f, 0.0f, 1.0f) * std::clamp(g / 0.25f, 0.0f, 1.0f) : 0.0f;
	}

	if (Constants.Data.w || (depth && cpuMax > 0.0f)) TheShaderManager->orthoRequired = true; // mark ortho map calculation as necessary

}

void SnowAccumulationEffect::UpdateSettings(){
	increaseRate = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "Increase");
	decreaseRate = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "Decrease");

	Constants.Data.x = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "BlurNormDropThreshhold");
	Constants.Data.y = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "BlurRadiusMultiplier");
	Constants.Data.z = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "SunPower");
	Constants.Color.x = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "SnowColorR");
	Constants.Color.y = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "SnowColorG");
	Constants.Color.z = TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "SnowColorB");

	objectSnow = std::clamp(TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "ObjectSnow"), 0.0f, 1.0f);

	NightParams.x = TheSettingManager->Original() ? 1.0f : std::clamp(TheSettingManager->GetSettingF("Shaders.SnowAccumulation.Main", "NightBrightness"), 0.2f, 1.5f);

	// ground snow textures: only with both files present (a sampler without a file reads black)
	const char* main = "Shaders.SnowAccumulation.Main";
	bool textures = TheSettingManager->GetSettingI(main, "Textures") != 0 && !TheSettingManager->Original();
	if (textures && (GetFileAttributesA("Data\\Textures\\Effects\\SnowGround\\snow_ground.dds") == INVALID_FILE_ATTRIBUTES ||
		GetFileAttributesA("Data\\Textures\\Effects\\SnowGround\\snow_ground_n.dds") == INVALID_FILE_ATTRIBUTES)) {
		Logger::Log("SnowAccumulation: Textures is on but Textures\\Effects\\SnowGround is missing: using the plain snow");
		textures = false;
	}
	GroundParams = D3DXVECTOR4(textures ? 1.0f : 0.0f, std::clamp(TheSettingManager->GetSettingF(main, "CrackFill"), 0.0f, 1.0f),
		std::clamp(TheSettingManager->GetSettingF(main, "Grain"), 0.0f, 2.0f), std::clamp(TheSettingManager->GetSettingF(main, "Sparkle"), 0.0f, 3.0f));

	const char* depth = "Shaders.SnowAccumulation.Depth";
	const bool wasOn = Depth.Enabled;
	Depth.Enabled = TheSettingManager->GetSettingI(depth, "Enabled") != 0;
	Depth.Rate = std::clamp(TheSettingManager->GetSettingF(depth, "Rate"), 0.1f, 5.0f);
	Depth.MaxDepth = std::clamp(TheSettingManager->GetSettingF(depth, "MaxDepth"), 1.0f, 3.0f);
	Depth.Drift = std::clamp(TheSettingManager->GetSettingF(depth, "Drift"), 0.0f, 2.0f);
	Depth.SunMelt = std::clamp(TheSettingManager->GetSettingF(depth, "SunMelt"), 0.0f, 3.0f);
	Depth.LightMelt = std::clamp(TheSettingManager->GetSettingF(depth, "LightMelt"), 0.0f, 3.0f);
	Depth.Parallax = std::clamp(TheSettingManager->GetSettingF(depth, "Parallax"), 0.0f, 1.0f);
	Depth.MeltToWet = std::clamp(TheSettingManager->GetSettingF(depth, "MeltToWet"), 0.0f, 1.0f);
	Depth.Footprints = TheSettingManager->GetSettingI(depth, "Footprints") != 0;
	Depth.PrintSize = std::clamp(TheSettingManager->GetSettingF(depth, "PrintSize"), 0.5f, 3.0f);
	Depth.PrintDepth = std::clamp(TheSettingManager->GetSettingF(depth, "PrintDepth"), 0.0f, 2.0f);
	Depth.PrintStride = std::clamp(TheSettingManager->GetSettingF(depth, "PrintStride"), 20.0f, 150.0f);
	Depth.PrintFillHours = std::clamp(TheSettingManager->GetSettingF(depth, "PrintFillHours"), 0.05f, 48.0f);
	Depth.Debug = std::clamp(TheSettingManager->GetSettingI(depth, "Debug"), 0, 2);
	if (Depth.Enabled && !wasOn) refillNext = true;	// switched on: start from the global amount
}

void SnowAccumulationEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SnowAccumulationParams", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_SnowAccumulationColor", &Constants.Color);
	TheShaderManager->RegisterConstant("TESR_SnowObjectParams", &ObjectParams);
	TheShaderManager->RegisterConstant("TESR_SnowActors", &ActorShapes[0]);
	TheShaderManager->RegisterConstant("TESR_SnowPrintParams", &PrintParams);
	TheShaderManager->RegisterConstant("TESR_SnowPrintUpdate", &PrintUpdate);
	TheShaderManager->RegisterConstant("TESR_SnowPrintStamps", &PrintStamps[0]);
	TheShaderManager->RegisterConstant("TESR_SnowNightParams", &NightParams);
	TheShaderManager->RegisterConstant("TESR_SnowGroundParams", &GroundParams);
	TheShaderManager->RegisterConstant("TESR_SnowDepthParams", &DepthConst.Params);
	TheShaderManager->RegisterConstant("TESR_SnowDepthRate", &DepthConst.Rate);
	TheShaderManager->RegisterConstant("TESR_SnowDepthFlags", &DepthConst.Flags);
	TheShaderManager->RegisterConstant("TESR_SnowDepthWind", &DepthConst.Wind);
}

void SnowAccumulationEffect::RegisterTextures() {
	// A32B32G32R32F: R = snow depth, G = which world tile the texel holds (packed). Two, read and write alternate.
	TheTextureManager->InitTexture("NVR_SnowDepth0", &DepthTexture[0], &DepthSurface[0], DepthRes, DepthRes, D3DFMT_A32B32G32R32F);
	TheTextureManager->InitTexture("NVR_SnowDepth1", &DepthTexture[1], &DepthSurface[1], DepthRes, DepthRes, D3DFMT_A32B32G32R32F);
	DepthReadTexture = DepthTexture[0];
	TheTextureManager->RegisterTexture("TESR_SnowDepthMap", (IDirect3DBaseTexture9**)&DepthReadTexture);
	TheTextureManager->InitTexture("NVR_SnowPrint0", &PrintTexture[0], &PrintSurface[0], PrintRes, PrintRes, D3DFMT_G32R32F);
	TheTextureManager->InitTexture("NVR_SnowPrint1", &PrintTexture[1], &PrintSurface[1], PrintRes, PrintRes, D3DFMT_G32R32F);
	PrintReadTexture = PrintTexture[0];
	TheTextureManager->RegisterTexture("TESR_SnowPrintMap", (IDirect3DBaseTexture9**)&PrintReadTexture);
	if (!PrintSurface[0] || !PrintSurface[1]) Logger::Log("[ERROR] SnowAccumulation: the footprint map (G32R32F %u x %u) could not be created; footprints stay off", PrintRes, PrintRes);
	if (!DepthSurface[0] || !DepthSurface[1]) Logger::Log("[ERROR] SnowAccumulation: the snow depth map (A32B32G32R32F %u x %u) could not be created; depth stays off", DepthRes, DepthRes);
}

bool SnowAccumulationEffect::ShouldRender() {
	return (Constants.Data.w > 0.0f || (DepthActive() && cpuMax > 0.0f)) && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater;
}

void SnowAccumulationEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) {
	if (techniqueIndex != 0) {	// the map update (RenderEffectToRT below)
		EffectRecord::Render(Device, RenderTarget, RenderedSurface, techniqueIndex, ClearRenderTarget, SourceBuffer);
		return;
	}
	if (!Enabled || !Effect || !ShouldRender()) return;
	GpuScope gpuAll(Device, Name);
	if (DepthActive()) {
		{
			GpuScope gpu(Device, "SnowAccumulation.Depth");
			DepthReadTexture = DepthTexture[depthRead];
			TheShaderManager->RenderEffectToRT(DepthSurface[1 - depthRead], this, false, 1);
			depthRead = 1 - depthRead;
			DepthReadTexture = DepthTexture[depthRead];
			pendingHours = 0.0f;
		}
		Device->SetRenderTarget(0, RenderTarget);
		lastMapTime = TheFrameRateManager->Time;
		refillNext = false;
	}
	// footprint map: only when there is something to write
	if (PrintsActive() && TheShaderManager->GameState.isExterior && (printClear || !pendingPrints.empty() || printFill >= 0.02f)) {
		GpuScope gpu(Device, "SnowAccumulation.Prints");
		const int stamps = (int)(std::min)(pendingPrints.size(), (size_t)PrintBatch);
		for (int i = 0; i < PrintBatch; i++) PrintStamps[i] = i < stamps ? pendingPrints[i] : D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
		pendingPrints.erase(pendingPrints.begin(), pendingPrints.begin() + stamps);	// the rest go in the next frame
		PrintUpdate = D3DXVECTOR4(printFill, 11.0f * Depth.PrintSize, 5.5f * Depth.PrintSize, (float)stamps);
		PrintParams.w = printClear ? 1.0f : 0.0f;
		PrintReadTexture = PrintTexture[printRead];
		TheShaderManager->RenderEffectToRT(PrintSurface[1 - printRead], this, false, 2);
		printRead = 1 - printRead;
		PrintReadTexture = PrintTexture[printRead];
		printFill = 0.0f;
		printClear = false;
		printValid = true;
		PrintParams.x = 1.0f;
		PrintParams.w = 0.0f;
		Device->SetRenderTarget(0, RenderTarget);
#ifdef NVR_DEV
		static double lastPrintLog = 0.0;
		static int printed = 0;
		printed += stamps;
		if (stamps > 0 && TheFrameRateManager->Time - lastPrintLog > 5.0) {
			lastPrintLog = TheFrameRateManager->Time;
			Logger::Log("SnowPrints: %i stamped so far, %i actors tracked, last at %.0f %.0f", printed, (int)printTracks.size(), PrintStamps[stamps - 1].x, PrintStamps[stamps - 1].y);
			for (const auto& t : printTracks) Logger::Log("SnowPrints:   actor %08X at %.0f %.0f", t.first, t.second.x, t.second.y);
		}
#endif
	}
	EffectRecord::Render(Device, RenderTarget, RenderedSurface, 0, ClearRenderTarget, SourceBuffer);
}