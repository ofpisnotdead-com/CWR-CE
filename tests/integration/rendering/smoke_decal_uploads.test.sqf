// A cloud of 400 alpha billboards whose neighbours alternate animation frames,
// with a Jeep's glass inside it, costs a few draws and buffer uploads per frame
// over the same view without the cloud.

triSimFrames 15
triPerfReset 0
triSimFrames 20
_baseDraws = triPerfDrawCalls
_baseUploads = triPerfStreamUploads
_baseBrightness = triGetPixelMaxChannel [0.15, 0.33]

for "_i" from 0 to 19 do { for "_j" from 0 to 19 do { drop ["cl_basic", "", "Billboard", 1, 1000, [_i - 9.5, 8 + _j, 1.5], [0, 0, 0], 0, 1.275, 1, 0, [3], [[0.8, 0.8, 0.8, 0.3]], [((_i + _j) mod 2) * 0.5], 0, 0, "", "", player] } }

triSimFrames 10
triPerfReset 0
triSimFrames 20

triAssertGt [(triGetPixelMaxChannel [0.15, 0.33]), _baseBrightness + 70]
triAssertLt [(triPerfDrawCalls) - _baseDraws, 100]
triAssertLt [(triPerfStreamUploads) - _baseUploads, 20]

triScreenshot "smoke_decal_uploads"
triEndTest
