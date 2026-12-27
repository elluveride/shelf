import QtQuick
import ShelfKit
import ShelfNotResponding

// Binds ShelfKit's Tokens to Shelf's appearance settings (the shell.conf every Shelf app watches).
QtObject {
    property Binding darkBinding: Binding { target: Tokens; property: "dark"; value: ShellSettings.darkNow }
    property Binding motionBinding: Binding { target: Tokens; property: "reduceMotion"; value: ShellSettings.reduceMotion }
    property Binding iconBinding: Binding {
        target: Tokens; property: "darkIcons"
        value: ShellSettings.iconStyle === "dark-always" || (ShellSettings.iconStyle === "dark-auto" && ShellSettings.darkNow)
    }
    property Binding accentBinding: Binding {
        target: Tokens; property: "accentName"
        value: Tokens.accentPresets[ShellSettings.accentColor] ? ShellSettings.accentColor : "blue"
    }
    property Binding highlightBinding: Binding { target: Tokens; property: "highlightName"; value: ShellSettings.highlightColor }
}
