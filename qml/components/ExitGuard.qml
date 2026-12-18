import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Blissmont.Shell

// components/ExitGuard.qml — the ONE way out of the shell (brief §D).
//
// Ruled: any cashier may leave, no PIN. What is guarded is not WHO leaves but WHAT is left
// behind:
//   · A bill in progress blocks it. A half-rung bill is not state the next person can pick up
//     — it is not held, it is not voided, it is not on paper — so the shell refuses and says
//     the two things that resolve it: "Hold or void the bill first."
//   · With no bill, it still CONFIRMS. Closing the till is cheap to do and slow to undo (the
//     shell takes a few seconds to come back up with a customer waiting), which is exactly the
//     shape of an action that earns a confirmation.
//   · It closes the SHELL only. The shift stays open and the engine keeps running, so the next
//     cashier finds the till as it was left — the dialog says so, because "Exit" on a POS
//     reasonably reads as "end my shift" and here it does not.
//
// It exists as a component, rather than as a branch inside BillingScreen, for the rule the
// brief is most specific about: the window's own close button (× / Alt+F4) must go through the
// SAME gate. One object, two entry points, no second path that skips the bill check.
Item {
    id: guard
    anchors.fill: parent
    visible: confirming
    // Above everything a sale can put on screen, below the auth-failure banner (z 300): a
    // terminal that is not authorised has nothing to confirm.
    z: 250

    // The bill's state, host-bound: true when the cart holds at least one line (item OR sundry).
    property bool billHasLines: false
    // Who is at the till and which shift stays open, for the exit record.
    property string cashierName: ""
    property string shiftId: ""

    readonly property bool canExit: !guard.billHasLines
    readonly property string refusalReason: guard.billHasLines
                                            ? qsTr("Hold or void the bill first")
                                            : ""
    property bool confirming: false

    // Raised instead of exiting when a bill is open; the host shows it on the status line.
    signal refused(string reason)
    // The cashier confirmed: the host records the exit and closes the window.
    signal accepted()

    // Where the keyboard was when the exit was asked for — the scan field, nearly always. A
    // cashier who stays must be able to go straight back to scanning, so it is handed back.
    property Item returnFocusTo: null

    // The single entry point. Both the Tasks → Exit item and the window's close request call
    // this and nothing else.
    function request() {
        if (!guard.canExit) {
            guard.refused(guard.refusalReason)
            return
        }
        guard.returnFocusTo = guard.Window.activeFocusItem
        guard.confirming = true
        guard.takeKeyboard()
        // One of the two entry points is a MENU item, and a Menu restores focus to the button
        // that opened it as it closes — after this call. Without the second, deferred grab the
        // card loses the keyboard it just took, and Esc (which the card itself offers) is
        // delivered to the Tasks button instead and does nothing at all. Found on the till.
        Qt.callLater(guard.takeKeyboard)
    }
    function takeKeyboard() { if (guard.confirming) card.forceActiveFocus() }
    function release() {
        guard.confirming = false
        if (guard.returnFocusTo) {
            guard.returnFocusTo.forceActiveFocus()
            guard.returnFocusTo = null
        }
    }
    function cancel() { guard.release() }
    function confirm() { guard.release(); guard.accepted() }

    // Dim backdrop. Modal: a tap on the scrim cancels, as on the other card overlays.
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: 0.5
        TapHandler { onTapped: guard.cancel() }
    }

    Rectangle {
        id: card
        objectName: "exit-confirm-card"
        anchors.centerIn: parent
        width: Math.min(parent.width * 0.5, 440)
        implicitHeight: cardCol.implicitHeight + 2 * Theme.pad
        radius: Theme.radius
        color: Theme.surface
        border.width: 1
        border.color: Theme.border
        focus: guard.confirming

        TapHandler {}   // block backdrop taps from passing through the card

        ColumnLayout {
            id: cardCol
            anchors.fill: parent
            anchors.margins: Theme.pad
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.unit
                Icon { name: "exit"; color: Theme.text; size: Theme.fontLarge }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Close the till?")
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontLarge
                    font.bold: true
                }
            }

            // The sentence that stops this reading as "end my shift".
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("The shift stays open and the engine keeps running. Only this screen closes.")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceXs
                spacing: Theme.gap

                Button {
                    id: cancelBtn
                    objectName: "exit-cancel"
                    Layout.preferredWidth: 150
                    text: qsTr("Stay  (Esc)")
                    onClicked: guard.cancel()
                    contentItem: Text {
                        text: cancelBtn.text
                        color: Theme.text
                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        implicitHeight: Theme.actionButton
                        radius: Theme.radius
                        color: cancelBtn.down ? Theme.controlPressed
                               : (cancelBtn.hovered ? Theme.controlHover : Theme.control)
                        border.width: 1
                        border.color: cancelBtn.hovered ? Theme.accent : Theme.border
                    }
                }
                Item { Layout.fillWidth: true }
                Button {
                    id: exitBtn
                    objectName: "exit-confirm"
                    Layout.preferredWidth: 170
                    text: qsTr("Exit")
                    onClicked: guard.confirm()
                    contentItem: Text {
                        text: exitBtn.text
                        color: Theme.selectionText
                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        implicitHeight: Theme.actionButton
                        radius: Theme.radius
                        color: exitBtn.down ? Qt.darker(Theme.danger, 1.25)
                               : (exitBtn.hovered ? Qt.lighter(Theme.danger, 1.08) : Theme.danger)
                    }
                }
            }
        }

    }

    // Esc stays, Enter leaves — and the card takes the keyboard when it opens so both work
    // with no pointer. Esc is the default: the dialog's job is to make leaving deliberate.
    // Handled on the GUARD, not only on the card, so a key that reaches the overlay at all is
    // acted on whichever of its items holds the focus.
    Keys.onEscapePressed: (e) => { guard.cancel(); e.accepted = true }
    Keys.onReturnPressed: (e) => { guard.confirm(); e.accepted = true }
    Keys.onEnterPressed:  (e) => { guard.confirm(); e.accepted = true }
}
