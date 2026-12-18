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
// dispatches PosEngineBridge.addWeighedLine(itemId, weightGrams) (contracts v1.31.0), exactly
// as SupervisorAuthDialog collects an attestation and lets the owning workflow re-issue.
// Nothing here computes, converts or rounds a weight: the raw grams the engine sent is the
// raw grams that go back — the ENGINE converts grams into the item's billed quantity (its
// synced UOM factor, same ownership as the scale's own device-unit conversion), never this
// QML binding. This popup used to also refuse a kilogram-priced (or any non-gram) item
// outright, because AddLine's qty_str was being reused verbatim for the grams — that
// refusal is gone now that AddWeighedLine exists to do the conversion properly.
//
// ── What it still refuses to do, and why each refusal is load-bearing ────────
//   · not settled     — `stable` is the ENGINE's verdict, resolved from this device's
//                       configured stability mode. Never re-derived here from a number that
//                       stopped moving: a drifting pan reads low and the shop eats it.
//   · no scale        — `connected` is the scale's PORT, not the Session stream. An unplugged
//                       scale and a tared one both read 0 g, so the contract carries the
//                       distinction and this must not collapse it back.
//   · zero/blank      — an empty pan on a live scale is a real 0 g. It is not a sale.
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

    readonly property bool canUse: popup.streamUp && popup.everReported && popup.scaleUp
                                   && popup.stable && popup.positive

    // The engine's own diagnosis of a fault, when it has one (contracts v1.32.0). It is
    // PREFERRED over every generic verdict below, because it is the only text that can name
    // the actual cause: the engine keyed it on a serial error code or on an open port that is
    // yielding no readable frame, neither of which is visible from here. "No scale detected"
    // is what this popup could say about a permission problem; "Permission denied on
    // /dev/ttyUSB0 — add this user to the dialout group and sign in again" is what the engine
    // can say about it.
    readonly property string engineFault: PosEngineBridge.scaleError
    readonly property string engineRemedy: PosEngineBridge.scaleRemedy

    // Whether this till has a scale SWITCHED ON at all (device-local, contracts v1.32.0). The
    // settings page has always distinguished "no scale configured here" from "a scale that
    // cannot be reached"; this popup did not, and so told a cashier standing at a till with no
    // scale to "check that it is plugged in" — advice about a cable that does not exist, on a
    // box whose own Settings page says the scale is off.
    readonly property bool scaleConfigured: ConfigService.scaleEnabled

    // One line that always says why the reading is or is not usable — the indicator and the
    // disabled confirm button read from the same verdict, so they can never disagree.
    readonly property string stateText: {
        if (!popup.streamUp)     return qsTr("No engine connection — scale unavailable")
        // A named fault outranks every guess below it, EXCEPT when the stream itself is down:
        // a stale error from before the disconnect would otherwise be shown as current. This is
        // the ENGINE's own diagnosis, keyed on a serial error code or on an open port yielding
        // no readable frame — neither of which is visible from here. "No scale detected" is
        // what this popup can say about a permission problem; "Permission denied on
        // /dev/ttyUSB0 — add this user to the dialout group and sign in again" is what the
        // engine can say about it, and it is the same sentence the Settings page shows.
        if (popup.engineFault !== "") return popup.engineFault
        // No scale on this till at all. A device-local switch, not a fault — so it is stated
        // as a fact about the till and NOT as something to go and check behind the counter.
        if (!popup.scaleConfigured) return qsTr("The scale is switched off on this till")
        // Nothing heard at all. The engine replays the last reading on connect, so this is a
        // scale that has genuinely not spoken yet — and the fix from the cashier's side is to
        // move the pan.
        if (!popup.everReported) return qsTr("Waiting for the scale — lift and replace the item")
        // The port would not open and the engine named no cause. The cable is then the only
        // thing left to check, which is why this stayed — but it now says so only after the
        // engine's own diagnosis and the till's own configuration have both been consulted.
        if (!popup.scaleUp)      return qsTr("No scale detected — check that it is plugged in")
        if (!popup.stable)       return qsTr("Settling — wait for the reading to steady")
        if (!popup.positive)     return qsTr("Place the item on the scale")
        return qsTr("Stable")
    }
    // What to DO about it, on its own line in a quieter voice — the engine's remedy when it
    // gave one, and otherwise the one action that resolves a till with no scale configured.
    // Exactly the Settings page's pairing: the fault, then the fix.
    readonly property string remedyText: {
        if (!popup.streamUp) return ""
        if (popup.engineRemedy !== "") return popup.engineRemedy
        if (popup.engineFault === "" && !popup.scaleConfigured)
            return qsTr("Switch it on in Tasks → Settings → Weighing scale, or type the quantity instead.")
        return ""
    }
    readonly property color stateColor: {
        if (!popup.streamUp || (popup.everReported && !popup.scaleUp))
            return Theme.danger
        // A till with no scale configured is not BROKEN; colouring it red sends someone to
        // look for a fault that is a setting.
        if (!popup.scaleConfigured) return Theme.warn
        // A named fault on an OPEN port (scaleUp true, e.g. a wrong terminator) is still a
        // fault, not a settling reading — colour it as one rather than letting it read as
        // "nearly there".
        if (popup.engineFault !== "") return Theme.danger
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

            // The remedy, on its own line under the fault — what to DO about it, which is a
            // different sentence from what is wrong and belongs in a quieter voice. Shown only
            // while the stream is up, for the same staleness reason stateText applies.
            Text {
                Layout.fillWidth: true
                visible: popup.remedyText !== ""
                horizontalAlignment: Text.AlignHCenter
                text: popup.remedyText
                color: Theme.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.WordWrap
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
