triAssertNgsClient 6
triAssertEq [(triGetVoiceChannel), -1]
triBarrier burst1_start
triKeyDown 57
triWait 100
triAssertEq [(triGetVonPushToTalkAction), 1]
triAssertEq [(triGetVoiceChatActive), 1]
triAssertEq [(triGetVoiceChannel), 0]
triAssertEq [(triSendVonTestTone [12, 12000]), "OK:12"]
triAssertEq [(triGetVoiceChannel), 0]
triBarrier burst1_end
triKeyUp 57
triWait 50
triAssertEq [(triGetVoiceChannel), -1]
triAssertEq [(triGetVoiceChatActive), 0]
triBarrier burst2_start
triKeyDown 57
triWait 100
triAssertEq [(triGetVonPushToTalkAction), 1]
triAssertEq [(triGetVoiceChatActive), 1]
triAssertEq [(triGetVoiceChannel), 0]
triAssertEq [(triSendVonTestTone [12, 12000]), "OK:12"]
triAssertEq [(triGetVoiceChannel), 0]
triBarrier burst2_end
triKeyUp 57
triWait 50
triAssertEq [(triGetVoiceChannel), -1]
triAssertEq [(triGetVoiceChatActive), 0]
triBarrier burst3_start
triKeyDown 57
triWait 100
triAssertEq [(triGetVonPushToTalkAction), 1]
triAssertEq [(triGetVoiceChatActive), 1]
triAssertEq [(triGetVoiceChannel), 0]
triAssertEq [(triSendVonTestTone [12, 12000]), "OK:12"]
triAssertEq [(triGetVoiceChannel), 0]
triBarrier burst3_end
triKeyUp 57
triWait 50
triAssertEq [(triGetVoiceChannel), -1]
triAssertEq [(triGetVoiceChatActive), 0]
triBarrier burst4_start
triKeyDown 57
triWait 100
triAssertEq [(triGetVonPushToTalkAction), 1]
triAssertEq [(triGetVoiceChatActive), 1]
triAssertEq [(triGetVoiceChannel), 0]
triAssertEq [(triSendVonTestTone [12, 12000]), "OK:12"]
triAssertEq [(triGetVoiceChannel), 0]
triBarrier burst4_end
triKeyUp 57
triWait 50
triAssertEq [(triGetVoiceChannel), -1]
triAssertEq [(triGetVoiceChatActive), 0]
triBarrier burst5_start
triKeyDown 57
triWait 100
triAssertEq [(triGetVonPushToTalkAction), 1]
triAssertEq [(triGetVoiceChatActive), 1]
triAssertEq [(triGetVoiceChannel), 0]
triAssertEq [(triSendVonTestTone [12, 12000]), "OK:12"]
triAssertEq [(triGetVoiceChannel), 0]
triBarrier burst5_end
triKeyUp 57
triWait 250
triAssertEq [(triGetVoiceChannel), -1]
triAssertEq [(triGetVoiceChatActive), 0]
triEndTest
