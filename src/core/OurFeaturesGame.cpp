#include "OurFeatures.h"

// Engine side of the feature registry (the table itself is std only, OurFeatures.cpp).
namespace OurFeatures {

bool Active(Id id) {
	if (TheSettingManager->Original()) return false;	// Compat.OriginalBehaviour: stock NVR, whatever the keys say
	const Feature& f = Get(id);
	const bool on = TheSettingManager->GetSettingI(f.keys[0].section, f.keys[0].key) != 0;
	return f.invert ? !on : on;
}

}
