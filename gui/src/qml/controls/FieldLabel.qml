import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The name of a setting, left aligned in its column
Label {
    Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
    // Narrow windows give the room to the controls
    readonly property int columnWidth: Window.width < 1200 ? 190 : 280
    Layout.preferredWidth: columnWidth
    Layout.maximumWidth: columnWidth
    wrapMode: Text.WordWrap
}
