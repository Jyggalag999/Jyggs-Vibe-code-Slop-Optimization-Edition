#include <algorithm>
#include <cmath>

#include "BloodStains.h"
#include "../core/GpuProfiler.h"

// TESActorBaseData flags of an actor base (TESNPC / TESCreature + 0x30, flags + 4): robots and the like never bleed.
static const UInt32 NoBloodSprayFlag = 1u << 11;

void BloodStainsEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_BloodParams", &Constants.Params);
	TheShaderManager->RegisterConstant("TESR_BloodColor", &Constants.Color);
	TheShaderManager->RegisterConstant("TESR_BloodUpdate", &Constants.Update);
	TheShaderManager->RegisterConstant("TESR_BloodStamps", &Constants.Stamps[0]);
}

void BloodStainsEffect::RegisterTextures() {
	// R amount, G which world tile the texel holds, B age 0 fresh .. 1 dried, A ground height. Two, read and write alternate.
	TheTextureManager->InitTexture("NVR_Blood0", &Texture[0], &Surface[0], MapRes, MapRes, D3DFMT_A32B32G32R32F);
	TheTextureManager->InitTexture("NVR_Blood1", &Texture[1], &Surface[1], MapRes, MapRes, D3DFMT_A32B32G32R32F);
	ReadTexture = Texture[0];
	TheTextureManager->RegisterTexture("TESR_BloodStainMap", (IDirect3DBaseTexture9**)&ReadTexture);
	if (!Surface[0] || !Surface[1]) Logger::Log("[ERROR] BloodStains: the stain map (A32B32G32R32F %u x %u) could not be created", MapRes, MapRes);
}

void BloodStainsEffect::UpdateSettings() {
	const char* main = "Shaders.BloodStains.Main";
	Settings.Strength = std::clamp(TheSettingManager->GetSettingF(main, "Strength"), 0.0f, 2.0f);
	Settings.LifetimeHours = std::clamp(TheSettingManager->GetSettingF(main, "LifetimeHours"), 0.1f, 240.0f);
	Settings.RainWash = std::clamp(TheSettingManager->GetSettingF(main, "RainWash"), 1.0f, 50.0f);
	Settings.SnowBury = std::clamp(TheSettingManager->GetSettingF(main, "SnowBury"), 0.0f, 48.0f);
	Settings.Drips = TheSettingManager->GetSettingI(main, "Drips") != 0;
	Settings.DeathPool = TheSettingManager->GetSettingI(main, "DeathPool") != 0;
	Settings.Color[0] = std::clamp(TheSettingManager->GetSettingF(main, "ColorR"), 0.0f, 1.0f);
	Settings.Color[1] = std::clamp(TheSettingManager->GetSettingF(main, "ColorG"), 0.0f, 1.0f);
	Settings.Color[2] = std::clamp(TheSettingManager->GetSettingF(main, "ColorB"), 0.0f, 1.0f);
	Settings.ForceSplat = TheSettingManager->GetSettingI(main, "ForceSplat") != 0;
}

float BloodStainsEffect::Strength() {
	return (Enabled && Effect && valid && !TheSettingManager->Original() && TheShaderManager->GameState.isExterior) ? Settings.Strength : 0.0f;
}

float BloodStainsEffect::Random(float from, float to) {
	seed = seed * 1664525u + 1013904223u;
	return from + (to - from) * ((seed >> 8) & 0xFFFF) / 65535.0f;
}

void BloodStainsEffect::Stamp(float x, float y, float z, float radius) {
	if (pending.size() < 256) pending.push_back(D3DXVECTOR4(x, y, z, radius));
}

// A splat at the feet, its size by the share of health lost, and a fan of drops thrown to one side.
void BloodStainsEffect::Splat(float x, float y, float z, float size, float share) {
	share = std::clamp(share, 0.0f, 1.0f);
	const float radius = (9.0f + 28.0f * sqrtf(share)) * size;
	Stamp(x + Random(-8, 8), y + Random(-8, 8), z, radius);
	const float angle = Random(0.0f, 6.2832f);	// the hit's direction is not known
	const int drops = 4 + (int)(share * 8.0f);
	for (int i = 0; i < drops; i++) {
		const float a = angle + Random(-0.6f, 0.6f);
		const float d = radius + Random(4.0f, 30.0f + 80.0f * share) * size;
		Stamp(x + cosf(a) * d, y + sinf(a) * d, z, Random(4.5f, 8.0f) * size);
	}
}

