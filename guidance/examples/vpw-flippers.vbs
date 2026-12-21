' Original Kiki integration example; not a complete nFozzy/Fleep package.
' Requires one initialized package providing LF/RF, LFPress/RFPress,
' LFCount/RFCount, FlipperActivate/Deactivate, CheckLiveCatch,
' LeftFlipperCollide/RightFlipperCollide; editor LeftFlipper/RightFlipper.
' Keep its polarity triggers, FlipperTricks timer and ball-ball cradle handler.
' Merge these callbacks with existing handlers; never define a second copy.
' Bind SolLFlipper/SolRFlipper to verified normalized on/off ROM coil outputs.
' Do not add these calls to keys or raw PWM callbacks as well.

Sub GuidanceFlipperCoil(ByVal enabled, polarity, flipper, ByRef pressState)
    If enabled Then
        FlipperActivate flipper, pressState
        polarity.Fire
    Else
        FlipperDeactivate flipper, pressState
        flipper.RotateToStart
    End If
End Sub

Sub SolLFlipper(ByVal enabled)
    GuidanceFlipperCoil enabled, LF, LeftFlipper, LFPress
    ' Merge the package's left up/reflip/down sound and existing animation here.
End Sub

Sub SolRFlipper(ByVal enabled)
    GuidanceFlipperCoil enabled, RF, RightFlipper, RFPress
    ' Merge the package's right up/reflip/down sound and existing animation here.
End Sub

Sub LeftFlipper_Collide(ByVal impact)
    CheckLiveCatch ActiveBall, LeftFlipper, LFCount, impact
    LF.ReProcessBalls ActiveBall
    LeftFlipperCollide impact
End Sub

Sub RightFlipper_Collide(ByVal impact)
    CheckLiveCatch ActiveBall, RightFlipper, RFCount, impact
    RF.ReProcessBalls ActiveBall
    RightFlipperCollide impact
End Sub

' Merge only the forwarding line into the existing table-named key handlers.
' Keep plunger/nudge/input audio before forwarding. No direct flipper movement.
Sub GuidanceKeyDown(ByVal keycode)
    vpmKeyDown keycode
End Sub

Sub GuidanceKeyUp(ByVal keycode)
    vpmKeyUp keycode
End Sub
