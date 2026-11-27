pragma Singleton
import QtQuick

// Design tokens for the whole interface. Colour carries state: `light` is a
// console that's on (and focus), `rest` is only ever rest mode. The violet to
// cyan pair belongs to the brand mirror and appears nowhere else.
QtObject {
    readonly property color dusk: "#14151d"
    readonly property color rail: "#101118"
    readonly property color panel: "#1c1e29"
    readonly property color raised: "#262938"
    readonly property color raisedHover: "#30344a"
    readonly property color line: "#2d3042"
    readonly property color ink: "#f4f5fb"
    readonly property color muted: "#a4a8bf"
    readonly property color faint: "#8589a3"
    readonly property color light: "#4fd1ff"
    readonly property color mirror: "#8b7cff"
    readonly property color rest: "#ffb05c"
    // Only for "this console is registered"
    readonly property color success: "#5fd6a0"
    readonly property color off: "#50546c"
    readonly property color action: "#6556e8"
    readonly property color actionHover: "#7466f5"
    readonly property color danger: "#ff8f9c"

    // Both ship with Windows; Qt substitutes a system face elsewhere
    readonly property string displayFont: "Bahnschrift"
    readonly property string textFont: "Segoe UI"

    readonly property int smallText: 14
    readonly property int bodyText: 16
    readonly property int headingText: 22
    readonly property int titleText: 30

    readonly property int controlRadius: 8
    readonly property int surfaceRadius: 16
    readonly property int controlHeight: 44
    readonly property int pagePadding: 32

    // Mirrored by kTitleBarHeight in qmlmainwindow.cpp
    readonly property int titleBarHeight: 40
    readonly property int railWidth: 92
}