void BloodStainsEffect::Watch(TESObjectREFR* ref, double now) {
	if (!ref->baseForm) return;
	const UInt8 type = ref->baseForm->formType;
	if (type != TESForm::FormType::kFormType_NPC && type != TESForm::FormType::kFormType_Creature) return;
	if (*(const UInt32*)((const UInt8*)ref->baseForm + 0x34) & NoBloodSprayFlag) return;
	if (!ref->GetNode()) return;

	Actor* actor = (Actor*)ref;
	const int health = (int)actor->GetActorValue(Actor::ActorVal::kActorVal_Health);
	const int full = (std::max)((int)actor->GetBaseActorValue(Actor::ActorVal::kActorVal_Health), 1);
	const bool dead = health <= 0 || actor->lifeState == 1 || actor->lifeState == 2;	// dying, dead
	const float x = ref->pos.x, y = ref->pos.y, z = ref->pos.z;
	const float size = std::clamp(ref->scale, 0.5f, 2.0f);

	auto found = tracks.find(ref->refID);
	if (found == tracks.end()) {	// first sight: nothing for wounds or deaths that happened before
		tracks[ref->refID] = { x, y, health, 0.0f, dead, -1.0, 0.0f, 0.0f, 0.0f, size, 0.0 };
		return;
	}
	Track& t = found->second;

	// corpses too: the game keeps taking health off a body that is hit (Actor::HitMe -> DoDamage has no dead check)
	if (health < t.health) t.hurt += (float)(t.health - health);
	else if (health > t.health) t.hurt = 0.0f;
	t.health = health;
	// small ticks (poison, radiation) add up first
	if (t.hurt >= (std::max)(2.0f, full * 0.03f) || (dead && !t.dead && t.hurt > 0.0f)) {
		// a body already lying there hides what lands at its feet: a wider splat reaches past it
		if (stamping) Splat(x, y, z, t.dead ? size * 1.7f : size, t.hurt / full);
		if (HandBloodShaders* hands = TheShaderManager->Shaders.HandBlood)
			if (ref != Player) hands->OnHit(x, y, z, size);
		t.hurt = 0.0f;
#ifdef NVR_DEV
		Logger::Log("BloodStains: %08X hurt%s, health %d of %d at %.0f %.0f", ref->refID, t.dead ? " (corpse)" : "", health, full, x, y);
#endif
	}
	if (!stamping) {	// no stains to draw: only the health is tracked
		t.dead = dead;
		t.poolStart = -1.0;
		t.x = x;
		t.y = y;
		return;
	}
	if (dead && !t.dead && Settings.DeathPool) {
		t.poolStart = now + 1.0;	// the body is still falling
		t.poolNext = t.poolStart;
	}
	if (dead && t.poolStart >= 0.0 && now >= t.poolNext) {
		const float age = (float)(now - t.poolStart);
		if (age < 0.3f) { t.px = x; t.py = y; t.pz = z; }	// where the body came to rest
		const float grow = (std::min)(age / 10.0f, 1.0f);
		const float radius = (10.0f + 34.0f * sqrtf(grow)) * t.size;
		Stamp(t.px, t.py, t.pz, radius);
		// two side lobes fixed per actor, so the pool is not a circle
		const float a = (ref->refID % 628) / 100.0f;
		Stamp(t.px + cosf(a) * radius * 0.7f, t.py + sinf(a) * radius * 0.7f, t.pz, radius * 0.65f);
		Stamp(t.px + cosf(a + 2.4f) * radius * 0.6f, t.py + sinf(a + 2.4f) * radius * 0.6f, t.pz, radius * 0.5f);
		t.poolNext = now + 0.5;
		if (age >= 10.0f) t.poolStart = -1.0;
	}
	t.dead = dead;

	const float dx = x - t.x, dy = y - t.y;
	if (Settings.Drips && !dead && health * 10 < full * 3) {
		const float moved = sqrtf(dx * dx + dy * dy);
		if (moved >= 45.0f * size) {
			if (moved < 400.0f) Stamp(x + Random(-10, 10), y + Random(-10, 10), z, Random(4.5f, 7.0f) * size);
			t.x = x;
			t.y = y;
		}
	}
	else {
		t.x = x;
		t.y = y;
	}
}

void BloodStainsEffect::ForgetActors() {
	tracks.clear();
}

void BloodStainsEffect::Walk(double now) {
	if (now - lastWalk < 0.1 || !Player || !Tes || TheSettingManager->Original()) return;
	const bool exterior = TheShaderManager->GameState.isExterior;
	if (exterior ? !Tes->gridCellArray : !Player->parentCell) return;
	lastWalk = now;
	stamping = Enabled && exterior;
	if (tracks.size() > 512) tracks.clear();
	const float px = Player->pos.x, py = Player->pos.y, reach = MapRange * 0.45f;
	auto watchCell = [&](TESObjectCELL* cell) {
		for (TList<TESObjectREFR>::Entry* entry = &cell->objectList.First; entry; entry = entry->next) {
			TESObjectREFR* ref = entry->item;
			if (!ref || ref == Player) continue;
			if (fabsf(ref->pos.x - px) > reach || fabsf(ref->pos.y - py) > reach) continue;
			Watch(ref, now);
		}
	};
	Watch(Player, now);
	if (!exterior) {
		watchCell(Player->parentCell);
		return;
	}
	GridCellArray* cells = Tes->gridCellArray;
	const UInt32 count = cells->size * cells->size;
	for (UInt32 i = 0; i < count; i++) {
		TESObjectCELL* cell = cells->GetCell(i);
		if (cell && !cell->IsInterior()) watchCell(cell);
	}
}

