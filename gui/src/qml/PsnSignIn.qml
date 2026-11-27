import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

import "controls" as C

// Signing in to PSN, from one button, in the user's own browser. The owner
// exchanges the address received and reports back through succeeded() or failed().
Item {
    id: signIn

    // "ready", "waiting", "working", "done" or "failed"
    property string phase: "ready"
    property string problem: ""
    signal redirectReceived(string url)
    signal finished()

    function start() {
        problem = "";
        pasted.text = "";
        Chiaki.startPsnSignIn();
        phase = "waiting";
    }

    function receive(url) {
        phase = "working";
        redirectReceived(url);
    }

    function succeeded() {
        phase = "done";
    }

    function failed(message) {
        problem = message;
        phase = "failed";
    }

    function focusMain() {
        mainButton.forceActiveFocus(Qt.TabFocusReason);
    }

    onPhaseChanged: Qt.callLater(() => { if (mainButton.visible) focusMain(); })
    Component.onDestruction: Chiaki.cancelPsnSignIn()

    Connections {
        target: Chiaki

        function onPsnSignInCaptured(url) {
            if (signIn.phase === "waiting")
                signIn.receive(url.toString());
        }

        function onPsnSignInStopped(reason) {
            if (signIn.phase === "waiting")
                signIn.failed(reason);
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 560)
        spacing: 16

        LightBar {
            Layout.alignment: Qt.AlignHCenter
            horizontal: true
            breathing: signIn.phase === "waiting" || signIn.phase === "working"
            color: signIn.phase === "failed" ? Theme.rest : Theme.light
        }

        Label {
            Layout.fillWidth: true
            Layout.topMargin: 8
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            font.family: Theme.displayFont
            font.pixelSize: Theme.titleText
            text: {
                switch (signIn.phase) {
                case "waiting": return qsTr("Sign in in your browser");
                case "working": return qsTr("Connecting your account");
                case "done": return Chiaki.psnOnlineId && !Chiaki.settings.streamerMode
                    ? qsTr("Signed in as %1").arg(Chiaki.psnOnlineId) : qsTr("You're signed in");
                case "failed": return qsTr("Sign-in didn't finish");
                default: return qsTr("Sign in to PlayStation Network");
                }
            }
        }

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: Theme.muted
            text: {
                switch (signIn.phase) {
                case "waiting":
                    return qsTr("When the page only says \"redirect\", Riflesso picks it up by itself. If nothing happens after a few seconds, copy the page's address: Ctrl+L, then Ctrl+C.");
                case "working":
                    return qsTr("This takes a few seconds.");
                case "done":
                    return qsTr("Automatic registration and playing away from home are now available. You can close the browser tab.");
                case "failed":
                    return signIn.problem;
                default:
                    return qsTr("The sign-in page opens in your usual browser. Your password goes only to Sony. While you sign in, Riflesso looks for the final \"redirect\" address in the browser's address bar and in the clipboard.");
                }
            }
        }

        // Only if neither way picked it up
        RowLayout {
            Layout.fillWidth: true
            visible: signIn.phase === "waiting"
            spacing: 10

            C.TextField {
                id: pasted
                Layout.fillWidth: true
                placeholderText: qsTr("Or paste the address here")
                echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
            }
            C.Button {
                text: qsTr("Continue")
                enabled: pasted.text.trim().length > 0
                onClicked: {
                    const address = pasted.text.trim();
                    if (Chiaki.checkPsnRedirectURL(address)) {
                        Chiaki.cancelPsnSignIn();
                        signIn.receive(address);
                    } else {
                        signIn.problem = qsTr("That isn't the address of the \"redirect\" page.");
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: signIn.phase === "waiting" && signIn.problem.length > 0
            color: Theme.rest
            text: signIn.problem
        }

        C.Button {
            id: mainButton
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 8
            Layout.preferredWidth: 300
            Layout.preferredHeight: 54
            primary: true
            firstInFocusChain: true
            lastInFocusChain: signIn.phase !== "waiting"
            font.family: Theme.displayFont
            font.pixelSize: 20
            visible: signIn.phase !== "working"
            text: {
                switch (signIn.phase) {
                case "waiting": return qsTr("Open the page again");
                case "done": return qsTr("Done");
                case "failed": return qsTr("Try again");
                default: return qsTr("Sign in with PlayStation");
                }
            }
            onClicked: {
                if (signIn.phase === "done")
                    signIn.finished();
                else
                    signIn.start();
            }
        }
    }
}
