import QtQuick

import org.streetpea.chiaking

// An account's picture, or its initial. The ring is the account's state:
// lit for the one in use, amber when it has to sign in again.
Item {
    id: avatar
    property string name: ""
    // Already square and round masked (see PsnProfile::roundPicture)
    property url picture
    property bool connected: false
    property bool attention: false
    property real ringWidth: Math.max(2, Math.round(width / 40))

    readonly property bool hasPicture: image.status === Image.Ready

    implicitWidth: 40
    implicitHeight: 40

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: avatar.connected ? Theme.action : Theme.raisedHover
    }

    Image {
        id: image
        anchors.fill: parent
        source: avatar.picture
        sourceSize: Qt.size(256, 256)
        asynchronous: true
        smooth: true
        mipmap: true
        visible: avatar.hasPicture
    }

    Text {
        anchors.centerIn: parent
        visible: !avatar.hasPicture && avatar.name.length > 0
        text: avatar.name.charAt(0).toUpperCase()
        color: "white"
        font.family: Theme.displayFont
        font.pixelSize: Math.max(1, Math.round(avatar.height * 0.48))
        font.weight: Font.DemiBold
    }

    // A head and shoulders when there's nothing else to show
    Item {
        anchors.fill: parent
        visible: !avatar.hasPicture && avatar.name.length === 0
        Rectangle {
            width: parent.width * 0.30
            height: width
            radius: width / 2
            color: avatar.connected ? "white" : Theme.muted
            x: (parent.width - width) / 2
            y: parent.height * 0.22
        }
        Rectangle {
            width: parent.width * 0.54
            height: parent.height * 0.24
            radius: height / 2
            color: avatar.connected ? "white" : Theme.muted
            x: (parent.width - width) / 2
            y: parent.height * 0.58
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: avatar.ringWidth
        border.color: avatar.attention ? Theme.rest : (avatar.connected ? Theme.light : Theme.off)
    }
}
