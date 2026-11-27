import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

// A titled group of consoles, laid out as a grid of cards
ColumnLayout {
    id: section
    property string title
    property string explanation
    // Entries {host, index, position}: index in Chiaki.hosts, position in the page
    property var entries: []
    property int selectedPosition: -1
    property int columns: 1
    // Set by the page: deriving it from this section's own width would be circular
    property real cardWidth: 460
    signal activated(var entry)
    signal wakeRequested(var entry)
    signal pinRequested(var entry)
    signal removeRequested(var entry)
    signal chosen(int position)
    // The selected card, so the page can scroll to it
    signal reveal(Item card)

    spacing: 10

    RowLayout {
        spacing: 10
        Label {
            text: section.title
            font.family: Theme.displayFont
            font.pixelSize: Theme.headingText
            font.weight: Font.DemiBold
        }
        Rectangle {
            implicitWidth: Math.max(26, count.implicitWidth + 14)
            implicitHeight: 22
            radius: 11
            color: Theme.raised
            Text {
                id: count
                anchors.centerIn: parent
                text: section.entries.length
                color: Theme.ink
                font.family: Theme.textFont
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
        }
    }

    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: section.explanation
        wrapMode: Text.WordWrap
        color: Theme.muted
        font.pixelSize: Theme.smallText
    }

    GridLayout {
        id: grid
        columns: section.columns
        columnSpacing: 14
        rowSpacing: 14

        Repeater {
            model: section.entries
            delegate: ConsoleCard {
                id: card
                required property var modelData
                Layout.minimumWidth: section.cardWidth
                Layout.preferredWidth: section.cardWidth
                Layout.maximumWidth: section.cardWidth
                console_: modelData.host
                selected: modelData.position === section.selectedPosition
                onSelectedChanged: if (selected) section.reveal(card)
                onClicked: section.chosen(modelData.position)
                onPrimaryAction: section.activated(modelData)
                onWakeRequested: section.wakeRequested(modelData)
                onPinRequested: section.pinRequested(modelData)
                onRemoveRequested: section.removeRequested(modelData)
            }
        }
    }
}
