import QtQuick
import ShelfKit
import ShelfPhone

// Follows the shell's appearance (shell.conf through ShellSettings)
QtObject {
    default property list<QtObject> parts: [
        Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow },
        Binding {
            target: Tokens; property: "accentName"
            value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
        },
        Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor },
        Binding { target: Tokens; property: "increaseContrast"; value: ShellSettings.increaseContrast },
        Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion },
        Binding { target: Tokens; property: "reduceTransparency"; value: ShellSettings.solidSurfaces }
    ]
}
