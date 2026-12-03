#include <algorithm>

#include "Water.h"

void WaterShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_WaterDeepColor", &Constants.deepColor);
	TheShaderManager->RegisterConstant("TESR_WaterShallowColor", &Constants.shallowColor);
	TheShaderManager->RegisterConstant("TESR_WaterLODColor", &Constants.LODColor);
	TheShaderManager->RegisterConstant("TESR_WaterIce", &Constants.Ice);
	TheShaderManager->RegisterConstant("TESR_WaterFog", &Constants.Fog);
	TheShaderManager->RegisterConstant("TESR_WaterCoefficients", &Constants.Default.waterCoefficients);
	TheShaderManager->RegisterConstant("TESR_WaveParams", &Constants.Default.waveParams);
	TheShaderManager->RegisterConstant("TESR_WaterVolume", &Constants.Default.waterVolume);
	TheShaderManager->RegisterConstant("TESR_WaterSettings", &Constants.Default.waterSettings);
	TheShaderManager->RegisterConstant("TESR_WaterShorelineParams", &Constants.Default.shorelineParams);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterCoefficients", &Constants.Placed.waterCoefficients);
	TheShaderManager->RegisterConstant("TESR_PlacedWaveParams", &Constants.Placed.waveParams);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterVolume", &Constants.Placed.waterVolume);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterSettings", &Constants.Placed.waterSettings);
	TheShaderManager->RegisterConstant("TESR_PlacedWaterShorelineParams", &Constants.Placed.shorelineParams);
}


// Icy water. The level is summed from the game hours between calls, so the second call in a frame (UpdateConstants runs
// twice) adds nothing and takes nothing away. A game time jump (a wait, fast travel, a load) is handled like the snow
// cover's: forwards, the skipped hours count at the current weather; backwards or the first frame, full ice if it snows.
void WaterShaders::UpdateIce(TESWaterForm* currentWater) {
	const bool snow = TheShaderManager->GameState.isSnow;
	const float hours = TimeGlobals::Get()->GameDaysPassed->data * 24.0f;
	const float before = IceTimeJump.last;
	float elapsed = 0.0f;

	const bool jumped = IceTimeJump.Check(1.0f);
	if (jumped) {
		if (IceTimeJump.forward > 0.0f) elapsed = IceTimeJump.forward;
		else iceLevel = snow ? 1.0f : 0.0f;
	}
	else if (before >= 0.0f) elapsed = (std::max)(hours - before, 0.0f);

	iceLevel += snow ? elapsed / Ice.FreezeHours : -elapsed / Ice.ThawHours;
	iceLevel = std::clamp(iceLevel, 0.0f, 1.0f);
	if (jumped && Ice.Enabled)
		Logger::Log("Icy water: game time jump (%s %.2f h), freeze set to %.2f (%s)", elapsed > 0.0f ? "forwards" : "backwards or first frame", elapsed, iceLevel, snow ? "snowing" : "not snowing");
#ifdef NVR_DEV
	static int lastTenth = -1;	// test help: a line at every tenth of the way
	const int tenth = (int)(iceLevel * 10.0f);
	if (Ice.Enabled && tenth != lastTenth) {
		lastTenth = tenth;
		Logger::Log("Icy water: freeze %.2f (%s)", iceLevel, snow ? "snowing" : "not snowing");
	}
#endif

	// only drawn outdoors, and never on blood or lava
	bool draw = Ice.Enabled && TheShaderManager->GameState.isExterior && !TheSettingManager->Original();
	if (currentWater) {
		const UInt32 type = currentWater->GetWaterType();
		if (type == TESWaterForm::WaterType::kWaterType_Blood || type == TESWaterForm::WaterType::kWaterType_Lava) draw = false;
	}
	Constants.Ice = D3DXVECTOR4(draw ? iceLevel : 0.0f, Ice.Strength, Ice.Dusting, 0.0f);
}

void WaterShaders::UpdateConstants() {

	TESWaterForm* currentWater = NULL;
	float height = Tes->GetWaterHeight(Player, WorldSceneGraph, &currentWater);

	// get water height based on player position
	Constants.Default.waterSettings.x = height;
	Constants.Default.waterSettings.z = TheShaderManager->GameState.isUnderwater;
	Constants.Placed.waterSettings.x = Constants.Default.waterSettings.x;
	Constants.Placed.waterSettings.z = Constants.Default.waterSettings.z;

	TESWorldSpace* worldSpace = Player->GetWorldSpace();
	if (worldSpace) {
		TESWaterForm* LODWater = worldSpace->waterFormLast;
		if (LODWater)
			Constants.LODColor = LODWater->GetShallowColor()->toD3DXVECTOR4();
	}

	if (currentWater) {
		Constants.deepColor = currentWater->GetDeepColor()->toD3DXVECTOR4();
		Constants.shallowColor = currentWater->GetShallowColor()->toD3DXVECTOR4();
		Constants.Fog.x = currentWater->properties.fogNearUW;
		Constants.Fog.y = currentWater->properties.fogFarUW;
		Constants.Fog.z = currentWater->properties.fogAmountUW;
		Constants.Fog.z = 1;
	}

	UpdateIce(currentWater);

	// caustics strength
	Constants.Default.waterVolume.x = Constants.Placed.waterVolume.x = causticsStrength * TheShaderManager->ShaderConst.sunGlare;
}

