#include "Animator.h"


/*
* Constructor of Animator class. Starts an animator for a given value.
*/
Animator::Animator() {
	time = TimeGlobals::Get();
	startValue = 0;
	endValue = 0;
	startTime = 0;
	endTime = 0;
	running = false;
	switched = false;
};


Animator::~Animator() {
};


void Animator::Initialize(float value) {
	startValue = value;
	endValue = value;
}

/*
* Starts the animator by setting a target value and a duration to reach it.
*/
void Animator::Start(float duration, float finalValue) {
	float currenttime = time->GameDaysPassed->data * 24;

	startValue = GetValue(); // the value now, read before the times are replaced (it used to read the old start value: a fade cut short jumped back)
	endValue = finalValue;
	startTime = currenttime;
	endTime = currenttime + duration;
	running = true;
}


/*
* Gets the value for the animated value at the current time.
*/
float Animator::GetValue() {
	float currenttime = time->GameDaysPassed->data * 24;
	if (!running) return startValue;

	// >= : a zero duration (the WetWorld Increase/Decrease defaults are 0) ends at once instead of 0/0 = NaN
	if (currenttime >= endTime) {
		running = false;
		startValue = endValue;
		return endValue;
	}

	running = true;
	// clamped: game time can run backwards (loading an older save), which made lerp extrapolate below/above the range
	currenttime = std::clamp(invLerp(startTime, endTime, currenttime), 0.0f, 1.0f);
	return std::lerp(startValue, endValue, currenttime);
};


bool GameTimeJump::Check(float maxForwardHours) {
	const float now = TimeGlobals::Get()->GameDaysPassed->data * 24.0f;
	const float before = last;
	last = now;
	forward = 0.0f;
	if (before < 0.0f) return true;
	if (now < before - 0.001f) return true;	// backwards: an older save
	if (now - before > maxForwardHours) { forward = now - before; return true; }
	return false;
}
