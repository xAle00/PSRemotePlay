import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

// Minimize, maximize/restore and close, drawn to match Windows' proportions
AbstractButton {
    id: control
    // "minimize", "maximize", "restore" or "close"
    property string kind
    implicitWidth: 46
    implicitHeight: Theme.titleBarHeight
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    readonly property color glyphColor: kind === "close" && hovered ? "white" : Theme.ink

    background: Rectangle {
        color: {
            if (control.kind === "close")
                return control.hovered ? "#c42b3c" : "transparent";
            return control.down || control.hovered ? Theme.raised : "transparent";
        }
    }

    contentItem: Item {
        // Minimize
        Rectangle {
            visible: control.kind === "minimize"
            anchors.centerIn: parent
            width: 10
            height: 1
            color: control.glyphColor
        }
        // Maximize
        Rectangle {
            visible: control.kind === "maximize"
            anchors.centerIn: parent
            width: 10
            height: 10
            color: "transparent"
            border.color: control.glyphColor
        }
        // Restore: two overlapping outlines
        Item {
            visible: control.kind === "restore"
            anchors.centerIn: parent
            width: 11
            height: 11
            Rectangle {
                x: 3
                width: 8
                height: 8
                color: "transparent"
                border.color: control.glyphColor
            }
            Rectangle {
                y: 3
                width: 8
                height: 8
                color: control.hovered ? Theme.raised : Theme.rail
                border.color: control.glyphColor
            }
        }
        // Close
        Repeater {
            model: control.kind === "close" ? [45, -45] : []
            Rectangle {
                required property int modelData
                anchors.centerIn: parent
                width: 14
                height: 1
                rotation: modelData
                antialiasing: true
                color: control.glyphColor
            }
        }
    }
}
