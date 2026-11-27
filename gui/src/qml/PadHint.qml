import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

// One entry of the controller legend: a button glyph and what it does
RowLayout {
    property alias source: glyph.source
    property alias text: label.text
    spacing: 8

    Image {
        id: glyph
        Layout.preferredWidth: 24
        Layout.preferredHeight: 24
        sourceSize: Qt.size(24, 24)
        fillMode: Image.PreserveAspectFit
    }

    Text {
        id: label
        color: Theme.muted
        font.family: Theme.textFont
        font.pixelSize: Theme.smallText
    }
}
