pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Blissmont.Shell

// panels/HistoryPanel.qml — the history context (UX §10), swapped into ItemPanel on F11.
// Recent-list-first with search: opening recalls the most recent finalized bills; arrow + Enter
// on a row reprints it instantly (DUPLICATE), a click opens its view-only detail. Search by
// receipt number opens a bill directly; search by customer refills the list. Detail offers
// reprint, start-return (hands the receipt to the existing returns flow), and back. The engine
// owns every bill (local-first) and the DUPLICATE marking; this panel dispatches reads and
// binds the recent rows / detail to the bridge.
Item {
    id: root

    // The ONE recalled-bill row, as a NAMED type so the list's Enter handler can cast
    // ListView.currentItem to it (see reprintCurrent below).
    component BillRow: ListRow {
        id: billRow
        required property int index
        required property string receiptNo
        required property string total
        required property string settledAt
        required property string customerLabel
        required property bool provisional
        width: ListView.view ? ListView.view.width : 0
        selected: ListView.isCurrentItem
        title: billRow.receiptNo + (billRow.provisional ? "  ·  " + qsTr("provisional") : "")
        subtitle: billRow.customerLabel + (billRow.settledAt ? "  ·  " + billRow.settledAt : "")
        rightValue: Format.money(billRow.total)
        onClicked: {
            recentList.currentIndex = billRow.index
            hvm.openDetail(billRow.receiptNo)   // click → view-only detail
        }
    }

    // Raised when the cashier starts a return from a recalled bill; ItemPanel forwards it to
    // BillingScreen to flip the context to the (already-built) return panel.
    signal navigateReturn()

    HistoryViewModel {
        id: hvm
        bridge: PosEngineBridge
        connection: ConnectionService
    }

    // Re-open recalls the recent list each time the panel is shown (the Loader recreates it).
    Component.onCompleted: hvm.open()

    Connections {
        target: hvm
        function onReturnRequested() { root.navigateReturn() }
    }

    // Supervisor authorisation for a reprint (reprint_requires_auth = "always").
    // The engine HOLDS the reprint and emits AuthRequired(reprint); the supervisor
    // attests and we re-issue the SAME receipt with the attestation. Without this
    // the hold is silent — the clerk presses reprint and nothing happens at all.
    // Every reprint goes through here so the receipt is known if the engine holds it.
    function doReprint(receiptNo) {
        root.pendingReprintReceiptNo = receiptNo
        hvm.reprint(receiptNo)
    }

    property string pendingReprintReceiptNo: ""
    property string reprintAuthReason: ""

    Connections {
        target: PosEngineBridge
        function onAuthRequired(action, reason) {
            if (action !== "reprint") return
            root.reprintAuthReason = reason
            // pendingReprintReceiptNo was stamped by the caller before dispatch.
        }
    }

    SupervisorAuthDialog {
        active: root.pendingReprintReceiptNo !== "" && root.reprintAuthReason !== ""
        blockedReason: root.reprintAuthReason
        heading: qsTr("Supervisor authorization · reprint")
        confirmText: qsTr("Authorize & Reprint")
        onAuthorized: (reason, authorizedBy) => {
            const rc = root.pendingReprintReceiptNo
            root.pendingReprintReceiptNo = ""
            root.reprintAuthReason = ""
            hvm.reprint(rc, reason, authorizedBy)
        }
        onCancelled: {
            root.pendingReprintReceiptNo = ""
            root.reprintAuthReason = ""
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pad
        spacing: Theme.gap

        Text {
            text: hvm.detailActive ? qsTr("History · %1").arg(PosEngineBridge.billDetail.receiptNo)
                                   : qsTr("History")
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontLarge
        }

        // Local-only hint — the engine is offline, so older / other-terminal bills won't appear.
        Text {
            Layout.fillWidth: true
            visible: hvm.localOnlyHint
            text: qsTr("Showing local bills only — older or other-terminal bills need connectivity.")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.WordWrap
        }

        // ── Search (hidden in detail) — receipt no opens a bill, customer fills the list ──
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.unit
            visible: !hvm.detailActive

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.unit
                TextField {
                    id: receiptField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Receipt no — exact recall")
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontBody
                    color: Theme.text
                    placeholderTextColor: Theme.textMuted
                    onAccepted: hvm.searchByReceiptNo(receiptField.text)
                }
                TextField {
                    id: customerField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Customer — search")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    color: Theme.text
                    placeholderTextColor: Theme.textMuted
                    onAccepted: hvm.searchByCustomer(customerField.text)
                }
            }
        }

        // ── Recent / search results list ──────────────────────────────────────
        ListView {
            id: recentList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            ScrollBar.vertical: ThinScrollBar {}
            visible: !hvm.detailActive
            focus: !hvm.detailActive
            model: PosEngineBridge.history
            spacing: Theme.unit
            currentIndex: 0
            keyNavigationEnabled: true

            // The fast path: arrow to a bill, Enter reprints it instantly as a DUPLICATE.
            // currentItem is a QQuickItem to the tooling, so it is cast to the delegate's own
            // type before its receipt is read — otherwise a renamed role turns Enter into a
            // key that quietly does nothing, and nothing but a cashier would notice.
            Keys.onReturnPressed: recentList.reprintCurrent()
            Keys.onEnterPressed: recentList.reprintCurrent()
            function reprintCurrent() {
                const row = recentList.currentItem as BillRow
                if (row) root.doReprint(row.receiptNo)
            }

            // The ONE list row (components/ListRow.qml): receipt no over customer·time, total
            // centered against the whole block. `receiptNo` stays a row property so the list's
            // Enter handler (reprint the highlighted bill) can read currentItem.receiptNo.
            delegate: BillRow {}

            Text {
                anchors.centerIn: parent
                visible: recentList.count === 0
                text: qsTr("No bills found.")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
            }
        }

        // ── View-only detail of a recalled bill ───────────────────────────────
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: hvm.detailActive
            spacing: Theme.unit

            Text {
                Layout.fillWidth: true
                text: (PosEngineBridge.billDetail.customerLabel || qsTr("Walk-in"))
                      + (PosEngineBridge.billDetail.settledAt ? "  ·  " + PosEngineBridge.billDetail.settledAt : "")
                      + (PosEngineBridge.billDetail.provisional ? "  ·  " + qsTr("provisional") : "")
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                elide: Text.ElideRight
            }

            // Lines (reuses CartLine roles via the detail's nested CartLineModel).
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ScrollBar.vertical: ThinScrollBar {}
                model: PosEngineBridge.billDetail.lines
                spacing: 2
                delegate: RowLayout {
                    id: lineRow
                    required property string description
                    required property string qty
                    required property string lineTotal
                    width: ListView.view ? ListView.view.width : 0
                    spacing: Theme.unit
                    Text {
                        Layout.fillWidth: true
                        text: Format.qty(lineRow.qty) + "  ×  " + lineRow.description
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                    }
                    Text {
                        text: Format.money(lineRow.lineTotal)
                        color: Theme.text
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontBody
                    }
                }
            }

            // Payments (reuses Tender roles via the detail's nested TenderListModel).
            Repeater {
                model: PosEngineBridge.billDetail.payments
                delegate: RowLayout {
                    id: payRow
                    required property string method
                    required property string amount
                    required property string reference
                    Layout.fillWidth: true
                    spacing: Theme.unit
                    Text {
                        Layout.fillWidth: true
                        text: payRow.method + (payRow.reference ? "  ·  " + payRow.reference : "")
                        color: Theme.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                    }
                    Text {
                        text: Format.money(payRow.amount)
                        color: Theme.textMuted
                        font.family: Theme.monoFamily
                        font.pixelSize: Theme.fontBody
                    }
                }
            }

            // Totals (engine's exact strings).
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: Theme.gap
                rowSpacing: 2
                Text { text: qsTr("Subtotal"); color: Theme.textMuted; font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody }
                Text { text: Format.money(PosEngineBridge.billDetail.subtotal); color: Theme.text; font.family: Theme.monoFamily; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; horizontalAlignment: Text.AlignRight }
                Text { text: qsTr("Tax"); color: Theme.textMuted; font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody }
                Text { text: Format.money(PosEngineBridge.billDetail.taxTotal); color: Theme.text; font.family: Theme.monoFamily; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; horizontalAlignment: Text.AlignRight }
                Text { text: qsTr("Total"); color: Theme.textMuted; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLarge }
                Text { text: Format.money(PosEngineBridge.billDetail.total); color: Theme.text; font.family: Theme.monoFamily; font.pixelSize: Theme.fontLarge; Layout.fillWidth: true; horizontalAlignment: Text.AlignRight }
            }

            // Actions on the recalled bill: reprint (DUPLICATE), start return, back.
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.unit
                Button {
                    Layout.fillWidth: true
                    text: qsTr("Reprint (DUPLICATE)")
                    onClicked: root.doReprint(PosEngineBridge.billDetail.receiptNo)
                }
                Button {
                    Layout.fillWidth: true
                    text: qsTr("Start return")
                    onClicked: hvm.startReturn(PosEngineBridge.billDetail.receiptNo)
                }
                Button {
                    text: qsTr("Back")
                    onClicked: hvm.closeDetail()
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: hvm.statusMessage
            visible: hvm.statusMessage !== ""
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            wrapMode: Text.WordWrap
        }
    }
}
