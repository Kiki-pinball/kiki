' Original audio integration examples. Requires the matching Fleep helpers and
' imported assets; helper signatures are documented in vpw-physics-and-sound.md.
' Merge into existing physical events/coil handlers, with one audio/DOF owner.
' These hooks do not report switches or replace the table's physical bridge.

' Invoke from the physical drain Hit event; preserve the actual drain path.
Sub GuidanceDrainSound(anchor)
    RandomSoundDrain anchor
End Sub

' Invoke once when a ball is physically released from the trough.
Sub GuidanceReleaseSound(anchor)
    RandomSoundBallRelease anchor
End Sub

' Invoke in the cup's ball Hit event: SoundSaucerLock reads ActiveBall.
Sub GuidanceCupEntrySound()
    SoundSaucerLock
End Sub

' For a simple single-ball kicker only. Supply measured angle/speed and call
' on normalized coil transitions. More complex bridges retain their own kick
' and occupancy logic: add SoundSaucerKick there instead of this whole helper.
' BallCntOver reads physical occupancy; this never creates/replaces a ball.
' SoundSaucerKick may route DOF internally. No extra DOF pulse is added here.
Sub GuidanceCupCoil(ByVal enabled, cup, ByVal angle, ByVal speed)
    Dim occupied
    If Not enabled Then Exit Sub
    occupied = (cup.BallCntOver > 0)
    If occupied Then
        SoundSaucerKick 1, cup
        cup.Kick angle, speed
    Else
        SoundSaucerKick 0, cup
    End If
End Sub

' Audio-only hooks: retain existing Plunger.PullBack/Fire mechanics and key
' forwarding. Supply occupancy from the physical shooter switch/ball sensor.
Sub GuidancePlungerPullSound()
    SoundPlungerPull
End Sub

Sub GuidancePlungerReleaseSound(ByVal occupied)
    If occupied Then
        SoundPlungerReleaseBall
    Else
        SoundPlungerReleaseNoBall
    End If
End Sub

' Call from real ball entry/exit events (ActiveBall required). In the reviewed
' package True means plastic/solid ramp; False means wire. Include rollback exits.
Sub GuidanceRampEnter(ByVal isPlastic)
    WireRampOn isPlastic
End Sub

Sub GuidanceRampExit()
    WireRampOff
End Sub
