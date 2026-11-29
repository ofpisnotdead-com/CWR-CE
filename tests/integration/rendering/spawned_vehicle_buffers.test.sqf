// Vehicles created by script after the mission started draw from vertex
// buffers like the mission's own objects, so they add draws but almost no
// per-frame buffer uploads.

triSimFrames 15
triPerfReset 0
triSimFrames 20
_baseUploads = triPerfStreamUploads
_baseDraws = triPerfDrawCalls

_p = getPos player
for "_i" from 0 to 5 do { _v = (["Jeep","M113","Truck5t"] select (_i mod 3)) createVehicle [(_p select 0) - 12 + _i * 5, (_p select 1) + 18, 0]; _v setDir 30 }

triSimFrames 30
triPerfReset 0
triSimFrames 20

triAssertGt [(triPerfDrawCalls) - _baseDraws, 50]
triAssertLt [(triPerfStreamUploads) - _baseUploads, 40]

triScreenshot "spawned_vehicle_buffers"
triEndTest
