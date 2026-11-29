// A cloud of alpha billboards whose neighbours alternate animation frames, with
// a Jeep's glass inside it, streams its geometry in a few uploads per frame
// while still drawing the billboards one by one.

triSimFrames 15

for "_i" from 0 to 19 do { for "_j" from 0 to 19 do { drop ["cl_basic", "", "Billboard", 1, 1000, [_i - 9.5, 8 + _j, 1.5], [0, 0, 0], 0, 1.275, 1, 0, [3], [[0.8, 0.8, 0.8, 0.3]], [((_i + _j) mod 2) * 0.5], 0, 0, "", "", player] } }

triSimFrames 10
triPerfReset 0
triSimFrames 20

_draws = triPerfDrawCalls
_uploads = triPerfStreamUploads
triAssertGt [_draws, 400]
triAssertLt [_uploads * 4, _draws]

triScreenshot "smoke_decal_uploads"
triEndTest
