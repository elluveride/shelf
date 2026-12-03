import QtQuick
import ShelfKit
import ShelfShell

// Now Playing module (2x2, r28). MPRIS wiring comes with the media backend; for now it shows "Not Playing".
// Transport glyph centres and the artwork box are measured (SPEC-cc-menus-switcher.md 1).
Item {
    id: m
    anchors.fill: parent
    property color ink: Tokens.ccLabel
    property color ink2: Tokens.ccLabelDim
    Rectangle {
        x: Tokens.controlCenterArtX; y: Tokens.controlCenterArtY
        width: Tokens.controlCenterArtSize; height: width; radius: Tokens.controlCenterArtRadius
        color: Tokens.ccArtwork
    }
    Text {
        x: Tokens.controlCenterNpTitleX; y: Tokens.controlCenterNpTitleY
        text: "Not Playing"
        font: Tokens.bodyStyleEmphasizedFont
        color: m.ink
    }
    SFSymbol {
        x: Tokens.controlCenterNpPrevX - width / 2; y: Tokens.controlCenterNpTransportY - height / 2
        name: "backward.fill"; pointSize: Tokens.controlCenterNpSkipGlyph; color: m.ink2
    }
    SFSymbol {
        x: Tokens.controlCenterNpPlayX - width / 2; y: Tokens.controlCenterNpTransportY - height / 2
        name: "play.fill"; pointSize: Tokens.controlCenterNpPlayGlyph; color: m.ink; opacity: 0.85
    }
    SFSymbol {
        x: Tokens.controlCenterNpNextX - width / 2; y: Tokens.controlCenterNpTransportY - height / 2
        name: "forward.fill"; pointSize: Tokens.controlCenterNpSkipGlyph; color: m.ink2
    }
}
