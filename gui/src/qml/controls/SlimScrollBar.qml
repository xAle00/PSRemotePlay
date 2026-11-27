import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

ScrollBar {
    id: control
    padding: 4
    background: null

    contentItem: Rectangle {
        implicitWidth: 6
        implicitHeight: 6
        radius: 3
        color: control.pressed || control.hovered ? Theme.muted : Theme.off
    }
}
