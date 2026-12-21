' Integration template: current Kiki loader required. IDs below are for one
' game version only. Merge into existing handlers; retain calibrated SolL/RFlipper.
Dim FastLeft, FastRight
Set FastLeft = New KikiFastFlipper
Set FastRight = New KikiFastFlipper
FastLeft.Init 9, 3, "SolLFlipper"
FastRight.Init 10, 4, "SolRFlipper"

' Call from table KeyDown AFTER the existing vpmKeyDown keycode:
Sub FastFlipperKeyDown(keycode)
    If keycode = LeftFlipperKey Then FastLeft.Key True
    If keycode = RightFlipperKey Then FastRight.Key True
End Sub
' Call from table KeyUp AFTER the existing vpmKeyUp keycode:
Sub FastFlipperKeyUp(keycode)
    If keycode = LeftFlipperKey Then FastLeft.Key False
    If keycode = RightFlipperKey Then FastRight.Key False
End Sub

' Route the ONE existing coil dispatcher to these wrappers. With core.vbs:
' SolCallback(3) = "FastLeftCoil" : SolCallback(4) = "FastRightCoil"
' With a table-owned queue, call these instead of SolL/RFlipper directly.
Sub FastLeftCoil(enabled)
    FastLeft.Coil enabled
End Sub
Sub FastRightCoil(enabled)
    FastRight.Coil enabled
End Sub

' Call from an existing frequent physics timer. Keep its original work and EOS.
Sub UpdateFastFlippers
    FastLeft.Update
    FastRight.Update
End Sub
' Call on pause, controller reset/restart and exit.
Sub ResetFastFlippers
    FastLeft.Reset
    FastRight.Reset
End Sub