void BloodStainsEffect::UpdateConstants() {
	const double now = TheFrameRateManager->Time;
	const bool newFrame = now != lastFrameTime;
	// was switched off for a while. Not a hitch: a first-time effect can stall a second, and clearing then loses the hit that caused it
	const bool gap = lastFrameTime >= 0.0 && now - lastFrameTime > 5.0;
	lastFrameTime = now;
#ifdef NVR_DEV
	static bool announced = false;
	if (!announced) { announced = true; Logger::Log("BloodStains: running"); }
#endif

	const bool exterior = TheShaderManager->GameState.isExterior;
	void* world = Tes ? (void*)Tes->worldSpace : nullptr;
	const float hours = TimeGlobals::Get()->GameDaysPassed->data * 24.0f;
	const float dHours = (newFrame && lastHours >= 0.0f) ? std::clamp(hours - lastHours, 0.0f, 1.0f) : 0.0f;
	lastHours = hours;

	const bool jumped = TimeJump.Check(1.0f);
	const float skipped = jumped ? TimeJump.forward : 0.0f;
	// a load (time going back), a new worldspace: start again. Interiors keep the map, it is only not read there.
	if ((jumped && skipped <= 0.0f) || (exterior && world != mapWorld)) {
		if (exterior) mapWorld = world;
		tracks.clear();
		pending.clear();
		clear = true;
		valid = false;
		pendingFade = pendingAge = 0.0f;
	}
	if (gap || jumped) {
		tracks.clear();
		pending.clear();
	}

	const bool raining = TheShaderManager->GameState.isRainy;
	const bool snowing = TheShaderManager->GameState.isSnow;
	const float passed = dHours + (std::min)(skipped, 240.0f);
	if (valid && passed > 0.0f) {
		float fade = passed / Settings.LifetimeHours * (raining ? Settings.RainWash : 1.0f);
		if (snowing && Settings.SnowBury > 0.0f) fade += passed / Settings.SnowBury;
		pendingFade = (std::min)(pendingFade + fade, 1.0f);
		pendingAge = (std::min)(pendingAge + passed / 3.0f, 1.0f);	// dried after about three game hours
	}

	if (newFrame && exterior && Player && Tes && Tes->gridCellArray && !TheSettingManager->Original()) {
		if (Settings.ForceSplat) {
			Settings.ForceSplat = false;
			TheSettingManager->SetSettingF("Shaders.BloodStains.Main", "ForceSplat", 0.0f);	// one-shot
			const float x = Player->pos.x + sinf(Player->rot.z) * 220.0f, y = Player->pos.y + cosf(Player->rot.z) * 220.0f, z = Player->pos.z;
			Stamp(x, y, z, 45.0f);
			Stamp(x + 30.0f, y + 12.0f, z, 28.0f);
			Splat(x - 90.0f, y, z, 1.0f, 0.4f);
			Splat(x + 40.0f, y + 90.0f, z, 1.0f, 0.15f);
			for (int i = 0; i < 12; i++) Stamp(x + 60.0f + 28.0f * i, y - 30.0f + Random(-8, 8), z, 5.5f);
			Logger::Log("BloodStains: test splat at %.0f %.0f %.0f", x, y, z);
		}
		Walk(now);
	}

	Constants.Params = D3DXVECTOR4(Strength(), 1.0f / MapRange, raining ? 1.0f : 0.0f, 0.0f);
	Constants.Color = D3DXVECTOR4(Settings.Color[0], Settings.Color[1], Settings.Color[2], 0.0f);
}

bool BloodStainsEffect::ShouldRender() {
	return Surface[0] && Surface[1] && TheShaderManager->GameState.isExterior && !TheSettingManager->Original()
		&& (!pending.empty() || (valid && (pendingFade >= 0.01f || pendingAge >= 0.03f)));
}

void BloodStainsEffect::UpdateMap(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget) {
	if (!Enabled || !Effect || !ShouldRender()) return;
	GpuScope gpu(Device, "BloodStains.Map");
	const int stamps = (int)(std::min)(pending.size(), (size_t)Batch);
	for (int i = 0; i < Batch; i++) Constants.Stamps[i] = i < stamps ? pending[i] : D3DXVECTOR4(0.0f, 0.0f, 0.0f, 1.0f);
	Constants.Update = D3DXVECTOR4(pendingFade, pendingAge, (float)stamps, clear ? 1.0f : 0.0f);
	Constants.Params.y = 1.0f / MapRange;
	ReadTexture = Texture[read];
	TheShaderManager->RenderEffectToRT(Surface[1 - read], this, false, 0);
	read = 1 - read;
	ReadTexture = Texture[read];
	Device->SetRenderTarget(0, RenderTarget);
	pending.erase(pending.begin(), pending.begin() + stamps);	// the rest go in the next frame
	pendingFade = pendingAge = 0.0f;
	clear = false;
	valid = true;
}
