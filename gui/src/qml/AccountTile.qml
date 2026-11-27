import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

// One saved account in the strip, shaped like the console tiles of the home page
AbstractButton {
    id: tile
    property string title
    property string status
    property url picture
    property bool inUse: false
    property bool attention: false
    property bool selected: false
    // The last tile of the strip, which starts a new sign-in
    property bool isAdd: false

    width: 232
    height: 72
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    background: Rectangle {
        radius: 12
        color: tile.selected ? Theme.raised : (tile.hovered ? Theme.raisedHover : (tile.isAdd ? "transparent" : Theme.panel))
        border.width: tile.selected ? 2 : (tile.isAdd ? 1 : 0)
        border.color: tile.selected ? Theme.light : Theme.line
    }

    contentItem: Item {
        AccountAvatar {
            id: face
            visible: !tile.isAdd
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 44
            height: 44
            name: tile.title
            picture: tile.picture
            connected: tile.inUse
            attention: tile.attention
        }

        Rectangle {
            visible: tile.isAdd
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 44
            height: 44
            radius: 22
            color: Theme.raised
            Image {
                anchors.centerIn: parent
                width: 22
                height: 22
                sourceSize: Qt.size(44, 44)
                source: "qrc:/icons/ui/add.svg"
            }
        }

        Column {
            anchors {
                left: parent.left
                leftMargin: 70
                right: parent.right
                rightMargin: 12
                verticalCenter: parent.verticalCenter
            }
            spacing: 2

            Text {
                width: parent.width
                text: tile.title
                elide: Text.ElideRight
                color: Theme.ink
                font.family: Theme.displayFont
                font.pixelSize: 17
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: tile.status
                elide: Text.ElideRight
                color: tile.attention ? Theme.rest : (tile.inUse ? Theme.light : Theme.muted)
                font.family: Theme.textFont
                font.pixelSize: 13
            }
        }
    }
}
