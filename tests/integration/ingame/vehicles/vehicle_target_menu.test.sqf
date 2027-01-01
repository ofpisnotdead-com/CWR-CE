triSetLanguage "English"
triSimFrames 15
triAssertEq [driver turboCar, player]
turboCar setPos [5900, 5430, 0]

createCenter east
east setFriend [west, 0]
west setFriend [east, 0]
_tank = "T72" createVehicle [6700, 5430, 0]
_enemy = createGroup east
"SoldierECrew" createUnit [[6700, 5430, 0], _enemy]
((units _enemy) select 0) moveInDriver _tank
call {
    _driverGroup = createGroup west;
    [player] join _driverGroup;
    _driverGroup reveal _tank
}
triAssertEq [triGetInputContext, "CarDriver"]
triAssertEq [count (units (group player)), 1]
triAssertGt [(group player) knowsAbout _tank, 0.9]

triSendKey 31
triSimFrames 5
triAssertEq [triGetCommandMenuOpen, "1"]
triAssertIncludes [triCommandMenuText, "T72"]
triSendKey 31
triSimFrames 5
triAssertEq [triGetCommandMenuOpen, "0"]

triSendKey 31
triSimFrames 5
triAssertEq [triGetCommandMenuOpen, "1"]
triSendKey 30
triSimFrames 5
triAssertEq [triGetCommandMenuOpen, "0"]
triEndTest
