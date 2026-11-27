import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

import "controls" as C

// One console in the library. Whether it's registered shows three ways: the
// section it sits in, the badge, and what the main button offers.
AbstractButton {
    id: card
    // The console as the backend describes it
    property var console_: ({})
    property bool selected: false
    signal primaryAction()
    signal wakeRequested()
    signal pinRequested()
    signal removeRequested()

    readonly property bool isPs5: !!console_.ps5
    readonly property bool isRegistered: !!console_.registered
    readonly property string title: console_.name || (isPs5 ? "PlayStation 5" : "PlayStation 4")
    readonly property bool viaPsn: !!console_.duid && !console_.discovered
    readonly property bool canWake: isRegistered && !console_.duid && !console_.discovered
    readonly property bool canRemove: !!console_.manual || (!!console_.discovered && !isRegistered)
    readonly property string lampState: console_.state === "ready" ? "on"
                                        : (console_.state === "standby" ? "rest" : "off")
    readonly property string stateText: {
        if (lampState === "on")
            return qsTr("On");
        if (lampState === "rest")
            return qsTr("Rest mode");
        if (viaPsn)
            return qsTr("Away, through PSN");
        if (console_.duid)
            return qsTr("On your network");
        return qsTr("Not detected");
    }
    readonly property string details: {
        let parts = [isPs5 ? "PS5" : "PS4"];
        if (console_.address)
            parts.push(Chiaki.settings.streamerMode ? qsTr("address hidden") : console_.address);
        if (console_.manual)
            parts.push(qsTr("added by you"));
        return parts.join("    ");
    }

    implicitHeight: 212
    padding: 0
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    background: Rectangle {
        radius: Theme.surfaceRadius
        color: card.selected ? Theme.raised : (card.hovered ? Theme.raisedHover : Theme.panel)
        border.width: card.selected ? 2 : 1
        border.color: card.selected ? Theme.light : Theme.line
    }

    contentItem: Item {
        LightBar {
            anchors {
                left: parent.left
                leftMargin: 14
                top: parent.top
                topMargin: 24
            }
            height: parent.height - 48
            color: card.lampState === "rest" ? Theme.rest : Theme.light
            lit: card.lampState !== "off"
        }

        Item {
            id: photoBox
            anchors {
                left: parent.left
                leftMargin: 30
                top: parent.top
                bottom: parent.bottom
                margins: 16
            }
            width: 116

            Image {
                anchors.centerIn: parent
                // The PS5 stands upright, the PS4 lies flat
                width: card.isPs5 ? 70 : 116
                height: card.isPs5 ? parent.height : 80
                fillMode: Image.PreserveAspectFit
                source: card.isPs5 ? "qrc:/icons/ui/console-ps5.png" : "qrc:/icons/ui/console-ps4.png"
                smooth: true
                mipmap: true
                opacity: card.lampState === "off" && !card.viaPsn ? 0.5 : 1.0
            }
        }

        ColumnLayout {
            anchors {
                left: photoBox.right
                leftMargin: 14
                right: parent.right
                rightMargin: 16
                top: parent.top
                topMargin: 14
                bottom: parent.bottom
                bottomMargin: 14
            }
            spacing: 4

            Label {
                Layout.fillWidth: true
                text: card.title
                elide: Text.ElideRight
                font.family: Theme.displayFont
                font.pixelSize: 24
                font.weight: Font.DemiBold
            }

            // Registration badge
            Rectangle {
                Layout.topMargin: 2
                implicitWidth: badge.implicitWidth + 20
                implicitHeight: 26
                radius: 13
                color: card.isRegistered ? Qt.alpha(Theme.success, 0.16) : "transparent"
                border.width: 1
                border.color: card.isRegistered ? Qt.alpha(Theme.success, 0.7) : Theme.muted

                Text {
                    id: badge
                    anchors.centerIn: parent
                    text: card.isRegistered ? "✓  " + qsTr("Registered") : qsTr("Not registered")
                    color: card.isRegistered ? Theme.success : Theme.ink
                    font.family: Theme.textFont
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
            }

            RowLayout {
                Layout.topMargin: 6
                spacing: 8
                Rectangle {
                    implicitWidth: 8
                    implicitHeight: 8
                    radius: 4
                    color: card.lampState === "rest" ? Theme.rest : (card.lampState === "on" ? Theme.light : Theme.off)
                }
                Label {
                    Layout.fillWidth: true
                    text: card.console_.discovered && card.console_.app
                          ? qsTr("%1, playing %2").arg(card.stateText).arg(card.console_.app) : card.stateText
                    elide: Text.ElideRight
                    font.pixelSize: Theme.smallText
                }
            }

            Label {
                Layout.fillWidth: true
                text: card.details
                elide: Text.ElideRight
                color: Theme.muted
                font.pixelSize: 13
            }

            // Known to your PSN account: no code to type
            Label {
                Layout.fillWidth: true
                visible: !card.isRegistered && !!card.console_.duid
                text: qsTr("On your PSN account: no code needed")
                elide: Text.ElideRight
                color: Theme.light
                font.pixelSize: 13
            }

            Item { Layout.fillHeight: true }

            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                C.Button {
                    Layout.preferredWidth: 100
                    implicitHeight: 40
                    primary: card.isRegistered || card.selected
                    text: card.isRegistered ? qsTr("Play") : qsTr("Register")
                    focusPolicy: Qt.NoFocus
                    onClicked: card.primaryAction()
                }
                C.Button {
                    implicitHeight: 40
                    implicitWidth: implicitContentWidth + leftPadding + rightPadding
                    leftPadding: 10
                    rightPadding: 10
                    visible: card.canWake
                    text: qsTr("Wake")
                    focusPolicy: Qt.NoFocus
                    onClicked: card.wakeRequested()
                }
                Item { Layout.fillWidth: true }
                C.Button {
                    implicitHeight: 40
                    implicitWidth: implicitContentWidth + leftPadding + rightPadding
                    leftPadding: 10
                    rightPadding: 10
                    flat: true
                    visible: card.isRegistered
                    text: qsTr("PIN")
                    focusPolicy: Qt.NoFocus
                    onClicked: card.pinRequested()
                }
                C.Button {
                    implicitHeight: 40
                    implicitWidth: implicitContentWidth + leftPadding + rightPadding
                    leftPadding: 10
                    rightPadding: 10
                    flat: true
                    visible: card.canRemove
                    text: card.console_.manual ? qsTr("Delete") : qsTr("Hide")
                    focusPolicy: Qt.NoFocus
                    onClicked: card.removeRequested()
                }
            }
        }
    }
}
