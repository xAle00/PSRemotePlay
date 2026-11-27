import QtQuick

import org.streetpea.chiaking

// The interface's signature: the console's status light. Used for a console's
// state, for what's selected, and breathing while a connection is made.
Item {
    id: lightBar
    property color color: Theme.light
    property bool lit: true
    property bool breathing: false
    property bool horizontal: false
    implicitWidth: horizontal ? 220 : 4
    implicitHeight: horizontal ? 4 : 48

    // Soft spill of light around the strip
    Rectangle {
        anchors.fill: strip
        anchors.margins: -4
        radius: Math.min(width, height) / 2
        color: lightBar.color
        opacity: lightBar.lit ? 0.18 : 0.0
    }

    Rectangle {
        id: strip
        anchors.fill: parent
        radius: Math.min(width, height) / 2
        color: lightBar.lit ? lightBar.color : Theme.off
    }

    SequentialAnimation on opacity {
        running: lightBar.breathing && lightBar.visible
        loops: Animation.Infinite
        alwaysRunToEnd: true
        NumberAnimation { to: 0.45; duration: 900; easing.type: Easing.InOutSine }
        NumberAnimation { to: 1.0; duration: 900; easing.type: Easing.InOutSine }
    }
}
