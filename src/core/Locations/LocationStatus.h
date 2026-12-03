#pragma once
// What the Locations feature resolved for the current location. Engine-free: shared with the menu preview.

#include "LocationResolver.h"

// Read by the menu's Locations tab (later build). Only valid on the main thread.
struct LocationStatus {
	bool Enabled = false;				// Locations is running
	bool CartographerEsp = false;		// Cartographer.esp is loaded, so Locations stays off
	std::string Warning;				// text to show the user, empty if none
	std::string Target;					// editor ID of the cell (interior) or worldspace (exterior) the presets were chosen for
	bool Interior = false;
	std::vector<std::string> Keywords;	// keywords of the target that matched a preset or alias, all features together
	Locations::Resolution Features[Locations::FeatureCount];	// per feature: preset stack and, for each key, the preset the value came from
	bool Applied[Locations::FeatureCount] = {};					// the feature wrote something for the current target
	std::string LightingNote;			// why interior lighting is not applied (excluded cell, behave as exterior...), empty if applied
	unsigned ConfigLoadMs = 0;

	// Weather layer (WeatherPresets.Enabled): the weather the NVR presets were resolved for.
	bool WeatherLayerOn = false;			// layer enabled and the target is an exterior
	std::string Weather;				// editor ID of the sky's current weather, empty if none / layer off
	std::string WeatherPlugin;			// file that created the weather ("?" if unknown)
	std::vector<std::string> WeatherPresets;	// weather presets added to the NVR stack, empty = none for this weather
	bool WeatherBlending = false;		// a weather blend is running
	bool WeatherFollowsGame = false;	// the blend follows the sky's transition (else BlendSeconds)
	float WeatherBlendT = 1.0f;			// blend progress 0..1

	// Time slots (WeatherPresets.TimeSlots): NVR floats follow the time of day between two slot presets.
	bool TimeSlotsOn = false;			// the slot track drives the NVR values now
	std::vector<std::string> SlotNames;	// slots in use, in hour order (Dawn, Day, ...)
	std::vector<float> SlotStarts;		// their start hours
	std::string SlotA, SlotB;			// the time is between the centers of these two slots
	float TimeT = 0.0f;					// 0 = center of SlotA, 1 = center of SlotB
	std::vector<std::string> SlotPresetsA, SlotPresetsB;	// slot presets found for them (empty = the weather presets only)
	std::vector<std::string> LocationSlotPresetsA, LocationSlotPresetsB;	// location slot presets (<preset>_<slot>) found for them
	std::string LocationTopPreset;		// the preset a location slot preset is named after ("" = none here)
	std::string Preview;				// slot shown while the menu is open ("Plain" = weather presets only), empty = none
};
