import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Blissmont.Shell

// components/ScaleWeightPopup.qml — the counter-scale reading, shown when a WEIGHED item is
// rung (UOM in the mass category + the tenant's weighing-scale flag; the host owns both gates).
// Loose produce has no count: the cashier puts it on the pan, watches the reading settle, and
// confirms it as the line's quantity.
//
// It is a PURE VIEW over PosEngineBridge's live scale properties (terminal.v1.ScaleReading,
// contracts v1.29.0) — it renders the reading and raises `confirmed(weightGrams)`; the host
// issues the command, exactly as SupervisorAuthDialog collects an attestation and lets the
// owning workflow re-issue. Nothing here computes, converts or rounds a weight: the string the
// engine sent is the string that goes back, because that string becomes a billed quantity.
//
// ── What it refuses to do, and why each refusal is load-bearing ───────────────
//   · not settled     — `stable` is the ENGINE's verdict, resolved from this device's
//                       configured stability mode. Never re-derived here from a number that
//                       stopped moving: a drifting pan reads low and the shop eats it.
//   · no scale        — `connected` is the scale's PORT, not the Session stream. An unplugged
//                       scale and a tared one both read 0 g, so the contract carries the
//                       distinction and this must not collapse it back.
//   · zero/blank      — an empty pan on a live scale is a real 0 g. It is not a sale.
//   · wrong unit      — THE important one. ScaleReading carries weight_grams_str and no unit
//                       field; the engine converts the device's unit to grams at the port and
//                       nothing converts after that, here included. So the reading is a
//                       quantity only for a GRAM-priced item; for a kilogram-priced one the
//                       same digits are a thousandfold overcharge. This popup does NOT scale
//                       it — a weighed line's quantity semantics are deliberately unbuilt
//                       upstream ("no weighed-line command"), and a billed quantity is the
//                       last thing a QML binding should start inventing. It blocks and says
//                       which unit it saw, so the gap surfaces at the counter as a refusal
//                       rather than on the customer's bill as a number.
// The indicator exists so a disabled button is never a mystery: it always states the reason.
Item {
    id: popup
    anchors.fill: parent
    visible: active
    // Above the sale screen's zones, below the full-screen cash-control workflow layer (z 200)
    // and the auth-failure banner (z 300) — a weighing prompt must never cover a day-close or
    // a "terminal not authorised".
    z: 150

    // The host flips this true when a weighed line is rung, false on confirmed()/cancelled().
    property bool active: false
    // Display context for the item being weighed.
    property string itemName: ""
    // The UOM the item is PRICED in, and whether that unit is the gram the scale reports.
    // Both come from the catalogue row (PosEngineBridge.products). Empty/false is the state on
    // every build today — terminal.v1.Product carries no UOM at all — so `itemUom === ""` means
    // UNKNOWN, not "not grams", and the unit gate below treats the two differently.
    property string itemUom: ""
    property bool itemPricedInGrams: false

    // The confirmed reading, verbatim, in grams. The host turns it into the line's quantity.
    signal confirmed(string weightGrams)
    signal cancelled()

    // ── The live reading (engine properties; one notify covers all four) ──────────
    readonly property bool streamUp: PosEngineBridge.connected
    readonly property bool everReported: PosEngineBridge.scaleReadingValid
    readonly property bool scaleUp: PosEngineBridge.scaleConnected
    readonly property string grams: PosEngineBridge.scaleWeightGrams
    readonly property bool stable: PosEngineBridge.scaleStable

    readonly property real gramsValue: parseFloat(popup.grams)
    readonly property bool positive: !isNaN(popup.gramsValue) && popup.gramsValue > 0
    // A known unit that is NOT the gram the scale reports — the one case that must never be
    // billed as typed. An UNKNOWN unit (itemUom empty) is an absence, not a mismatch: it
    // cannot be checked, so it does not block.
    readonly property bool wrongUnit: popup.itemUom !== "" && !popup.itemPricedInGrams

    readonly property bool canUse: popup.streamUp && popup.everReported && popup.scaleUp
                                   && popup.stable && popup.positive && !popup.wrongUnit

    // One line that always says why the reading is or is not usable — the indicator and the
    // disabled confirm button read from the same verdict, so they can never disagree.
    readonly property string stateText: {
        if (!popup.streamUp)     return qsTr("No engine connection — scale unavailable")
        if (popup.wrongUnit)     return qsTr("Scale reads grams, item is priced per %1 — cannot use")
                                             .arg(popup.itemUom)
        // Nothing heard at all. The engine does not push a reading when a shell attaches
        // (hydration gap, named upstream), so on a healthy till with a settled scale this is
        // what the cashier sees first — and the fix from their side is to move the pan.
        if (!popup.everReported) return qsTr("Waiting for the scale — lift and replace the item")
        if (!popup.scaleUp)      return qsTr("No scale detected — check that it is plugged in")
        if (!popup.stable)       return qsTr("Settling — wait for the reading to steady")
        if (!popup.positive)     return qsTr("Place the item on the scale")
        return qsTr("Stable")
    }
    readonly property color stateColor: {
        if (!popup.streamUp || popup.wrongUnit || (popup.everReported && !popup.scaleUp))
            return Theme.danger
        if (!popup.everReported || !popup.stable || !popup.positive) return Theme.warn
        return Theme.ok
    }

    onActiveChanged: if (active) card.forceActiveFocus()

    function use() {
        if (!popup.canUse) return
        popup.confirmed(popup.grams)
    }
    function cancel() { popup.cancelled() }

    // Dim backdrop. Modal: swallows clicks so the cart underneath cannot be edited mid-weigh;
    // a tap on the scrim cancels (same as SupervisorAuthDialog).
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: 0.5
        TapHandler { onTapped: popup.cancel() }
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width * 0.5, 480)
        implicitHeight: cardCol.implicitHeight + 2 * Theme.pad
        radius: Theme.radius
        color: Theme.surface
        border.width: 1
        border.color: popup.stateColor
        focus: popup.active

        // Block backdrop taps from passing through the card.
        TapHandler {}

        ColumnLayout {
            id: cardCol
            anchors.fill: parent
            anchors.margins: Theme.pad
            spacing: Theme.gap

            // ── Heading ──
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.unit
                Icon { name: "scale"; color: popup.stateColor; size: Theme.fontLarge }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Weigh item")
                    color: Theme.text; font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontLarge; font.bold: true
                }
            }

            // ── Which item is on the pan ──
            Text {
                visible: popup.itemName !== ""
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: popup.itemName
                color: Theme.textMuted; font.family: Theme.fontFamily
                font.pixelSize: Theme.fontMedium
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            // ── The reading ───────────────────────────────────────────────────
            // The one number that matters, at grand-total size in the mono face so the digits
            // hold their columns as they tick (a proportional face makes a settling reading
            // jitter sideways and look broken). Dimmed while it cannot be used, so "big and
            // bright" always means "confirmable". The unit label is "g", flatly, because that
            // is the only unit the wire carries — it is not derived from the item.
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceXs
                spacing: Theme.unit
                Item { Layout.fillWidth: true }
                Text {
                    text: (popup.everReported && popup.scaleUp && popup.grams !== "")
                          ? popup.grams : qsTr("—")
                    color: popup.canUse ? Theme.text : Theme.textMuted
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontGrand
                    Behavior on color { ColorAnimation { duration: 120 } }
                }
                Text {
                    Layout.alignment: Qt.AlignBottom
                    Layout.bottomMargin: Theme.unit
                    text: qsTr("g")
                    color: Theme.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontLarge
                }
                Item { Layout.fillWidth: true }
            }

            // ── Stable / settling indicator ───────────────────────────────────
            // A dot plus the reason, centred under the figure. The dot PULSES only while the
            // reading is unusable — motion means "not yet", stillness means "take it". A
            // cashier reads that across the counter without reading the words.
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.unit
                Item { Layout.fillWidth: true }
                Rectangle {
                    id: dot
                    implicitWidth: 10
                    implicitHeight: 10
                    radius: 5
                    color: popup.stateColor
                    SequentialAnimation on opacity {
                        running: popup.active && !popup.canUse
                        loops: Animation.Infinite
                        alwaysRunToEnd: true
                        NumberAnimation { from: 1.0; to: 0.25; duration: 450; easing.type: Easing.InOutQuad }
                        NumberAnimation { from: 0.25; to: 1.0; duration: 450; easing.type: Easing.InOutQuad }
                        onStopped: dot.opacity = 1.0
                    }
                }
                Text {
                    text: popup.stateText
                    color: popup.stateColor
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.WordWrap
                    Layout.maximumWidth: card.width - 4 * Theme.pad
                }
                Item { Layout.fillWidth: true }
            }

            // ── Actions ──
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceXs
                spacing: Theme.gap
                Button {
                    id: cancelBtn
                    Layout.preferredWidth: 140
                    text: qsTr("Cancel  (Esc)")
                    onClicked: popup.cancel()
                    contentItem: Text {
                        text: cancelBtn.text; color: Theme.text
                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        implicitHeight: Theme.actionButton
                        color: Theme.surface; radius: Theme.radius; border.color: Theme.border
                    }
                }
                Item { Layout.fillWidth: true }
                Button {
                    id: useBtn
                    Layout.preferredWidth: 200
                    enabled: popup.canUse
                    text: qsTr("Use this weight")
                    onClicked: popup.use()
                    contentItem: Text {
                        text: useBtn.text
                        color: useBtn.enabled ? Theme.selectionText : Theme.textMuted
                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontBody
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        implicitHeight: Theme.actionButton
                        radius: Theme.radius
                        color: useBtn.enabled ? Theme.ok : Theme.surface
                        border.color: useBtn.enabled ? Theme.ok : Theme.border
                    }
                }
            }
        }

        // Keyboard: Esc cancels; Enter takes the reading once it is usable. Held on the card
        // (which takes focus while the popup is up) so both work without clicking anything —
        // the cashier's hands are on the produce, not the mouse.
        Keys.onEscapePressed: (e) => { popup.cancel(); e.accepted = true }
        Keys.onReturnPressed: (e) => { if (popup.canUse) { popup.use(); e.accepted = true } }
        Keys.onEnterPressed:  (e) => { if (popup.canUse) { popup.use(); e.accepted = true } }
    }
}
