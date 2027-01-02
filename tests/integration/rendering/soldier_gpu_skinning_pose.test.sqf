// Soldiers are drawn in the pose their animation computes: the screen points of
// the head, chest, left hand and foot, posed by the animation on the CPU, lie on
// the drawn body, so moving the soldier out of view changes nearly all of them.
// A broken pose leaves at least three of the eight on bare ground.

removeAllWeapons player
_u = units grpRow
{_x disableAI "MOVE"; _x setPos [6700, 5380, 0]} forEach _u
_s = _u select 1
_p = _u select 2
_s setPos [6709.2, 5414, 0]
_s setDir 200
_p setPos [6711.8, 5415, 0]
_p setDir 120
_p setUnitPos "DOWN"
triSimFrames 150
triSimFrames 100
setAccTime 0
triSimFrames 20

_samples = []
{_o = _x; {_uv = triObjectPointUV [_o, _x]; _samples = _samples + [[_uv select 0, _uv select 1, triSamplePixel _uv]]} forEach ["hlava", "hrudnik", "lruka", "pchodidlo"]} forEach [_s, _p]
triScreenshot "soldier_gpu_skinning_pose"

{_x setPos [6700, 5380, 0]} forEach [_s, _p]
triSimFrames 10

_covered = 0
{if ((triPixelDiff _x) > 16) then {_covered = _covered + 1}} forEach _samples
triAssertEq [count _samples, 8]
triAssertGt [_covered, 6]

triEndTest
