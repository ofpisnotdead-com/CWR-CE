triSetLanguage "English"
triAssertMissionPlayable
triSimFrames 60

// 15 mouse units turn the aim by about 3 degrees here: inside the classic
// 5 degree zone the weapon moves alone, with the zone off the body follows.
// _turned measures the heading change across the 0/360 wrap.
_turned = {abs (((((getDir player) - _before) + 540) mod 360) - 180)}
triSetAimDeadZone [0, 5]
_before = getDir player
triMouseDelta [15, 0]
triSimFrames 20
triAssertLt [call _turned, 0.5]

triSetAimDeadZone [1, 5]
triSimFrames 10
_before = getDir player
triMouseDelta [15, 0]
triSimFrames 20
triAssertGt [call _turned, 2]

triSetAimDeadZone [2, 20]
triSimFrames 10
_before = getDir player
triMouseDelta [50, 0]
triSimFrames 20
triAssertLt [call _turned, 0.5]
triMouseDelta [75, 0]
triSimFrames 20
triAssertGt [call _turned, 2]

triEndTest
