import QtCore
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs

import org.streetpea.chiaking

import "controls" as C

// PSN accounts: the saved ones, which is in use, and adding another
DialogView {
    id: dialog
    property var expired
    property bool signingIn: false
    // Which tile the page describes; choosing one doesn't switch to it. The
    // position after the last account is the "Add account" tile.
    property int selectedIndex: 0
    property bool signingInAgain: false
    property string notice: ""
    readonly property var accounts: Chiaki.psnAccounts
    readonly property bool addSelected: selectedIndex >= accounts.length
    readonly property var selected: addSelected || selectedIndex < 0 ? null : accounts[selectedIndex]
    readonly property bool hideNames: !!Chiaki.settings.streamerMode

    navSection: "account"
    title: {
        if (!signingIn)
            return qsTr("Accounts");
        if (signingInAgain || expired)
            return qsTr("Sign in again");
        return accounts.length > 0 ? qsTr("Add an account") : qsTr("PlayStation Network");
    }
    header: expired ? qsTr("Your PSN sign-in expired") : ""
    buttonVisible: false

    function nameOf(account, index) {
        if (!account)
            return "";
        if (hideNames)
            return qsTr("Account %1").arg(index + 1);
        return account.onlineId || qsTr("PSN account %1").arg(index + 1);
    }

    function statusOf(account) {
        if (!account)
            return "";
        if (account.needsSignIn)
            return qsTr("Sign in needed");
        return account.active ? qsTr("In use") : qsTr("Saved");
    }

    function selectActive() {
        for (let i = 0; i < accounts.length; ++i) {
            if (accounts[i].active) {
                selectedIndex = i;
                return;
            }
        }
        selectedIndex = 0;
    }

    function startSignIn(again) {
        notice = "";
        signingInAgain = !!again;
        signingIn = true;
        Chiaki.settings.remotePlayAsk = true;
        signIn.phase = "ready";
        Qt.callLater(signIn.focusMain);
    }

    function showAccounts() {
        Chiaki.cancelPsnSignIn();
        signingIn = false;
        selectActive();
        Qt.callLater(() => primaryButton.forceActiveFocus(Qt.TabFocusReason));
    }

    // Left and right walk the tiles, like the consoles on the home page
    function step(delta) {
        if (!signingIn && accounts.length > 0) {
            const count = accounts.length + 1;
            selectedIndex = (selectedIndex + delta + count) % count;
            notice = "";
        }
    }

    Component.onCompleted: {
        signingIn = accounts.length === 0 || !!expired;
        selectActive();
    }

    StackView.onActivated: {
        if (signingIn) {
            Chiaki.settings.remotePlayAsk = true;
            // After DialogView has had its own go at placing the focus
            Qt.callLater(signIn.focusMain);
        } else {
            Qt.callLater(() => primaryButton.forceActiveFocus(Qt.TabFocusReason));
        }
    }

    Item {
        Keys.onLeftPressed: dialog.step(-1)
        Keys.onRightPressed: dialog.step(1)

        FileDialog {
            id: pictureDialog
            property string accountId
            title: qsTr("Choose a picture")
            currentFolder: StandardPaths.standardLocations(StandardPaths.PicturesLocation)[0]
            nameFilters: [qsTr("Pictures (*.png *.jpg *.jpeg *.bmp *.webp)")]
            onAccepted: dialog.notice = Chiaki.psnSetPicture(accountId, selectedFile)
        }

        // ---- Signing in
        Item {
            anchors.fill: parent
            visible: dialog.signingIn

            PsnSignIn {
                id: signIn
                anchors.fill: parent
                onRedirectReceived: (url) => {
                    Chiaki.initPsnAuth(url, function(message, ok, done) {
                        if (!done)
                            return;
                        if (ok) {
                            Chiaki.settings.remotePlayAsk = false;
                            signIn.succeeded();
                        } else {
                            signIn.failed(message);
                        }
                    });
                }
                onFinished: {
                    dialog.expired = false;
                    dialog.showAccounts();
                }
            }

            C.Button {
                anchors {
                    horizontalCenter: parent.horizontalCenter
                    bottom: parent.bottom
                    bottomMargin: 24
                }
                flat: true
                visible: dialog.accounts.length > 0 && signIn.phase !== "working" && signIn.phase !== "done"
                text: qsTr("Back to accounts")
                focusPolicy: Qt.NoFocus
                onClicked: dialog.showAccounts()
            }
        }

        // ---- The saved accounts
        ColumnLayout {
            anchors {
                fill: parent
                leftMargin: Theme.pagePadding
                rightMargin: Theme.pagePadding
                topMargin: 16
                bottomMargin: 16
            }
            visible: !dialog.signingIn
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 16

                Label {
                    Layout.fillWidth: true
                    text: dialog.addSelected ? qsTr("Another account") : dialog.nameOf(dialog.selected, dialog.selectedIndex)
                    elide: Text.ElideRight
                    font.family: Theme.displayFont
                    font.pixelSize: 38
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    visible: !dialog.addSelected
                    implicitWidth: pill.implicitWidth + 32
                    implicitHeight: 36
                    radius: 18
                    color: Theme.panel
                    Row {
                        id: pill
                        anchors.centerIn: parent
                        spacing: 10
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 9
                            height: 9
                            radius: 4.5
                            color: accountStage.stateColor
                        }
                        Text {
                            text: dialog.statusOf(dialog.selected)
                            color: Theme.ink
                            font.family: Theme.textFont
                            font.pixelSize: Theme.smallText
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }

            AccountStage {
                id: accountStage
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 110
                name: dialog.hideNames ? "" : (dialog.selected ? dialog.selected.onlineId : "")
                picture: !dialog.hideNames && dialog.selected ? dialog.selected.picture : ""
                inUse: !!dialog.selected && dialog.selected.active
                attention: !!dialog.selected && dialog.selected.needsSignIn
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: dialog.notice ? Theme.rest : Theme.muted
                font.pixelSize: Theme.smallText
                text: {
                    if (dialog.notice)
                        return dialog.notice;
                    if (!dialog.selected)
                        return qsTr("Sign in with one more PlayStation account. The ones you've saved stay here.");
                    if (dialog.selected.needsSignIn)
                        return qsTr("Sony no longer accepts this sign-in. Sign in again to use the account.");
                    if (dialog.selected.active)
                        return qsTr("Consoles on this account can register automatically and be reached away from home.");
                    return qsTr("Switch to this account to see its consoles. Registered consoles stay on this PC.");
                }
            }

            // What can be done with the selected account
            Flow {
                Layout.fillWidth: true
                spacing: 10

                C.Button {
                    id: primaryButton
                    width: 230
                    height: 48
                    primary: true
                    firstInFocusChain: true
                    text: {
                        if (!dialog.selected)
                            return qsTr("Add account");
                        if (dialog.selected.needsSignIn)
                            return qsTr("Sign in again");
                        return dialog.selected.active ? qsTr("Go to consoles") : qsTr("Use this account");
                    }
                    lastInFocusChain: !dialog.selected
                    onClicked: {
                        if (!dialog.selected)
                            dialog.startSignIn(false);
                        else if (dialog.selected.needsSignIn)
                            dialog.startSignIn(true);
                        else if (dialog.selected.active)
                            root.showMainView();
                        else
                            dialog.notice = Chiaki.psnSwitchAccount(dialog.selected.id);
                    }
                }

                C.Button {
                    height: 48
                    visible: !!dialog.selected
                    text: qsTr("Change picture")
                    onClicked: {
                        pictureDialog.accountId = dialog.selected.id;
                        pictureDialog.open();
                    }
                }

                C.Button {
                    height: 48
                    flat: true
                    visible: !!dialog.selected && dialog.selected.ownPicture
                    text: qsTr("Remove picture")
                    onClicked: Chiaki.psnClearPicture(dialog.selected.id)
                }

                C.Button {
                    height: 48
                    flat: true
                    // The account ID is what manual registration asks for
                    visible: !!dialog.selected
                    text: qsTr("Copy account ID")
                    onClicked: {
                        Chiaki.psnCopyText(dialog.selected.id);
                        dialog.notice = qsTr("Account ID copied.");
                    }
                }

                C.Button {
                    height: 48
                    flat: true
                    lastInFocusChain: true
                    visible: !!dialog.selected
                    text: qsTr("Sign out and remove")
                    onClicked: {
                        const id = dialog.selected.id;
                        const name = dialog.nameOf(dialog.selected, dialog.selectedIndex);
                        root.showConfirmDialog(qsTr("Remove account"),
                            qsTr("Sign out of %1 and remove it from this PC?").arg(name), () => {
                                dialog.notice = Chiaki.psnRemoveAccount(id);
                                dialog.selectActive();
                                if (dialog.accounts.length === 0)
                                    dialog.startSignIn(false);
                            });
                    }
                }
            }

            ListView {
                id: strip
                function reveal() {
                    if (dialog.addSelected)
                        positionViewAtEnd();
                    else
                        positionViewAtIndex(dialog.selectedIndex, ListView.Contain);
                }
                onWidthChanged: Qt.callLater(reveal)
                Connections {
                    target: dialog
                    function onSelectedIndexChanged() {
                        Qt.callLater(strip.reveal);
                    }
                }
                Layout.fillWidth: true
                Layout.preferredHeight: 72
                orientation: ListView.Horizontal
                spacing: 12
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: dialog.accounts
                currentIndex: dialog.selectedIndex
                delegate: AccountTile {
                    required property var modelData
                    required property int index
                    title: dialog.nameOf(modelData, index)
                    status: dialog.statusOf(modelData)
                    picture: dialog.hideNames ? "" : modelData.picture
                    inUse: modelData.active
                    attention: modelData.needsSignIn
                    selected: index === dialog.selectedIndex
                    onClicked: {
                        dialog.selectedIndex = index;
                        dialog.notice = "";
                    }
                }
                footer: Item {
                    width: addTile.width + (dialog.accounts.length > 0 ? 12 : 0)
                    height: addTile.height
                    AccountTile {
                        id: addTile
                        anchors.right: parent.right
                        isAdd: true
                        title: qsTr("Add account")
                        selected: dialog.addSelected
                        onClicked: dialog.startSignIn(false)
                    }
                }
            }

            RowLayout {
                spacing: 8
                visible: dialog.accounts.length > 0
                Label {
                    text: qsTr("Left and right choose a tile.")
                    color: Theme.faint
                    font.pixelSize: 12
                }
            }
        }
    }
}
