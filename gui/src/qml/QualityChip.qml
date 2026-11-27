import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

// One line of the video setup: what it is, and its current value
AbstractButton {
    id: control
    property string label
    property string value
    property bool active: false
    implicitHeight: 52
    implicitWidth: Math.max(labelText.implicitWidth, valueText.implicitWidth) + 32
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    background: Rectangle {
        radius: 12
        color: control.hovered ? Theme.raised : Theme.panel
    }

    contentItem: Item {
        Column {
            anchors {
                left: parent.left
                right: parent.right
                leftMargin: 16
                rightMargin: 16
                verticalCenter: parent.verticalCenter
            }
            spacing: 2

            Text {
                id: labelText
                text: control.label
                color: Theme.muted
                font.family: Theme.textFont
                font.pixelSize: 12
            }
            Text {
                id: valueText
                width: parent.width
                text: control.value
                elide: Text.ElideRight
                color: control.active ? Theme.light : Theme.ink
                font.family: Theme.textFont
                font.pixelSize: Theme.smallText
                font.weight: Font.DemiBold
            }
        }
    }
}
