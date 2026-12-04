#include "Skin.h"

void SkinShaders::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SkinData", &Constants.SkinData);
	TheShaderManager->RegisterConstant("TESR_SkinColor", &Constants.SkinColor);
	TheShaderManager->RegisterConstant("TESR_SkinTransmit", &Constants.SkinTransmit);
}

void SkinShaders::UpdateConstants() {}

void SkinShaders::UpdateSettings() {
	Constants.SkinData.x = TheSettingManager->GetSettingF("Shaders.Skin.Main", "Translucency");
	Constants.SkinData.y = TheSettingManager->GetSettingF("Shaders.Skin.Main", "SpecularStrength");
	Constants.SkinData.z = TheSettingManager->GetSettingF("Shaders.Skin.Main", "Roughness");
	Constants.SkinData.w = TheSettingManager->GetSettingF("Shaders.Skin.Main", "RimScalar");

	Constants.SkinColor.x = TheSettingManager->GetSettingF("Shaders.Skin.Main", "CoeffRed");
	Constants.SkinColor.y = TheSettingManager->GetSettingF("Shaders.Skin.Main", "CoeffGreen");
	Constants.SkinColor.z = TheSettingManager->GetSettingF("Shaders.Skin.Main", "CoeffBlue");

	// Colour of light that has passed through skin of this thickness: the six gaussian profile of Jimenez's
	// separable subsurface scattering (as in Community Shaders' SSSSTransmittance, ported), evaluated once here
	// because the thickness is one number for the whole character.
	const float d = 8.25f * (std::max)(TheSettingManager->GetSettingF("Shaders.Skin.Main", "MaterialThickness"), 0.0f);
	const float dd = -d * d;
	static const float profile[6][4] = {	// r, g, b, variance
		{ 0.233f, 0.455f, 0.649f, 0.0064f }, { 0.1f, 0.336f, 0.344f, 0.0484f }, { 0.118f, 0.198f, 0.0f, 0.187f },
		{ 0.113f, 0.007f, 0.007f, 0.567f }, { 0.358f, 0.004f, 0.0f, 1.99f }, { 0.078f, 0.0f, 0.0f, 7.41f } };
	float rgb[3] = {};
	for (const float* g : profile)
		for (int c = 0; c < 3; c++) rgb[c] += g[c] * expf(dd / g[3]);
	Constants.SkinTransmit = D3DXVECTOR4(rgb[0], rgb[1], rgb[2], 0.0f);
}