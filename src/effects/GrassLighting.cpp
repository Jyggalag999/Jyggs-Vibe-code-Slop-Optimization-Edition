#include <algorithm>

#include "GrassLighting.h"

void GrassLightingShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_GrassLight", &Light);
}

void GrassLightingShaders::UpdateSettings() {
	const char* main = "Shaders.GrassLighting.Main";
	Light.x = std::clamp(TheSettingManager->GetSettingF(main, "Translucency"), 0.0f, 2.0f);
	Light.y = std::clamp(TheSettingManager->GetSettingF(main, "TransmissionBalance"), 0.0f, 1.0f);
	Light.z = std::clamp(TheSettingManager->GetSettingF(main, "CanopyOcclusion"), 0.0f, 1.0f);
	Light.w = 0.0f;
}
