// A countdown that is running when the game is saved keeps its deadline after
// the save is loaded instead of firing right away.
firedAt = -1
triSimUntil { time > 5 }
countdownTrigger = createTrigger ["EmptyDetector", getPos player]
countdownTrigger setTriggerTimeout [10, 10, 10, false]
armedAt = time
countdownTrigger setTriggerStatements ["true", "firedAt = time", ""]
triSimUntil { time > armedAt + 7 }
savedAt = time
triAssertEq [firedAt, -1]
triAssertEq [triSaveGame "trigger_countdown_after_load", "OK"]
triSimUntil { time > savedAt + 1.5 }
triAssertEq [firedAt, -1]
triAssertEq [triLoadGame "trigger_countdown_after_load", "OK"]
loadedAt = time
triAssertNear [loadedAt, savedAt, 0.5]
triSimUntil { time > savedAt + 1 }
triAssertEq [firedAt, -1]
triSimUntil { firedAt >= 0 }
triAssertGt [firedAt, armedAt + 9.9]
triAssertLt [firedAt, armedAt + 12]

triEndTest
