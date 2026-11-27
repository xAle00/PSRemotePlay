import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import org.streetpea.chiaking

// The window's caption, as drawing only: dragging is native and button clicks
// are handled by QmlMainWindow, so they work even with a dialog open.
Rectangle {
    color: Theme.rail
    implicitHeight: Theme.titleBarHeight

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Image {
            Layout.leftMargin: 14
            Layout.preferredWidth: 22
            Layout.preferredHeight: 22
            sourceSize: Qt.size(44, 44)
            source: "qrc:/icons/riflesso.svg"
        }

        Label {
            Layout.leftMargin: 10
            Layout.fillWidth: true
            text: "Riflesso"
            font.family: Theme.displayFont
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }

        CaptionButton {
            kind: "minimize"
            Accessible.name: qsTr("Minimize")
        }
        CaptionButton {
            kind: Chiaki.window.windowMaximized ? "restore" : "maximize"
            Accessible.name: qsTr("Maximize or restore")
        }
        CaptionButton {
            kind: "close"
            Accessible.name: qsTr("Close")
        }
    }
}
