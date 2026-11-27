import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

// A section in a vertical TabBar; the current one carries the console light
TabButton {
    id: control
    // An explicit width stops TabBar from sharing its width out between tabs
    width: ListView.view ? ListView.view.width : implicitWidth
    implicitHeight: Window.height < 700 ? 40 : 48
    focusPolicy: Qt.NoFocus
    leftPadding: 22
    rightPadding: 12
    topInset: 0
    bottomInset: 0

    background: Rectangle {
        radius: Theme.controlRadius
        color: control.checked ? Theme.raised : (control.hovered ? Theme.panel : "transparent")

        Rectangle {
            anchors {
                left: parent.left
                leftMargin: 8
                verticalCenter: parent.verticalCenter
            }
            width: 4
            height: 22
            radius: 2
            color: Theme.light
            visible: control.checked
        }
    }

    contentItem: Text {
        text: control.text
        font.family: Theme.textFont
        font.pixelSize: Theme.bodyText
        font.weight: control.checked ? Font.DemiBold : Font.Normal
        color: control.checked ? Theme.ink : Theme.muted
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
