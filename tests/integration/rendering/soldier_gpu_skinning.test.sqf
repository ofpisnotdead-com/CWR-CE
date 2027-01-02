// Soldiers in view are skinned on the GPU: drawing them adds draws but no
// per-frame vertex buffer refills. Weapons are removed because their animated
// proxies still refill on the CPU.

removeAllWeapons player
_i = 0
{removeAllWeapons _x; _x disableAI "MOVE"; _x setPos [6705 + _i * 2, 5416 + (_i mod 2) * 3, 0]; _x setDir 180; _i = _i + 1} forEach units grpRow

triSimFrames 60
triPerfReset 0
triSimFrames 20
_refills = triPerfVertexRefills
_draws = triPerfDrawCalls
triScreenshot "soldier_gpu_skinning"

{_x setPos [6710, 5380, 0]} forEach units grpRow
triSimFrames 30
triPerfReset 0
triSimFrames 20

triAssertGt [_draws - (triPerfDrawCalls), 10]
triAssertLt [_refills, 1000]

triEndTest
