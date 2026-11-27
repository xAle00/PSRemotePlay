import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

// A destination in the navigation rail: icon over its name
AbstractButton {
    id: control
    property url iconSource
    implicitWidth: Theme.railWidth - 16
    implicitHeight: 66
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    background: Rectangle {
        radius: 12
        color: control.checked ? Theme.raised : (control.hovered ? Theme.panel : "transparent")

        LightBar {
            visible: control.checked
            anchors {
                left: parent.left
                leftMargin: -6
                verticalCenter: parent.verticalCenter
            }
            height: 28
        }
    }

    contentItem: Item {
        Column {
            anchors.centerIn: parent
            spacing: 6

            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 24
                height: 24
                sourceSize: Qt.size(48, 48)
                source: control.iconSource
                opacity: control.checked || control.hovered ? 1.0 : 0.6
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: control.text
                font.family: Theme.textFont
                font.pixelSize: 12
                color: control.checked ? Theme.ink : Theme.muted
            }
        }
    }
}
