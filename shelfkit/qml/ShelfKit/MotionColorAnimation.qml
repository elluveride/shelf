import QtQuick

// ColorAnimation with Shelf's motion tokens (see MotionAnimation.qml).
ColorAnimation {
    property string role: "control"
    property string curve: "easeOut"
    duration: Tokens.motionDuration(role)
    easing.type: curve === "linear" ? Easing.Linear : Easing.BezierSpline
    easing.bezierCurve: curve === "linear" ? [] : Tokens.motionCurve(curve)
}
