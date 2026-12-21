' Original integration hooks; requires initialized Cor, RollingUpdate and
' RampRollUpdate from one coherent package. Does not create Timer objects.
' Call GuidancePhysicsInit after saved balls/package initialization.
' Merge GuidancePhysicsTick into ONE enabled 10 ms game timer for the reviewed
' package, and GuidanceRampTick into its 100 ms ramp timer. Preserve its separate
' flipper-tricks timer. Adapt intervals only with the chosen package's contract.

Sub GuidancePhysicsInit()
    Cor.Update
End Sub

Sub GuidancePhysicsTick()
    Cor.Update
    RollingUpdate
End Sub

Sub GuidanceRampTick()
    RampRollUpdate
End Sub

' Read-only guard for the complete saved inventory. Supply expectedCount from
' table evidence INCLUDING captive/pendulum balls. This is not tnob assignment
' or a circulating-ball selector. Sparse IDs are valid; array positions are not IDs.
' Example at init: GuidanceValidateSavedBalls GetBalls, expectedSavedBallCount
Sub GuidanceValidateSavedBalls(ByVal balls, ByVal expectedCount)
    Dim i, seen, key, actualCount
    If Not IsArray(balls) Then
        Err.Raise vbObjectError + 2100, "Guidance", "Expected a GetBalls array"
    End If
    actualCount = UBound(balls) - LBound(balls) + 1
    If actualCount <> expectedCount Then
        Err.Raise vbObjectError + 2101, "Guidance", "Saved ball count mismatch"
    End If
    Set seen = CreateObject("Scripting.Dictionary")
    For i = LBound(balls) To UBound(balls)
        key = CStr(balls(i).ID)
        If seen.Exists(key) Then
            Err.Raise vbObjectError + 2102, "Guidance", "Duplicate saved ball ID"
        End If
        seen.Add key, True
    Next
End Sub
