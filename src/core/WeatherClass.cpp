#include "WeatherClass.h"
#include "OurFeatures.h"

namespace WeatherClass {

bool PrecipitationModel(TESWeather* weather, char* out, size_t size) {
	out[0] = 0;
	if (!weather) return false;
	__try {
		const char* path = weather->model.nifPath.m_data;
		if (!path) return false;
		size_t n = 0;
		for (; n + 1 < size && path[n]; n++) out[n] = (char)tolower((unsigned char)path[n]);
		out[n] = 0;
		return n > 0;
	}
	__except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
}

int RainReason(TESWeather* weather) {
	if (!weather) return 0;
	const UInt8 type = weather->GetWeatherType();
	if (type == TESWeather::WeatherType::kType_Snow) return 0;
	if (type == TESWeather::WeatherType::kType_Rainy) return 1;
	char model[260];
	if (PrecipitationModel(weather, model, sizeof(model)) && (strstr(model, "rain") || strstr(model, "storm") || strstr(model, "precip"))) return 2;
	// 255 is the editor default for "no lightning" (every ordinary weather carries it), so only 1..254 counts
	if (weather->lightningFrequency > 0 && weather->lightningFrequency < 255) return 3;
	return 0;
}

const char* RainReasonName(int reason) {
	static const char* names[4] = { "dry", "weather type Rainy", "rain precipitation model", "lightning frequency 1-254" };
	return names[reason & 3];
}

int SnowReason(TESWeather* weather) {
	if (!weather) return 0;
	if (weather->GetWeatherType() == TESWeather::WeatherType::kType_Snow) return 1;
	char model[260];
	if (PrecipitationModel(weather, model, sizeof(model)) && (strstr(model, "snow") || strstr(model, "blizzard"))) return 2;
	return 0;
}

const char* SnowReasonName(int reason) {
	static const char* names[3] = { "no snow", "weather type Snow", "snow precipitation model" };
	return names[reason < 0 || reason > 2 ? 0 : reason];
}

bool DetectionOn() {
	return OurFeatures::Active(OurFeatures::SnowDetection);
}

bool IsSnow(TESWeather* weather) {
	if (!weather) return false;
	if (!DetectionOn()) return weather->GetWeatherType() == TESWeather::WeatherType::kType_Snow;	// stock rule
	return SnowReason(weather) != 0;
}

bool IsRainyType(TESWeather* weather) {
	if (!weather || weather->GetWeatherType() != TESWeather::WeatherType::kType_Rainy) return false;
	return !(DetectionOn() && SnowReason(weather));	// a snow model wins over the Rainy type
}

}
