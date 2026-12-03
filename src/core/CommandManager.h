#pragma once

class CommandManager: public CommandManagerBase { // Never disposed
public:
	class PluginCommands {
	public:
		void IsThirdPerson(double* result);
		void GetVersion(double* result);
		void GetLocationName(double* result);
		void SetExtraEffectEnabled(double* result, const char* Name, bool Value);
		void SetCustomConstant(double* result, const char* Name, D3DXVECTOR4* Value);
		void GetWeatherName(double* result);
		void GetSetting(double* result, const char* Section, const char* Key);
		void SetSetting(double* result, const char* Section, const char* Key, float Value);
		void CameraTranslate(double* result, TESObjectREFR* Ref, NiPoint3* Value);
		void CameraRotate(double* result, TESObjectREFR* Ref, NiPoint3* Value);
		void CameraTranslateToPosition(double* result, NiPoint3* Value);
		void CameraRotateToPosition(double* result, NiPoint3* Value);
		void CameraLookAt(double* result, TESObjectREFR* Ref, NiPoint3* Value);
		void CameraLookAtPosition(double* result, NiPoint3* Value);
		void CameraReset(double* result);
		void ForceRain(double* result, int On);
	};

	static void			Initialize(const PluginInterface* Interface);
	// NVRForceRain / the menu's Force rain button: On = hold a rainy weather (the current climate's, else any loaded one), else release to the
	// climate. Message says what happened. Engine calls only (Sky::SetWeatherOverride / ResetWeather), no hook.
	static bool			ForceRain(bool On, std::string& Message);
	// The menu's Force snow button / the test runner's forcesnow: the same for a snow weather (type Snow or a snow precipitation
	// model, WeatherClass). No script command (no new opcode in NVR's range).
	static bool			ForceSnow(bool On, std::string& Message);

	PluginCommands		Commands;
};