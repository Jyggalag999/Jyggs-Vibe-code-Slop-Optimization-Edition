#pragma once
/*
* Where the menu's Save puts an edit, and what the settings toml keeps. No engine dependencies (tested offline).
*
*   Shaders.* key a preset of the stack on screen sets      -> that preset's INI (the one the value comes from)
*   Shaders.* key no preset sets                            -> the location's most specific preset
*   anything else, or no preset applies here                -> the settings toml
* The toml never receives a value a preset supplied: those keys keep what the file on disk has.
*/
#include "LocationResolver.h"

#include <cctype>
#include <string>
#include <vector>

namespace Locations {

inline bool SameText(const std::string& a, const std::string& b) {
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
	return true;
}

// The preset name an edit of section/key is saved to; "" = the settings toml.
inline std::string SaveTargetFor(const Resolution& stack, const std::string& topPreset, const std::string& section, const std::string& key) {
	if (!stack.valid || section.size() < 8 || !SameText(section.substr(0, 8), "Shaders.")) return std::string();
	for (const ResolvedValue& v : stack.values)
		if (SameText(v.section, section) && SameText(v.key, key)) return v.source;
	return topPreset;
}

// The table "_Shaders.Bloom.Main" of a parsed toml, or null.
template <class Value> Value* TomlTable(Value& root, const std::string& path) {
	Value* at = &root;
	for (size_t start = 0; start <= path.size();) {
		size_t dot = path.find('.', start);
		if (dot == std::string::npos) dot = path.size();
		const std::string part = path.substr(start, dot - start);
		if (!at->is_table() || !at->contains(part)) return nullptr;
		at = &at->at(part);
		start = dot + 1;
	}
	return at->is_table() ? at : nullptr;
}

// Puts one key of `out` back to what `disk` has; removes it when disk has none (the default then applies).
// section is the menu's name ("Shaders.Bloom.Main"); toml tables carry a leading underscore.
template <class Value> void KeepDiskValue(Value& out, Value& disk, const std::string& section, const std::string& key) {
	Value* to = TomlTable(out, "_" + section);
	if (!to || !to->contains(key)) return;
	Value* from = TomlTable(disk, "_" + section);
	if (from && from->contains(key)) to->at(key) = from->at(key);
	else to->as_table().erase(key);
}

}
