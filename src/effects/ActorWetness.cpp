#include <algorithm>
#include <cmath>

#include "ActorWetness.h"

static const float WalkInterval = 0.25f;
static const float RiseTime = 20.0f;	// seconds of rain from dry to fully wet
static const float Reach = 6000.0f;		// actors farther than this are not followed
static const UINT ObjectRegister = 220, SkinRegister = 31;

bool ActorWetnessShaders::CompiledIn() {
	static int compiled = -1;
	if (compiled < 0) {
		compiled = (!TheSettingManager->Original() && TheSettingManager->GetSettingI("Shaders.ActorWetness.Status", "Enabled") != 0) ? 1 : 0;
		if (compiled) {
			Logger::Log("[ActorWetness] on: define added to the object and skin shaders");
			if (!TheSettingManager->GetMenuShaderEnabled("PBR")) Logger::Log("[ActorWetness] PBR shaders are off: clothes and armour will not get wet");
			if (!TheSettingManager->GetMenuShaderEnabled("Skin")) Logger::Log("[ActorWetness] the Skin shader is off: faces and bare skin drawn by the game's skin shaders will not get wet");
		}
	}
	return compiled == 1;
}

void ActorWetnessShaders::UpdateSettings() {
	const char* main = "Shaders.ActorWetness.Main";
	Settings.Amount = std::clamp(TheSettingManager->GetSettingF(main, "Amount"), 0.0f, 1.0f);
	Settings.DryTime = std::clamp(TheSettingManager->GetSettingF(main, "DryTime"), 1.0f, 3600.0f);
	Settings.Darkening = std::clamp(TheSettingManager->GetSettingF(main, "Darkening"), 0.0f, 2.0f);
	Settings.Droplets = TheSettingManager->GetSettingI(main, "Droplets") != 0;
	Settings.DropletSize = std::clamp(TheSettingManager->GetSettingF(main, "DropletSize"), 0.002f, 0.2f);

	// the same darkening and roughness as wet ground (WetWorld), so people and ground agree
	const float darkening = std::clamp(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetDarkening"), 0.0f, 1.0f);
	const float roughness = std::clamp(TheSettingManager->GetSettingF("Shaders.WetWorld.Main", "WetRoughness"), 0.2f, 1.0f);
	look[1] = std::clamp(darkening * Settings.Darkening, 0.0f, 0.9f);
	look[2] = Settings.Droplets ? 1.0f / Settings.DropletSize : 0.0f;
	look[3] = roughness;
	sentValid = false;
}

void ActorWetnessShaders::Watch(TESObjectREFR* ref, float dt) {
	if (!ref->baseForm) return;
	const UInt8 type = ref->baseForm->formType;
	if (type != TESForm::FormType::kFormType_NPC && type != TESForm::FormType::kFormType_Creature) return;
	NiNode* node = ref->GetNode();
	if (!node) return;

	ActorState& state = actors.try_emplace(ref->refID, ActorState{ 0.0f, walk }).first->second;
	state.walk = walk;

	TESObjectCELL* cell = ref->parentCell;
	const bool exterior = cell && !cell->IsInterior();
	if (exterior && cell->GetWaterHeight() - ref->pos.z > 35.0f * ref->scale) state.wet = 0.0f;	// knee deep and more: no sheen under water
	else if (exterior && TheShaderManager->GameState.isRainy) state.wet += dt / RiseTime;
	else state.wet -= dt / Settings.DryTime;
	state.wet = std::clamp(state.wet, 0.0f, 1.0f);

	if (state.wet > 0.01f) {
		const float value = state.wet * Settings.Amount;
		roots[node] = value;
		if (ref == Player && Player->firstPersonNiNode) roots[Player->firstPersonNiNode] = value;
	}
}

void ActorWetnessShaders::Walk(float dt) {
	walk++;
	roots.clear();
	if (!Player || !Tes) return;
	const float px = Player->pos.x, py = Player->pos.y;
	auto watchCell = [&](TESObjectCELL* cell) {
		for (TList<TESObjectREFR>::Entry* entry = &cell->objectList.First; entry; entry = entry->next) {
			TESObjectREFR* ref = entry->item;
			if (!ref || ref == Player) continue;
			if (fabsf(ref->pos.x - px) > Reach || fabsf(ref->pos.y - py) > Reach) continue;
			Watch(ref, dt);
		}
	};
	Watch(Player, dt);
	if (!TheShaderManager->GameState.isExterior) {
		if (Player->parentCell) watchCell(Player->parentCell);
	}
	else if (GridCellArray* cells = Tes->gridCellArray) {
		const UInt32 count = cells->size * cells->size;
		for (UInt32 i = 0; i < count; i++) {
			TESObjectCELL* cell = cells->GetCell(i);
			if (cell && !cell->IsInterior()) watchCell(cell);
		}
	}
	for (auto it = actors.begin(); it != actors.end(); ) {	// not seen this walk: gone
		if (it->second.walk != walk) it = actors.erase(it);
		else ++it;
	}
#ifdef NVR_DEV
	static float since = 0.0f;
	since += dt;
	if (since >= 5.0f && !roots.empty()) {
		since = 0.0f;
		Logger::Log("[ActorWetness] %i actors followed, %i wet nodes, player %.2f, raining %i", (int)actors.size(), (int)roots.size(),
			actors.count(Player->refID) ? actors[Player->refID].wet : 0.0f, TheShaderManager->GameState.isRainy ? 1 : 0);
	}
#endif
}

void ActorWetnessShaders::UpdateConstants() {
	if (!CompiledIn() || !Player) return;
	const double now = TheFrameRateManager->Time;
	if (now == lastFrameTime) return;
	lastFrameTime = now;
	sentValid = false;	// a new frame: write c220 again

	if (!Enabled || TheSettingManager->Original() || !TheSettingManager->SettingsMain.Main.RenderEffects) {
		roots.clear();
		return;
	}
	// the game clock stands still in menus: nothing gets wet or dries there
	const float hour = TimeGlobals::Get()->GameHour->data;
	const bool running = hour != lastHour || TimeGlobals::Get()->TimeScale->data == 0.0f;
	lastHour = hour;
	if (timeJump.Check(1.0f)) { actors.clear(); roots.clear(); }	// a load, a wait or a sleep: dry
	if (running) sinceWalk += std::clamp((float)TheFrameRateManager->ElapsedTime, 0.0f, 0.25f);
	if (sinceWalk >= WalkInterval) {
		Walk(sinceWalk);
		sinceWalk = 0.0f;
	}
}

float ActorWetnessShaders::WetnessOf(const NiAVObject* object) const {
	for (int depth = 0; object && depth < 32; depth++, object = object->m_parent) {
		auto found = roots.find(object);
		if (found != roots.end()) return found->second;
	}
	return 0.0f;
}

void ActorWetnessShaders::ForObject(IDirect3DDevice9* Device, NiGeometry* Geometry) {
	if (!CompiledIn()) return;
	// switched off at runtime: UpdateConstants no longer runs, so the old list is ignored
	const float wet = (!Enabled || roots.empty() || !TheSettingManager->SettingsMain.Main.RenderEffects) ? 0.0f : WetnessOf(Geometry);
	const float value[4] = { wet, look[1], look[2], look[3] };
	if (skinBound) Device->SetPixelShaderConstantF(SkinRegister, value, 1);
	if (sentValid && !memcmp(value, sent, sizeof(value))) return;
	memcpy(sent, value, sizeof(value));
	sentValid = true;
	Device->SetPixelShaderConstantF(ObjectRegister, value, 1);
}

void ActorWetnessShaders::OnBind(IDirect3DDevice9* Device, const char* PixelShader, NiGeometry* Geometry) {
	if (!CompiledIn()) return;
	// c31 is only ours while one of NVGX's skin shaders is bound
	SkinShaders* skin = TheShaderManager->Shaders.Skin;
	skinBound = skin && skin->Enabled && PixelShader && !strncmp(PixelShader, "SKIN", 4);
	sentValid = false;
	ForObject(Device, Geometry);
}
