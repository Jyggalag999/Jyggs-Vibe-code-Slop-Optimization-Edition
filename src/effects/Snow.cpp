#include "Snow.h"

void SnowEffect::UpdateConstants() {
	// A game-time jump (a load, a wait, fast travel): no fade, the snowfall is where it would be by now (it fades in over 0.5 h).
	// Snowing: full (a load gives no way to know how long it has snowed: tier B's co-save could keep it); not snowing: gone.
	if (TimeJump.Check(1.0f)) {
		const bool snow = TheShaderManager->GameState.isSnow;
		if (snow && !Constants.SnowAnimator.switched)
			TheShaderManager->Effects.WetWorld->Constants.PuddlesAnimator.Start(0.3f, 0.f); // fade out any puddles if they exist
		const float now = Constants.SnowAnimator.GetValue();
		const float level = snow ? (TimeJump.forward > 0.0f ? (std::min)(1.0f, now + TimeJump.forward / 0.5f) : 1.0f) : 0.0f;
		Constants.SnowAnimator.switched = snow;
		Constants.SnowAnimator.Initialize(level);
		Constants.SnowAnimator.running = false;
		Logger::Log("Snow: game time jump (%s), snowfall set to %.2f (%s)", TimeJump.forward > 0.0f ? "forwards" : "backwards or first frame", level, snow ? "snowing" : "not snowing");
	}

	// Snow fall
	if (TheShaderManager->GameState.isSnow && Constants.SnowAnimator.switched == false) {
		// it just started snowing
		TheShaderManager->Effects.WetWorld->Constants.PuddlesAnimator.Start(0.3f, 0.f); // fade out any puddles if they exist
		Constants.SnowAnimator.switched = true;
		Constants.SnowAnimator.Initialize(0.f);
		Constants.SnowAnimator.Start(0.5f, 1.f);
	}
	else if (!TheShaderManager->GameState.isSnow && Constants.SnowAnimator.switched) {
		// it just stopped snowing
		Constants.SnowAnimator.switched = false;
		Constants.SnowAnimator.Start(0.2f, 0.f);
	}
	Constants.Data.x = Constants.SnowAnimator.GetValue();

	if (Constants.Data.x) TheShaderManager->orthoRequired = true; // mark ortho map calculation as necessary
}

void SnowEffect::UpdateSettings() {
	Constants.Data.z = TheSettingManager->GetSettingF("Shaders.Snow.Main", "Speed");
}

void SnowEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_SnowData", &Constants.Data);
}

bool SnowEffect::ShouldRender() {
	return Constants.Data.x > 0.0f &&
		TheShaderManager->GameState.isExterior &&
		!TheShaderManager->GameState.isUnderwater;
};