// The island map draws its object icons, lines and labels in a few dozen
// buffer uploads and a few hundred draws per frame, not one or two per icon.

triSimFrames 15
triOpenMap
triShowMap 1
triSimFrames 10
triPerfReset 0
triSimFrames 20

triAssertGt [(triPerfDrawCalls), 100]
triAssertLt [(triPerfDrawCalls), 500]
triAssertLt [(triPerfStreamUploads), 400]

triScreenshot "map_draw_batching"
triEndTest
