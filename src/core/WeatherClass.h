#pragma once
/*
* What a weather really does (rain / snow), shared by the game state, the clouds, the tests and the force commands.
* The weather type alone is a poor guide: weather mods tag snowy weathers Cloudy or Rainy and give them a snow particle
* model, and CloudyWeather2 is typed Cloudy and rains.
*
* Snow detection (OurFeatures SnowDetection, key OurFeatures.Main.Toggles SnowDetection, on by default): a weather snows
* when its type is Snow or its precipitation model path holds "snow" / "blizzard". A snow model wins over the Rainy type,
* and a rain model on a Snow-typed weather stays snow. Off, or Compat.OriginalBehaviour on: the stock rule (type only).
* No hook, patch or engine write: reads TESWeather fields only.
*/

namespace WeatherClass {

	// The weather's precipitation model path (its rain / snow particle nif), lower case; false and "" when it has none or it cannot be read.
	bool			PrecipitationModel(TESWeather* weather, char* out, size_t size);

	// Why a weather counts as rainy: 0 not rainy, 1 its type is Rainy, 2 it has a rain / storm precipitation model, 3 it has lightning
	// (lightningFrequency 1..254). Snow-typed weathers are never rainy (a snow model does not count here: see SnowReason).
	int				RainReason(TESWeather* weather);
	const char*		RainReasonName(int reason);

	// Why a weather counts as snow: 0 no, 1 its type is Snow, 2 a snow precipitation model ("snow" / "blizzard" in the path).
	int				SnowReason(TESWeather* weather);
	const char*		SnowReasonName(int reason);

	// Snow detection on (the feature key, not Compat.OriginalBehaviour). Engine side, reads the settings.
	bool			DetectionOn();

	// The game state's verdict with the current rules: snow (by type, or by model while detection is on) and rain (type Rainy,
	// and not snow while detection is on).
	bool			IsSnow(TESWeather* weather);
	bool			IsRainyType(TESWeather* weather);
}
