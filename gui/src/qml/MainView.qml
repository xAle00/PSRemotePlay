import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material

import org.streetpea.chiaking

import "controls" as C

Pane {
    padding: 0
    id: consolePane
    StackView.onActivated: {
        forceActiveFocus(Qt.TabFocusReason);
        if(!Chiaki.autoConnect && !root.initialAsk && !Chiaki.window.directStream)
        {
            root.initialAsk = true;
            if(Chiaki.settings.addSteamShortcutAsk && (typeof Chiaki.createSteamShortcut === "function"))
                root.showRemindDialog(qsTr("Official Steam artwork + controller layout"), qsTr("Would you like to either create a new non-Steam game for Riflesso\nor update an existing non-Steam game with the official artwork and controller layout?") + "\n\n" + qsTr("(Note: If you select no now and want to do this later, click the button or press R3 from the main menu.)"), false, () => root.showSteamShortcutDialog(true));
            else if(Chiaki.settings.remotePlayAsk)
            {
                if(!Chiaki.settings.psnRefreshToken || !Chiaki.settings.psnAuthToken || !Chiaki.settings.psnAuthTokenExpiry || !Chiaki.settings.psnAccountId)
                    root.showRemindDialog(qsTr("Remote Play via PSN"), qsTr("Would you like to connect to PSN?\nThis enables:\n- Automatic registration\n- Playing outside of your home network without port forwarding?") + "\n\n" + qsTr("(Note: If you select no now and want to do this later, go to the Config section of the settings.)"), true, () => root.showPSNTokenDialog(false));
                else
                    Chiaki.settings.remotePlayAsk = false;
            }
        }
    }
    property string navSection: "home"

    // Visible consoles in the order they're shown: registered first
    readonly property var entries: {
        let mine = [];
        let found = [];
        const hosts = Chiaki.hosts;
        for (let i = 0; i < hosts.length; ++i) {
            if (!hosts[i].display)
                continue;
            (hosts[i].registered ? mine : found).push({host: hosts[i], index: i});
        }
        const all = mine.concat(found);
        for (let p = 0; p < all.length; ++p)
            all[p].position = p;
        return all;
    }
    readonly property var registeredEntries: entries.filter(e => !!e.host.registered)
    readonly property var otherEntries: entries.filter(e => !e.host.registered)
    // The selected console is remembered by identity: discovery reorders the list
    property string selectedKey: ""
    readonly property int selectedPosition: {
        for (let p = 0; p < entries.length; ++p) {
            if (keyOf(entries[p].host) === selectedKey)
                return p;
        }
        return entries.length ? 0 : -1;
    }
    readonly property var selected: selectedPosition >= 0 ? entries[selectedPosition] : null
    // A card needs about 440 px to fit its photo and all its buttons
    readonly property int columns: Math.max(1, Math.floor((width - 2 * Theme.pagePadding + 14) / 454))

    function keyOf(host) {
        return host.mac || host.duid || host.address || host.name || "";
    }

    function select(position) {
        if (position >= 0 && position < entries.length)
            selectedKey = keyOf(entries[position].host);
    }

    // Move through the cards, wrapping around
    function selectStep(step) {
        if (entries.length)
            select((selectedPosition + step + entries.length * 2) % entries.length);
    }

    // Play for a registered console, register otherwise: the backend decides
    function connectEntry(entry) {
        if (!entry)
            return;
        if (entry.host.discovered)
            Chiaki.connectToHost(entry.index, entry.host.name);
        else
            Chiaki.connectToHost(entry.index);
    }

    function wakeEntry(entry) {
        if (entry && !entry.host.discovered && !entry.host.duid)
            Chiaki.wakeUpHost(entry.index);
    }

    function removeEntry(entry) {
        if (!entry)
            return;
        const index = entry.index;
        const host = entry.host;
        if (host.manual)
            root.showConfirmDialog(qsTr("Delete Console"), qsTr("Are you sure you want to delete this console?"), () => {Chiaki.deleteHost(index)});
        else if (host.discovered && !host.registered)
            root.showConfirmDialog(qsTr("Hide Console"), qsTr("Are you sure you want to hide this console?") + "\n\n" + qsTr("Note: You can unhide from the Consoles section of the Settings under Hidden Consoles"), () => Chiaki.hideHost(host.mac, host.name));
    }

    function pinEntry(entry) {
        if (entry)
            root.showConsolePinDialog(entry.index);
    }

    function presetName(preset) {
        const names = [qsTr("Fast"), qsTr("Default"), qsTr("High quality"),
                       qsTr("Spatial upscaling"), qsTr("Advanced upscaling"), qsTr("Custom")];
        return names[preset] || qsTr("High quality");
    }

    function reveal(card) {
        const top = card.mapToItem(library, 0, 0).y;
        if (top < scroller.contentY)
            scroller.contentY = Math.max(0, top - 56);
        else if (top + card.height > scroller.contentY + scroller.height)
            scroller.contentY = top + card.height - scroller.height + 4;
    }

    Keys.onUpPressed: selectStep(-columns)
    Keys.onDownPressed: selectStep(columns)
    Keys.onLeftPressed: selectStep(-1)
    Keys.onRightPressed: selectStep(1)
    Keys.onMenuPressed: root.showSettingsDialog()
    Keys.onReturnPressed: connectEntry(selected)
    Keys.onYesPressed: wakeEntry(selected)
    Keys.onNoPressed: removeEntry(selected)
    Keys.onEscapePressed: root.showConfirmDialog(qsTr("Quit"), qsTr("Are you sure you want to quit?"), () => Qt.quit())
    Keys.onPressed: (event) => {
        if (event.modifiers)
            return;
        switch (event.key) {
        case Qt.Key_PageUp:
            if (selected && selected.host.registered)
                pinEntry(selected);
            event.accepted = true;
            break;
        case Qt.Key_PageDown:
            if (Chiaki.settings.psnAuthToken) Chiaki.refreshPsnToken();
            event.accepted = true;
            break;
        case Qt.Key_F1:
            if (typeof Chiaki.createSteamShortcut === "function") root.showSteamShortcutDialog(false);
            event.accepted = true;
            break;
        case Qt.Key_F2:
            root.showManualHostDialog();
            event.accepted = true;
            break;
        }
    }

    background: Rectangle { color: Theme.dusk }

    ColumnLayout {
        anchors {
            fill: parent
            leftMargin: Theme.pagePadding
            rightMargin: Theme.pagePadding
            topMargin: 18
            bottomMargin: 10
        }
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: qsTr("My consoles")
                elide: Text.ElideRight
                font.family: Theme.displayFont
                font.pixelSize: Theme.titleText + 4
                font.weight: Font.DemiBold
            }

            C.Button {
                flat: true
                text: qsTr("Refresh PSN")
                focusPolicy: Qt.NoFocus
                onClicked: Chiaki.refreshPsnToken();
                visible: !!Chiaki.settings.psnAuthToken
            }

            C.Button {
                flat: true
                text: qsTr("Steam shortcut")
                focusPolicy: Qt.NoFocus
                onClicked: root.showSteamShortcutDialog(false)
                visible: typeof Chiaki.createSteamShortcut === "function"
            }

            C.Button {
                text: qsTr("Add console")
                focusPolicy: Qt.NoFocus
                onClicked: root.showManualHostDialog()
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

        Flickable {
            id: scroller
            anchors.fill: parent
            clip: true
            onContentHeightChanged: returnToBounds()
            contentWidth: width
            contentHeight: library.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: C.SlimScrollBar {
                visible: scroller.contentHeight > scroller.height
            }

            ColumnLayout {
                id: library
                // Cards don't stretch across very wide windows; the margin is the scroll bar's
                width: Math.min(scroller.width - 12, consolePane.columns * 480 + (consolePane.columns - 1) * 14)
                readonly property real cardWidth: Math.floor((width - (consolePane.columns - 1) * 14) / consolePane.columns)
                spacing: 28

                ConsoleSection {
                    Layout.fillWidth: true
                    visible: consolePane.entries.length > 0
                    title: qsTr("Your consoles")
                    explanation: consolePane.registeredEntries.length > 0 ? qsTr("Registered and ready to play.")
                                 : qsTr("None yet. Register a console below to add it here.")
                    entries: consolePane.registeredEntries
                    selectedPosition: consolePane.selectedPosition
                    columns: consolePane.columns
                    cardWidth: library.cardWidth
                    onChosen: position => consolePane.select(position)
                    onActivated: entry => consolePane.connectEntry(entry)
                    onWakeRequested: entry => consolePane.wakeEntry(entry)
                    onPinRequested: entry => consolePane.pinEntry(entry)
                    onRemoveRequested: entry => consolePane.removeEntry(entry)
                    onReveal: card => Qt.callLater(consolePane.reveal, card)
                }

                ConsoleSection {
                    Layout.fillWidth: true
                    visible: consolePane.otherEntries.length > 0
                    title: qsTr("Not registered yet")
                    explanation: qsTr("Found on your network or added by address. Register one to be able to play on it.")
                    entries: consolePane.otherEntries
                    selectedPosition: consolePane.selectedPosition
                    columns: consolePane.columns
                    cardWidth: library.cardWidth
                    onChosen: position => consolePane.select(position)
                    onActivated: entry => consolePane.connectEntry(entry)
                    onWakeRequested: entry => consolePane.wakeEntry(entry)
                    onPinRequested: entry => consolePane.pinEntry(entry)
                    onRemoveRequested: entry => consolePane.removeEntry(entry)
                    onReveal: card => Qt.callLater(consolePane.reveal, card)
                }
            }

        }

            // Nothing to show yet
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width, 520)
                visible: consolePane.entries.length === 0
                spacing: 14

                LightBar {
                    Layout.alignment: Qt.AlignHCenter
                    horizontal: true
                    breathing: Chiaki.discoveryEnabled
                    lit: Chiaki.discoveryEnabled
                }

                Label {
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    horizontalAlignment: Text.AlignHCenter
                    text: Chiaki.discoveryEnabled ? qsTr("Looking for your PlayStation") : qsTr("No consoles yet")
                    font.family: Theme.displayFont
                    font.pixelSize: Theme.titleText
                    wrapMode: Text.WordWrap
                }

                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Turn the console on or leave it in rest mode, on the same network as this PC. If it doesn't appear, add it by its address.")
                    color: Theme.muted
                    wrapMode: Text.WordWrap
                }

                C.Button {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 8
                    primary: true
                    text: qsTr("Add console")
                    focusPolicy: Qt.NoFocus
                    onClicked: root.showManualHostDialog()
                }
            }
        }

        // The picture you'll get, one click from changing it
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            QualityChip {
                label: qsTr("Image quality")
                value: consolePane.presetName(Chiaki.settings.videoPreset)
                onClicked: root.openSection(1)
            }

            QualityChip {
                label: qsTr("Frame generation")
                value: Chiaki.settings.frameGeneration ? qsTr("2x on") : qsTr("Off")
                active: !!Chiaki.settings.frameGeneration
                onClicked: root.openSection(1)
            }

            QualityChip {
                label: qsTr("Network search")
                value: Chiaki.discoveryEnabled ? qsTr("On") : qsTr("Off")
                active: Chiaki.discoveryEnabled
                onClicked: Chiaki.discoveryEnabled = !Chiaki.discoveryEnabled
            }

            Item { Layout.fillWidth: true }

            // Credits: the fork's origin and the photo licences
            Label {
                Layout.maximumWidth: 430
                visible: consolePane.width >= 980
                horizontalAlignment: Text.AlignRight
                wrapMode: Text.WordWrap
                text: qsTr("Riflesso %1, based on chiaki-ng (AGPL-3.0)").arg(Qt.application.version)
                      + "\n" + qsTr("Photos, cropped: PS5 by Soberian and Osh33m (CC BY-SA 4.0), PS4 by Evan-Amos (public domain), Wikimedia Commons")
                color: Theme.faint
                font.pixelSize: 11
            }
        }

        // Controller legend
        Flow {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            clip: true
            spacing: 20

            PadHint { source: root.controllerButton("cross"); text: qsTr("Play or register") }
            PadHint { source: root.controllerButton("pyramid"); text: qsTr("Wake up") }
            PadHint { source: root.controllerButton("box"); text: qsTr("Hide or delete") }
            PadHint { source: "qrc:/icons/l1.svg"; text: qsTr("Console PIN") }
            PadHint { source: "qrc:/icons/r3.svg"; text: qsTr("Add console") }
            PadHint { source: "qrc:/icons/options-light.svg"; text: qsTr("Settings") }
        }
    }
}
