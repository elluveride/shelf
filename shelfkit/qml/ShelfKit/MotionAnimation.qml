import QtQuick

// Shelf's NumberAnimation: duration and curve come from the motion tokens (design/tokens.json motion.*), so every
// surface moves the same way and Reduce motion applies everywhere. Use it instead of a bare NumberAnimation:
//   Behavior on x { MotionAnimation { role: "reorder"; curve: "easeOut" } }
//   MotionAnimation { target: sheet; property: "y"; to: 0; role: "panel" }      // spring settle
NumberAnimation {
    // duration: popover | panel | window | control | fade | reorder | dockMagnify (Tokens.motionDuration)
    property string role: "control"
    // easing: spring | easeOut | easeIn | easeInOut | ballisticUp | ballisticDown | linear (Tokens.motionCurve)
    property string curve: "spring"
    duration: Tokens.motionDuration(role)
    easing.type: curve === "linear" ? Easing.Linear : Easing.BezierSpline
    easing.bezierCurve: curve === "linear" ? [] : Tokens.motionCurve(curve)
}
