pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Blissmont.Shell

// screens/BillingScreen.qml — the sale screen, four zones (spec):
//   1) TopBar: store · counter · bill# · online/offline · shift state
//   2) LEFT: bill grid (BillTable) over a 2-col Customer | Totals row
//   3) RIGHT (~300px): the swapping panel (ItemPanel), HOME = product search
//   4) BOTTOM: the bill-scoped, icon-only action bar
// A thin transient feedback strip (StatusLine) sits above the action bar for
// item-not-found / rejection / settle messages (and placeholder notices).
Item {
    id: screen
    property string navState: "item"
    // Full-screen cash-control workflow layer (UX §12) — "" = the sale screen owns the view;
    // "eod" = End-of-Day day close. Distinct from navState (the right-panel takeover): these
    // are full-screen, never modals or panels. Begin-Day / shift-close join this layer later.
    property string workflow: ""
    property string notice: ""   // transient feedback (rejections, not-yet-reachable notices)
    // The receipt # of the bill settled this session — what Print reprints (brief §3). Set by
    // the orderSettled handler; gates the Print button (nothing to reprint until a sale completes).
    property string lastReceiptNo: ""

    // Real shift state for the top bar (R1.5). Tracks the engine's ShiftStateChanged
    // ("none" | "open" | "closed"); the label maps it to a cashier-facing string. The
    // actual Begin-Day / open-shift workflow is a separate slice — this only projects
    // the true state, never a hardcoded placeholder.
    property string shiftStatus: ""
    readonly property string shiftLabel: {
        switch (screen.shiftStatus) {
        case "open":   return qsTr("Shift open")
        case "closed": return qsTr("Shift closed")
        default:       return qsTr("No shift")
        }
    }

    // Does the bill hold at least one LINE — an item or a sundry line? This is the one
    // question the action bar's gating and the exit guard both ask, and it is answered from
    // the engine's own count (CartUpdated.item_count = Σ lines, sundry lines included) rather
    // than from the cart STATUS.
    //
    // It used to be derived from the status ("active" or "tendering"), which was wrong in both
    // directions: a RESUMED held cart reports status "held" with a full basket, so Charge,
    // Hold, Discount and Void were all dead on a bill the cashier had just recalled; and the
    // status says nothing about the one case the gating has to get right, which is whether
    // there is anything to charge for.
    readonly property bool billHasLines: PosEngineBridge.summary.itemCount > 0

    // True while something SCREEN-MODAL is up: the exit confirmation, the sale-completed card,
    // the weighing popup, or one of the full-screen workflows (EOD / Begin Day / Close Shift /
    // Settings). The window's Esc shortcut stands down while it is — see Main.qml.
    //
    // Why this exists: a window-level Shortcut is matched by Qt BEFORE the key reaches any
    // item, so the shell's "Esc returns the right panel home" shortcut was swallowing Escape
    // for every overlay in the shell. Each of them has a Keys.onEscapePressed handler and not
    // one of them could ever run: the exit card said "Stay (Esc)" and Esc did nothing, and the
    // same was true of the supervisor dialog, the scale popup and all three workflows. Found
    // on the till, not in a test — a shortcut that wins silently leaves no other trace.
    readonly property bool modalOpen: exitGuard.confirming
                                      || saleComplete.visible
                                      || scalePopup.active
                                      || screen.workflow !== ""

    // The operator the engine named on the open shift, and the shift itself. Carried for the
    // exit record (brief §D) — ShiftStateChanged has always included the cashier and the shell
    // was dropping it on the floor.
    property string cashierName: ""
    property string shiftId: ""

    // Tier 3.3 — the status bar reports terminal STATE, not validation errors. Ready /
    // Scanning / Tender required / Sale completed (+ the connectivity dot in StatusLine).
    // Validation errors live at their field (scan not-found → the scan field; tender errors →
    // the tender panel). Transient results/notices (settle line, rejections, operational
    // hints) ride `notice` and fade back to this state.
    property bool justCompleted: false
    Timer { id: completedTimer; interval: 2500; onTriggered: screen.justCompleted = false }
    readonly property string terminalState: {
        if (screen.justCompleted)              return qsTr("Sale completed")
        if (screen.navState === "tender")      return qsTr("Tender required")
        if (vm.scanText.trim() !== "")         return qsTr("Scanning…")
        if (screen.billHasLines)               return qsTr("Building bill")
        return qsTr("Ready · scan a barcode or search")
    }

    // ── Weighing scale (the pending weigh-in) ────────────────────────────────────
    // The item whose weight is being taken. It is NOT in the cart yet: a weighed line is
    // created with the confirmed reading, never added at qty 1 and corrected after (see
    // ProductSearchPanel.pick). Cleared on confirm and on cancel, so a cancelled weigh-in
    // leaves the bill exactly as it was.
    property string weighItemId: ""
    property string weighItemName: ""

    function promptForWeight(itemId, itemName) {
        if (itemId === "") return
        screen.weighItemId = itemId
        screen.weighItemName = itemName
        scalePopup.active = true
    }

    function focusSearch() { screen.navState = "item" }  // re-entering home re-focuses search
    function openTasks() { actionBar.openTasks() }       // global-shortcut entry to the launcher

    // SINGLE shift-management mode (register-session slice, contracts v1.10.0): there is no Begin/
    // Close-Shift Tasks item (see TasksMenu) — the register opens implicitly. When no session is
    // open, auto-present the Open-Register screen (the same full-screen Begin workflow, mode-framed)
    // so the cashier captures the opening float before selling. The one-shot guard stops it from
    // re-firing while the screen is up or after it's dismissed; it re-arms when a session opens.
    // NOTE: this fires once ConfigService has loaded and the engine has reported a not-open state;
    // if the engine emits no shift state on connect for a session-less terminal, it won't auto-fire
    // — validate live (checkpoint) and, if so, add an engine emit-on-connect or a first-scan trigger.
    property bool singleAutoPrompted: false
    function maybeAutoOpenSingle() {
        if (ConfigService.shiftManagementMode !== "single" || !ConfigService.loaded) return
        if (screen.shiftStatus === "open") { screen.singleAutoPrompted = false; return }
        if (screen.workflow !== "" || screen.singleAutoPrompted) return
        screen.singleAutoPrompted = true
        screen.workflow = "beginday"
    }
    Component.onCompleted: screen.maybeAutoOpenSingle()
    Connections {
        target: ConfigService
        function onChanged() { screen.maybeAutoOpenSingle() }
    }

    // Single action handler — backs the ActionBar buttons, the Tasks launcher items, and
    // Main.qml's global F-keys (one path, so button and key stay in lockstep).
    function doAction(name) {
        // Every bar action also has an F-key (Main.qml), and the keys reached this function
        // directly: F12 on an empty bill opened the tender panel that the greyed-out Charge
        // button was refusing, F3 voided nothing, F7 held nothing. One gate, asked here, so
        // the key can do exactly what its own button can — and says why when it cannot.
        var why = actionBar.refusal(name)
        if (why !== "") { screen.notify(why); return }

        switch (name) {
        // ── Bill-scoped action bar (brief §4) ──
        case "charge":   screen.navState = "tender"; break
        case "hold":     screen.navState = "suspend"; break
        case "discount": screen.navState = "billdiscount"; break
        case "sundry":   screen.navState = "sundry"; break
        // Reachable only when a settled bill exists — the gate above has already refused
        // and explained the empty case.
        case "print":    PosEngineBridge.reprintBill(screen.lastReceiptNo); break
        case "clear":    PosEngineBridge.voidCart(); screen.navState = "item"; break  // Void
        case "tasks":    screen.openTasks(); break
        // ── Tasks launcher items (brief §5) ──
        case "history":  screen.navState = "history"; break
        case "payout":   if (ConfigService.payoutEnabled) screen.navState = "payout"; break
        case "cashin":   screen.navState = "cashin"; break
        case "calculator": screen.navState = "calculator"; break
        // Settings is a FULL PAGE, not a right-panel takeover (v1.32.0). The panel is
        // for tools used DURING a sale — History, Payout, Cash-in, Calculator — which
        // have to leave the bill and the customer in view beside them. Settings is the
        // opposite: it is opened rarely, between sales, and the thing it configures
        // (a scale's live reading, a test print) needs the room to be proved on screen.
        case "settings": screen.workflow = "settings"; break
        case "beginday": screen.workflow = "beginday"; break   // full-screen Begin-Day (UX §12): OpenShift
        case "closeshift": screen.workflow = "closeshift"; break // full-screen Shift close (UX §12): CloseShift
        case "zreport":  screen.workflow = "eod"; break   // full-screen EOD (UX §12): confirm → RunEod
        case "opendrawer":
            // No terminal command for a manual drawer pulse in this contract — the drawer
            // pulses with the ESC/POS receipt at settle (engine-owned). Surface that honestly.
            screen.notify(qsTr("Open Drawer — drawer pulses automatically at settle"))
            break
        case "xreport":
            // X-report is a server-side management surface; there is no terminal command for it.
            screen.notify(qsTr("X Report — view on the management surface (server-side)"))
            break
        // ── Leaving the shell (brief §D) ──
        // Always through the guard, never a direct Qt.quit(): the window's own close button
        // calls the same request() and must not be able to take a different route.
        case "exit":     exitGuard.request(); break
        // ── Other nav (returns seam, customer select, home) ──
        case "return":   screen.navState = "return"; break
        case "customer": screen.navState = "customer"; break
        case "home":     screen.navState = "item"; break
        }
    }
    function notify(msg) { screen.notice = msg; noticeTimer.restart() }
    Timer { id: noticeTimer; interval: 2500; onTriggered: screen.notice = "" }

    // ── Post-settle (brief §2) + EOD feedback. orderSettled fires BEFORE the engine's empty-cart
    //    reset is applied (events are delivered in order on the UI thread), so the summary still
    //    holds the just-taken tender — capture received/change here, then show the confirmation.
    Connections {
        target: PosEngineBridge
        function onOrderSettled(receiptNo, provisional, total, received, change) {
            screen.lastReceiptNo = receiptNo
            saleComplete.receiptNo = receiptNo
            saleComplete.total = total
            // R1.1: bind to the settle-time values carried ON the event (contracts v1.6.0),
            // not the live cart summary the engine resets the instant after settling.
            saleComplete.amountReceived = received
            saleComplete.changeDue = change
            saleComplete.provisional = provisional
            screen.navState = "item"      // reset the right panel to product-search home
            screen.justCompleted = true   // status bar reads "Sale completed" briefly (Tier 3.3)
            completedTimer.restart()
            saleComplete.present()        // green "Sale completed" card (engine already printed)
        }
        function onEodResult(batchId, provisional) {
            if (screen.workflow === "eod") return   // the full-screen EOD workflow owns the outcome
            screen.notify(provisional ? qsTr("Day close recorded (offline): %1").arg(batchId)
                                      : qsTr("Day close recorded: %1").arg(batchId))
        }
        function onEodBlocked(openShiftIds) {
            if (screen.workflow === "eod") return   // shown full-screen by the EOD workflow
            screen.notify(qsTr("Z Report blocked — close the open shift first (%1)")
                          .arg(openShiftIds.length))
        }
        // Project the engine's real shift state into the top bar (R1.5). The cashier and the
        // shift id are kept for the exit record, which has to name WHO left and what they left
        // open — the engine is the only source for either.
        function onShiftStateChanged(shiftId, status, cashierName) {
            screen.shiftStatus = status
            screen.shiftId = shiftId
            screen.cashierName = cashierName
            screen.maybeAutoOpenSingle()   // SINGLE: re-arm/close the auto Open-Register prompt
        }
    }

    // The view-model for the scan/search home-state and transient status.
    BillingViewModel {
        id: vm
        bridge: PosEngineBridge
        config: ConfigService   // currency symbol for the settle status line
    }

    // The view-model's status messages are transient RESULTS (settle line) or generic command
    // rejections — show them briefly via the notice, then fade back to the terminal state.
    // (Field-level validation — scan not-found — never comes here; it rides vm.scanError.)
    Connections {
        target: vm
        function onStatusMessageChanged() {
            if (vm.statusMessage !== "") screen.notify(vm.statusMessage)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pad
        spacing: Theme.gap

        // ── Zone 1: top bar ───────────────────────────────────────────────────
        TopBar {
            Layout.fillWidth: true
            // Identity projected over the terminal contract (R1.5): store + register from
            // config (v1.6.0), the live bill # from the cart snapshot, real shift state.
            storeName: ConfigService.storeName
            registerName: ConfigService.registerName
            billNo: PosEngineBridge.summary.nextReceiptNo
            shiftState: screen.shiftLabel
            online: ConnectionService.connected
            connectionText: ConnectionService.statusText
        }

        // ── Zones 2 + 3: left (bill/customer/totals) | right (swapping panel) ──
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.gap

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.gap

                BillTable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: PosEngineBridge.cart
                }

                // Customer | Totals — two columns.
                // maximumHeight hard-caps this row: its children set Layout.fillHeight,
                // which makes the RowLayout inherit a fillHeight stretch that would
                // otherwise override preferredHeight and starve the BillTable above to
                // 0px. The cap keeps it a fixed bottom strip so BillTable fills the rest.
                // The height is FIXED (not tied to "You Save"): TotalsBlock's content —
                // the two figure columns, the divider, and the footer whose top row carries
                // the 42px grand total — needs this much room in EVERY state, and TotalsBlock
                // has no clip, so a shorter strip lets the footer sub-line (counts · You Save)
                // spill past the panel's bottom border. "You Save" shares the counts row
                // (it's the right column of that sub-line), so it adds no height and must NOT
                // drive the cap — an empty/no-saving cart needs exactly the same 192px.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 192
                    Layout.maximumHeight: 192
                    spacing: Theme.gap
                    CustomerBlock {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        onRequestSelect: screen.navState = "customer"
                    }
                    TotalsBlock {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                    }
                }
            }

            // Right panel — the swapping WORKSPACE (search/tender/discount/history/payout),
            // not a fixed sidebar. Widened again (Tier 3.5) so the search field, chips,
            // quick-key rows, the tender calculator and touch targets all breathe; the cart
            // grid still dominates the larger left column (this is workspace, never wasted space).
            ItemPanel {
                Layout.preferredWidth: 500
                Layout.minimumWidth: 420
                Layout.fillHeight: true
                context: screen.navState
                vm: vm
                onNavigate: (context) => screen.navState = context
                onWeighIn: (itemId, itemName) => screen.promptForWeight(itemId, itemName)
            }
        }

        // ── Zone 4: bottom action bar ─────────────────────────────────────────
        ActionBar {
            id: actionBar
            Layout.fillWidth: true
            billHasLines: screen.billHasLines
            canReprint: screen.lastReceiptNo !== ""
            shiftOpen: screen.shiftStatus === "open"
            onTriggered: (name) => screen.doAction(name)
        }

        // ── Status bar — the LAST row of the screen (brief §C) ────────────────
        // It sits BENEATH the button panel, not between the workspace and the buttons. The
        // buttons are reached by hand and by F-key all day; the status line is read. Putting
        // the read-only strip between the work and the controls split the thing the cashier
        // touches away from the thing they are working on, and it is the row that can be
        // ignored — so it goes at the edge, where the eye returns to it rather than crosses it.
        StatusLine {
            Layout.fillWidth: true
            // State-first (Tier 3.3): a transient notice (settle result / rejection / op hint)
            // overlays the steady terminal state, then fades back to it.
            message: screen.notice !== "" ? screen.notice : screen.terminalState
            connectionText: ConnectionService.statusText
            online: ConnectionService.connected
            // Empty unless the engine has declared the config stale — so this costs
            // nothing on a healthy till and is impossible to miss on an unhealthy one.
            configWarning: ConnectionService.configStatusText
        }
    }

    // ── The guarded way out (brief §D) ───────────────────────────────────────
    // ONE object behind both exits: the Tasks → Exit item and Main.qml's window-close handler
    // call exitGuard.request() and nothing else. A bill in progress is refused on the status
    // line; otherwise the cashier confirms, the exit is recorded, and the window closes —
    // leaving the shift open and the engine running.
    ExitGuard {
        id: exitGuard
        billHasLines: screen.billHasLines
        cashierName: screen.cashierName
        shiftId: screen.shiftId
        onRefused: (reason) => screen.notify(reason)
        onAccepted: {
            // Who left, and when. The terminal contract has no command for this, so it is
            // written to the till's own log (services/AuditService) — see that file for what
            // that does and does not amount to.
            AuditService.recordShellExit(screen.cashierName, screen.shiftId)
            screen.closeRequested()
        }
    }
    // Raised when the guard has cleared an exit; Main.qml owns the window and closes it.
    signal closeRequested()
    // Entry point for the window's own close button (× / Alt+F4).
    function requestExit() { exitGuard.request() }

    // ── Post-settle confirmation overlay (brief §2) ──────────────────────────────
    // Sits above every zone; shown by the orderSettled handler. On dismiss it re-focuses the
    // scan field so the cashier rings the next customer immediately.
    SaleCompleteOverlay {
        id: saleComplete
        anchors.fill: parent
        onDismissed: screen.focusSearch()
    }

    // ── Weighing-scale reading (weighed items) ───────────────────────────────────
    // Screen-modal, not a right-panel takeover: the cart must not be edited while a weight is
    // being taken, and the reading is the cashier's whole attention for those few seconds.
    // Confirm creates the line with the reading as its quantity; cancel adds nothing.
    ScaleWeightPopup {
        id: scalePopup
        itemName: screen.weighItemName
        onConfirmed: (weightGrams) => {
            // Raw grams off the scale, unconverted — the ENGINE turns this into the item's
            // billed quantity (contracts v1.31.0, AddWeighedLine), using its synced UOM
            // factor. Never converted here: a billed quantity is the last thing a QML
            // handler should start computing.
            PosEngineBridge.addWeighedLine(screen.weighItemId, weightGrams)
            scalePopup.active = false
            screen.weighItemId = ""
            screen.focusSearch()
        }
        onCancelled: {
            scalePopup.active = false
            screen.weighItemId = ""
            screen.notify(qsTr("Weighing cancelled — nothing added"))
            screen.focusSearch()
        }
    }

    // ── Full-screen layer (UX §12) ───────────────────────────────────────────────
    // A DIFFERENT layer than the sale — the fiscal workflows (EOD, Begin-Day,
    // shift-close) and, since v1.32.0, device Settings — so it takes over the WHOLE
    // screen, above every zone, never a modal or a right-panel takeover. Empty
    // `workflow` unloads it entirely (the sale screen owns the view).
    //
    // Settings joins this EXISTING host rather than bringing a second full-screen
    // mechanism: one host means one z-order, one unload rule, and one place the
    // returning focus is restored from.
    Loader {
        anchors.fill: parent
        z: 200
        active: screen.workflow !== ""
        visible: active
        sourceComponent: screen.workflow === "eod" ? eodWorkflowComp
                       : screen.workflow === "beginday" ? beginDayWorkflowComp
                       : screen.workflow === "closeshift" ? shiftCloseWorkflowComp
                       : screen.workflow === "settings" ? settingsScreenComp
                       : null
    }
    Component {
        id: eodWorkflowComp
        EodWorkflow {
            onClosed: { screen.workflow = ""; screen.focusSearch() }
        }
    }
    Component {
        id: beginDayWorkflowComp
        BeginDayWorkflow {
            onClosed: { screen.workflow = ""; screen.focusSearch() }
        }
    }
    Component {
        id: shiftCloseWorkflowComp
        ShiftCloseWorkflow {
            onClosed: { screen.workflow = ""; screen.focusSearch() }
        }
    }
    Component {
        id: settingsScreenComp
        SettingsScreen {
            onClosed: { screen.workflow = ""; screen.focusSearch() }
            onNotify: (message) => screen.notify(message)
        }
    }

    // Blocking auth-failure banner. The terminal's API key has been rotated or
    // revoked server-side; the cashier cannot fix this. No dismiss button —
    // it clears only when the key is repaired and a heartbeat succeeds.
    Rectangle {
        anchors.fill: parent
        visible: ConnectionService.authFailed
        color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.92)
        z: 300
        Column {
            anchors.centerIn: parent
            spacing: Theme.gap
            width: parent.width * 0.8
            Text {
                width: parent.width
                text: qsTr("Terminal not authorised — contact administrator")
                font.pixelSize: Theme.fontLarge
                font.bold: true
                color: "white"
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                text: qsTr("Orders cannot reach the server. Billing continues locally.")
                font.pixelSize: Theme.fontBody
                color: Qt.rgba(1, 1, 1, 0.85)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }
        }
    }
}
