' Bootstrap template for a new table or an existing-table conversion.
' Merge handlers; replace Table1 with the actual table name.
' Requires the Kiki plugin and one KikiTimer or PinMAMETimer editor item.
' Replace the profile, verify ball size/mass, and implement physical-state
' publication before play. This template deliberately stops at that missing hook.
Option Explicit

Const TableProfileId = "REPLACE_WITH_EXACT_PROFILE_ID"
Const BallSize = 50, BallMass = 1
Const UseSolenoids = 1, UseLamps = 0

Dim Controller
Set Controller = CreateObject("Kiki.Controller")
LoadKiki TableProfileId
' Register verified SolCallback / SolModCallback / KikiAddSolenoid handlers here.

Sub Table1_Init
    KikiInit Me
    KikiStartGame True
    If Not Controller.Running Then Exit Sub
    ' Initialize retained physics/mechanism helpers before publishing contacts.
    ' Prefer saved editor balls. Never seed an extra set alongside them.
    PublishTablePhysicalState
    ' Register verified flippers with KikiAddFlipperEos once, here.
End Sub

Sub Table1_KeyDown(ByVal keycode)
    ' Keep local plunger, nudge and sound handling here.
    vpmKeyDown keycode
End Sub

Sub Table1_KeyUp(ByVal keycode)
    ' Keep local key-release handling here.
    vpmKeyUp keycode
    If keycode = keyReset And Controller.Running Then
        PublishTablePhysicalState
        ' Rearm required table work cleared by vpmTimer.Reset; never create balls.
    End If
End Sub

Sub PublishTablePhysicalState
    ' Replace this error with verified occupancy/rest/EOS writes from the table's
    ' physical model. Publish open as well as closed host-owned contacts.
    ' Do not infer occupancy from ball count or write runtime-owned contacts.
    Err.Raise vbObjectError + 513, "PublishTablePhysicalState", _
        "Implement this table's physical switch mapping before play."
End Sub

Sub Table1_Exit
    KikiExit
    ' Keep any other table cleanup here.
End Sub
