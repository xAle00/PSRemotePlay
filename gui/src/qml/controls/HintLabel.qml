import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.streetpea.chiaking

// A setting's default value: there when needed, quiet otherwise
Label {
    Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
    // Narrow windows drop the hints so the settings themselves fit
    readonly property bool roomy: Window.width >= 1200
    Layout.maximumWidth: roomy ? implicitWidth : 0
    opacity: roomy ? 1.0 : 0.0
    clip: true
    color: Theme.faint
    font.pixelSize: Theme.smallText
}