void WaterShaders::UpdateSettings() {
	//SettingsWaterStruct* sws = NULL;

	Ice.Enabled = TheSettingManager->GetSettingI("Shaders.Water.Ice", "Enabled") != 0;
	Ice.FreezeHours = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "FreezeHours"), 0.05f, 240.0f);
	Ice.ThawHours = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "ThawHours"), 0.05f, 240.0f);
	Ice.Strength = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "Strength"), 0.0f, 1.0f);
	Ice.Dusting = std::clamp(TheSettingManager->GetSettingF("Shaders.Water.Ice", "Dusting"), 0.0f, 1.0f);

	TESWaterForm* currentWater = Player->parentCell->GetWaterForm();
	const char* sectionName = "Shaders.Water.Default";
	if (!TheShaderManager->GameState.isExterior) sectionName = "Shaders.Water.Interiors";
	
	if (currentWater) {
		UInt32 WaterType = currentWater->GetWaterType();
		if (WaterType == TESWaterForm::WaterType::kWaterType_Blood)
			sectionName = "Shaders.Water.Blood";
		else if (WaterType == TESWaterForm::WaterType::kWaterType_Lava)
			sectionName = "Shaders.Water.Lava";

		// world space specific settings. TODO Reimplement with Toml
		//else if (!(sws = TheSettingManager->GetSettingsWater(currentCell->GetEditorName())) && currentWorldSpace)
		//	sws = TheSettingManager->GetSettingsWater(currentWorldSpace->GetEditorName());
	}

	Constants.Default.waterCoefficients.x = TheSettingManager->GetSettingF(sectionName, "inExtCoeff_R");
	Constants.Default.waterCoefficients.y = TheSettingManager->GetSettingF(sectionName, "inExtCoeff_G");
	Constants.Default.waterCoefficients.z = TheSettingManager->GetSettingF(sectionName, "inExtCoeff_B");
	Constants.Default.waterCoefficients.w = TheSettingManager->GetSettingF(sectionName, "inScattCoeff");
	causticsStrength = TheSettingManager->GetSettingF(sectionName, "causticsStrength"); // later modified by current sunglare
	Constants.Default.waveParams.x = TheSettingManager->GetSettingF(sectionName, "choppiness");
	Constants.Default.waveParams.y = TheSettingManager->GetSettingF(sectionName, "waveWidth");
	Constants.Default.waveParams.z = TheSettingManager->GetSettingF(sectionName, "waveSpeed");
	Constants.Default.waveParams.w = TheSettingManager->GetSettingF(sectionName, "reflectivity");
	Constants.Default.waterSettings.y = TheSettingManager->GetSettingF(sectionName, "depthDarkness");
	Constants.Default.waterVolume.y = TheSettingManager->GetSettingF(sectionName, "shoreFactor");
	Constants.Default.waterVolume.z = TheSettingManager->GetSettingF(sectionName, "turbidity");
	Constants.Default.waterVolume.w = TheSettingManager->GetSettingF(sectionName, "causticsStrengthS");
	Constants.Default.shorelineParams.x = TheSettingManager->GetSettingF(sectionName, "shoreMovement");
	Constants.Default.waterSettings.w = TheSettingManager->GetSettingF(sectionName, "refractionPower");


	Constants.Placed.waveParams.x = TheSettingManager->GetSettingF("Shaders.Water.Placed", "choppiness");
	Constants.Placed.waveParams.y = TheSettingManager->GetSettingF("Shaders.Water.Placed", "waveWidth");
	Constants.Placed.waveParams.z = TheSettingManager->GetSettingF("Shaders.Water.Placed", "waveSpeed");
	Constants.Placed.waveParams.w = TheSettingManager->GetSettingF("Shaders.Water.Placed", "reflectivity");
	Constants.Placed.waterSettings.y = TheSettingManager->GetSettingF("Shaders.Water.Placed", "depthDarkness");
	Constants.Placed.waterVolume.y = TheSettingManager->GetSettingF("Shaders.Water.Placed", "shoreFactor");
	Constants.Placed.waterVolume.z = TheSettingManager->GetSettingF("Shaders.Water.Placed", "turbidity");
	Constants.Placed.waterVolume.w = TheSettingManager->GetSettingF("Shaders.Water.Placed", "causticsStrengthS");
	Constants.Placed.shorelineParams.x = TheSettingManager->GetSettingF("Shaders.Water.Placed", "shoreMovement");
	Constants.Placed.waterSettings.w = TheSettingManager->GetSettingF("Shaders.Water.Placed", "refractionPower");
}