' Original integration example for the reviewed nFozzy/Fleep helper signatures.
' Requires RubbersD, SleevesD, TargetBouncer, initialized LS/RS corrections,
' Controller.PulseSwitch and RandomSoundSlingshotLeft/Right from your package.
' Collections must deliver events, and their members must have hit events.
' NoTargetBouncer members must not also be in dPosts/dSleeves.
' Merge with existing handlers; retain individual switch events and animation.

Sub dPosts_Hit(ByVal idx)
    RubbersD.Dampen ActiveBall
    TargetBouncer ActiveBall, 1
End Sub

Sub dSleeves_Hit(ByVal idx)
    SleevesD.Dampen ActiveBall
    TargetBouncer ActiveBall, 0.7
End Sub

Sub NoTargetBouncer_Hit(ByVal idx)
    RubbersD.Dampen ActiveBall
End Sub

' Call from a conventional VPX sling event where correction, switch and sound
' belong to the same event. Pass the verified switch ID and physical anchor.
' For separate ROM-driven coil mechanics, split contact and actuation owners.
' Sound helpers can contain SoundFX/DOF routing; do not add another DOF pulse.
Sub GuidanceLeftSling(ByVal switchId, anchor)
    LS.VelocityCorrect ActiveBall
    Controller.PulseSwitch switchId
    RandomSoundSlingshotLeft anchor
End Sub

Sub GuidanceRightSling(ByVal switchId, anchor)
    RS.VelocityCorrect ActiveBall
    Controller.PulseSwitch switchId
    RandomSoundSlingshotRight anchor
End Sub
