import QtQuick
import QtQuick.Shapes
import ShelfKit

// Golden Gate Siri edge (IDEA.md 7.3) as a ring around the answer card: the four Siri colours drift around the rim
// while Jarvis is thinking or streaming, and fade out when it's done. A filled odd-even ring (outer minus inner
// rounded rect) because Shape strokes can't take a gradient.
Shape {
    id: rim
    property real radius: Tokens.spotlightPanelRadius
    property bool active: false
    property real phase: 0
    readonly property real w: Tokens.jarvisRimWidth

    opacity: active ? Tokens.jarvisRimAlpha : 0
    visible: opacity > 0
    Behavior on opacity { MotionAnimation { role: "window"; curve: "easeInOut" } }
    preferredRendererType: Shape.CurveRenderer
    MotionAnimation on phase {
        from: 0; to: 1; duration: Tokens.jarvisRimCycleMs; curve: "linear"
        loops: Animation.Infinite; running: rim.visible && !Tokens.reduceMotion
    }

    ShapePath {
        strokeColor: "transparent"
        fillRule: ShapePath.OddEvenFill
        fillGradient: LinearGradient {
            x1: rim.width * (rim.phase - 1); y1: 0
            x2: rim.width * rim.phase; y2: rim.height
            spread: ShapeGradient.RepeatSpread
            GradientStop { position: 0.0; color: Tokens.jarvisGlow1 }
            GradientStop { position: 0.25; color: Tokens.jarvisGlow2 }
            GradientStop { position: 0.5; color: Tokens.jarvisGlow3 }
            GradientStop { position: 0.75; color: Tokens.jarvisGlow4 }
            GradientStop { position: 1.0; color: Tokens.jarvisGlow1 }
        }
        PathRectangle { x: 0; y: 0; width: rim.width; height: rim.height; radius: rim.radius }
        PathRectangle {
            x: rim.w; y: rim.w; width: rim.width - 2 * rim.w; height: rim.height - 2 * rim.w
            radius: Math.max(0, rim.radius - rim.w)
        }
    }
}
