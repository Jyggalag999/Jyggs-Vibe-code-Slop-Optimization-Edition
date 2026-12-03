#pragma once
/*
* Locations: preset resolver. Reproduces Cartographer's CRTBuildPresets and the swappers' value lookup.
* No engine dependencies.
*/

#include "LocationConfig.h"

namespace Locations {

struct ResolvedValue {
	std::string section;	// as written in the default preset
	std::string key;
	std::string value;		// final value, may be empty
	std::string source;		// preset the value came from
	bool extra = false;		// not in the default preset (set only by a preset in the stack; reverts when it leaves)
};

struct Resolution {
	Feature feature = FeatureNVR;
	bool valid = false;						// false: the feature does nothing for this target
	std::string reason;						// why not valid
	std::string target;						// editor ID the presets were chosen for
	bool interior = false;
	std::string defaultPreset;
	std::vector<std::string> keywords;		// aliases and preset names the target has
	std::vector<std::string> stack;			// preset names, in order; later wins
	std::vector<std::string> locationSlotPresets;	// <preset>_<slot> files of the location stack that were added (slot given)
	std::vector<std::string> extraStack;	// presets added after the location stack (weather layer), in order
	std::vector<ResolvedValue> values;
};

// target: editor ID of the cell (interior) or worldspace (exterior).
Resolution Resolve(const LocationConfig& cfg, Feature feature, const std::string& target, bool interior);
// extra: preset names added after the location stack (later wins); names with no preset file are skipped.
// slot: a time slot name ("Dawn"...): every preset of the location stack (default, alias, keyword, overrides) is followed by its
// own <name>_<slot> preset if that file exists, so it sits right above its preset and under the weather layer. "" = none.
Resolution Resolve(const LocationConfig& cfg, Feature feature, const std::string& target, bool interior, const std::vector<std::string>& extra, const std::string& slot = std::string());
// True when any preset of the location stack has a slot preset file (<name>_Dawn/_Day/_Midday/_Dusk/_Night/_LateNight).
bool HasLocationSlotPresets(const LocationConfig& cfg, Feature feature, const std::string& target, bool interior);
// The most specific preset of the location stack (last of default, alias, keyword, overrides; no weather, no slot): the one a
// location slot preset is named after ("<it>_<slot>"). Empty if the stack is empty.
std::string LocationTopPreset(const LocationConfig& cfg, Feature feature, const std::string& target, bool interior);

// Weather layer: preset names for a weather editor ID, in stack order (keyword presets, then "Weather_<id>"). Only names that exist
// as presets of the feature, original case. Empty if none (or no editor ID).
// worldspace: also Weather_<id>@<worldspace> (last, wins) if it exists.
std::vector<std::string> WeatherPresetNames(const LocationConfig& cfg, Feature feature, const std::string& weatherId, const std::string& worldspace = std::string());
// Every weather-layer name in stack order, whether a file exists or not: keyword presets, Weather_<id>, Weather_<id>@<ws>.
std::vector<std::string> WeatherCandidates(const LocationConfig& cfg, Feature feature, const std::string& weatherId, const std::string& worldspace);

// Time slot presets: <name>_<slot> for each WeatherCandidates name that has a file, same order. Empty slot = none.
std::vector<std::string> SlotPresetNames(const LocationConfig& cfg, Feature feature, const std::string& weatherId, const std::string& worldspace, const std::string& slot);

}
