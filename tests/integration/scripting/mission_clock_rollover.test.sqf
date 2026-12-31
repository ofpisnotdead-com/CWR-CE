triSimUntil { time >= 1 }
rolloverStarted = false
rolloverWaitingAt = 0
rolloverResumed = false
[] exec "rollover.sqs"
triSimUntil { rolloverStarted }
triSetSimTime 2147480
triSimUntil { rolloverWaitingAt > 0 }
triAssertLt [rolloverWaitingAt, 2147483.5]
triAssertEq [rolloverResumed, false]
setAccTime 4
triSimUntil { rolloverResumed }
triAssertGt [time, 2147484]
triEndTest
