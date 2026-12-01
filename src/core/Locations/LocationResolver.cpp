#include "LocationResolver.h"

namespace Locations {

static std::vector<std::string> SplitComma(const std::string& s) {
	std::vector<std::string> out;
	if (s.empty()) return out;
	size_t pos = 0;
	while (true) {
		size_t f = s.find(',', pos);
		if (f == std::string::npos) { out.push_back(s.substr(pos)); break; }
		out.push_back(s.substr(pos, f - pos));
		pos = f + 1;
	}
	return out;
}

// "A name added again moves to the end."
static void AppendReplace(std::vector<std::string>& stack, const std::string& name) {
	std::string l = Lower(name);
	for (size_t i = 0; i < stack.size(); i++) {
		if (Lower(stack[i]) == l) { stack.erase(stack.begin() + i); break; }
	}
	stack.push_back(name);
}

Resolution Resolve(const LocationConfig& cfg, Feature feature, const std::string& target, bool interior) {
	return Resolve(cfg, feature, target, interior, std::vector<std::string>());
}

/*
* Weather layer presets for a weather editor ID, later wins: presets given by KEYWORDS keywords (aliases first, then
* preset-name keywords, like the location stack), then Weather_<id> itself (the most specific one).
*/
std::vector<std::string> WeatherPresetNames(const LocationConfig& cfg, Feature feature, const std::string& weatherId, const std::string& worldspace) {
	std::vector<std::string> out;
	if (weatherId.empty()) return out;
	const FeatureConfig& fc = cfg.Features[feature];
	auto add = [&](const std::string& lowerName) {
		auto it = fc.Presets.find(lowerName);
		if (it != fc.Presets.end()) AppendReplace(out, it->second.name);
	};
	for (auto& a : cfg.Aliases) {
		if (!cfg.HasKeyword(weatherId, Lower(a.name))) continue;
		for (auto& t : a.targets) add(Lower(t));
	}
	for (auto& kw : fc.KeywordOrder) if (cfg.HasKeyword(weatherId, kw)) add(kw);
	add(Lower("Weather_" + weatherId));
	if (!worldspace.empty()) add(Lower("Weather_" + weatherId + "@" + worldspace));	// this weather in this worldspace only
	return out;
}

std::vector<std::string> WeatherCandidates(const LocationConfig& cfg, Feature feature, const std::string& weatherId, const std::string& worldspace) {
	std::vector<std::string> out;
	if (weatherId.empty()) return out;
	const std::string own = Lower("Weather_" + weatherId), ownWs = Lower("Weather_" + weatherId + "@" + worldspace);
	for (auto& n : WeatherPresetNames(cfg, feature, weatherId, worldspace)) if (Lower(n) != own && Lower(n) != ownWs) out.push_back(n);
	out.push_back("Weather_" + weatherId);
	if (!worldspace.empty()) out.push_back("Weather_" + weatherId + "@" + worldspace);
	return out;
}

std::vector<std::string> SlotPresetNames(const LocationConfig& cfg, Feature feature, const std::string& weatherId, const std::string& worldspace, const std::string& slot) {
	std::vector<std::string> out;
	if (slot.empty() || weatherId.empty()) return out;
	const FeatureConfig& fc = cfg.Features[feature];
	// Weather_<id>_<slot> counts even when Weather_<id> itself has no file; the worldspace one stays last (most specific).
	for (auto& n : WeatherCandidates(cfg, feature, weatherId, worldspace)) {
		auto it = fc.Presets.find(Lower(n + "_" + slot));
		if (it != fc.Presets.end()) AppendReplace(out, it->second.name);
	}
	return out;
}

Resolution Resolve(const LocationConfig& cfg, Feature feature, const std::string& target, bool interior, const std::vector<std::string>& extra) {
	Resolution r;
	r.feature = feature;
	r.target = target;
	r.interior = interior;
	const FeatureConfig& fc = cfg.Features[feature];

	if (!fc.Active()) { r.reason = "feature off"; return r; }
	if (target.empty()) { r.reason = "target has no editor ID"; return r; }

	// Default preset: NVR and GameSettings pick Interior/Exterior, Lighting and Fog use DefaultPreset.
	const std::string* def = nullptr;
	if (feature == FeatureNVR || feature == FeatureGameSettings) def = fc.Ini.Get("Main", interior ? "Interior" : "Exterior");
	else def = fc.Ini.Get("Main", "DefaultPreset");
	// NVR without a default preset (no NVR.ini, or no Exterior/Interior line): an empty base, so the other presets of the stack
	// (keywords, overrides, weather) still apply as extra keys. The other features need their default preset, as in Cartographer.
	const Preset* defPreset = nullptr;
	if (!def || def->empty()) {
		if (feature != FeatureNVR) { r.reason = "no default preset set"; return r; }
	}
	else {
		auto defIt = fc.Presets.find(Lower(*def));
		if (defIt == fc.Presets.end()) { r.reason = "default preset '" + *def + "' does not exist"; return r; }
		defPreset = &defIt->second;
		r.defaultPreset = defPreset->name;
	}

	// CRTBuildPresets: default, alias presets, keyword presets, overrides.
	std::vector<std::string> stack;
	if (defPreset) stack.push_back(defPreset->name);

	for (auto& a : cfg.Aliases) {
		if (!cfg.HasKeyword(target, Lower(a.name))) continue;
		r.keywords.push_back(a.name);
		for (auto& t : a.targets) {
			auto it = fc.Presets.find(Lower(t));
			if (it != fc.Presets.end()) AppendReplace(stack, it->second.name);
		}
	}
	for (auto& kw : fc.KeywordOrder) {
		if (!cfg.HasKeyword(target, kw)) continue;
		const Preset& p = fc.Presets.at(kw);
		r.keywords.push_back(p.name);
		AppendReplace(stack, p.name);
	}
	if (const std::string* ov = fc.Ini.Get("Overrides", target)) {
		for (auto& t : SplitComma(*ov)) {
			auto it = fc.Presets.find(Lower(t));
			if (it != fc.Presets.end()) AppendReplace(stack, it->second.name);
		}
	}
	// Weather layer (and later layers): after the location stack, so they win.
	for (auto& t : extra) {
		auto it = fc.Presets.find(Lower(t));
		if (it == fc.Presets.end()) continue;
		AppendReplace(stack, it->second.name);
		r.extraStack.push_back(it->second.name);
	}
	// Companion presets: "<Name>+<Anything>" follows <Name> wherever it is (also companions of companions).
	{
		std::vector<std::string> expanded;
		std::unordered_set<std::string> seen;
		std::function<void(const std::string&)> add = [&](const std::string& n) {
			if (!seen.insert(Lower(n)).second) return;
			expanded.push_back(n);
			auto it = fc.Companions.find(Lower(n));
			if (it != fc.Companions.end()) for (auto& c : it->second) add(c);
		};
		for (auto& n : stack) add(n);
		stack = expanded;
	}
	r.stack = stack;

	// Values: keys of the default preset (Cartographer's rule); the first non-empty value searching from the end wins.
	std::vector<const Preset*> presets;
	for (auto& n : stack) presets.push_back(&fc.Presets.at(Lower(n)));
	std::unordered_set<std::string> seenSections;
	if (defPreset) for (auto& sec : defPreset->ini.sections) {
		std::string sl = Lower(sec.name);
		if (!seenSections.insert(sl).second) continue;
		std::unordered_set<std::string> seenKeys;
		for (auto& e : sec.entries) {
			std::string kl = Lower(e.key);
			if (!seenKeys.insert(kl).second) continue;

			ResolvedValue v;
			v.section = sec.name;
			v.key = e.key;
			v.value = e.value;
			v.source = defPreset->name;
			for (size_t i = presets.size(); i-- > 0;) {
				const std::string* o = presets[i]->ini.Get(sec.name, e.key);
				if (o && !o->empty()) { v.value = *o; v.source = presets[i]->name; break; }
			}
			r.values.push_back(v);
		}
	}
	// Extra keys: set by a non-default preset of the stack but not listed in the default preset (e.g. a LUT preset).
	// The last preset that sets one wins. The caller restores the user's own value once no preset sets it.
	// NVR only: the other features have no "own value" to go back to.
	if (feature == FeatureNVR) {
		std::unordered_set<std::string> known;
		for (auto& v : r.values) known.insert(Lower(v.section + ":" + v.key));
		for (size_t i = presets.size(); i-- > 0;) {
			if (presets[i] == defPreset) continue;
			for (auto& sec : presets[i]->ini.sections) {
				for (auto& e : sec.entries) {
					if (e.value.empty()) continue;
					if (!known.insert(Lower(sec.name + ":" + e.key)).second) continue;
					ResolvedValue v;
					v.section = sec.name;
					v.key = e.key;
					v.value = e.value;
					v.source = presets[i]->name;
					v.extra = true;
					r.values.push_back(v);
				}
			}
		}
	}
	r.valid = true;
	return r;
}

}
