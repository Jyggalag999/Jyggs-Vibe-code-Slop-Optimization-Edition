#pragma once

class Animator {
public:
	Animator();
	virtual ~Animator();
	void				Initialize(float startValue);
	float				GetValue();
	void				Start(float duration, float finalValue);

	TimeGlobals* time;
	float				startValue;
	float				endValue;
	float				startTime;
	float				endTime;
	bool				running;
	bool				switched; // set to true/false to detect if animator has been run before
};

// Watches game time for jumps: backwards (loading an older save) or forwards more than a limit in one frame (a load, waiting,
// sleeping, fast travel). The first call counts as a jump (the first frame after loading a save from the main menu).
struct GameTimeJump {
	float				last = -1.0f;	// game hours at the last call, < 0 before the first
	float				forward = 0.0f;	// on a forward jump: the hours skipped; 0 on a backward jump or the first call
	bool				Check(float maxForwardHours = 1.0f);
};