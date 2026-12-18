import QtQuick
import QtQuick.Controls.Basic
import Blissmont.Shell

// Main.qml — application window. Wires bridge connectivity to ConnectionService at the
// view boundary, installs the frozen F-key keymap (UX §1), and hosts the BillingScreen.
ApplicationWindow {
    id: root
    visible: true
    width: 1280
    height: 800
    title: qsTr("BlissMont POS")
    color: Theme.bg

    // ── View-boundary wiring: engine connectivity -> ConnectionService ─────────
    Connections {
        target: PosEngineBridge
        function onConnectionChanged() {
            ConnectionService.setConnected(PosEngineBridge.connected)
            if (PosEngineBridge.connected) {
                // On every (re)connect the engine re-pushes its hydration set — config, cart,
                // shift state, sync status, the last scale reading — so all of that rehydrates
                // with no re-sync logic here. The product CATALOGUE is not in that set: it is a
                // request/reply (ListProducts → ProductList), so after an engine restart the
                // search panel would hold the catalogue of a dead session until something
                // happened to ask again. Ask here, where reconnection is already known about.
                PosEngineBridge.listProducts()
            }
        }
        // The bridge is between attempts. Surfaced so the status line reads "reconnecting"
        // rather than a flat "Disconnected" that nothing was ever going to clear.
        function onReconnectPending(attempt, delayMs) {
            ConnectionService.applyReconnect(attempt, delayMs)
        }
        // Sync status carries config freshness too (contracts v1.18.0): configStale
        // is the engine's verdict, already thresholded there, so nothing here
        // re-decides when to worry.
        function onSyncStatusChanged(online, pending, configStale, configVerifiedAt, authFailed, oldestPendingAgeSecs) {
            ConnectionService.applySyncStatus(online, pending, configStale, configVerifiedAt, authFailed, oldestPendingAgeSecs)
        }
        // Engine relays device config over the Session stream (contracts v1.1.0). The
        // engine re-pushes it on every (re)connect, so ConfigService rehydrates here
        // with no re-sync logic — the same pattern as sync status above.
        function onConfigUpdated(allowReturns, payoutEnabled, allowDiscounts, tenderCompleteMode, currencySymbol, paymentMethods,
                                 allowBlindReturn, refundTenderMode, returnRequiresAuth, restockDefault, allowPartialReturn, heldCartExpiry,
                                 payoutCategories, storeName, registerName,
                                 shiftManagementMode, requireAuthBeforeStart, requireAuthAfterEnd, requireAuthDifferentShift,
                                 requireAuthReopenCompleted, shiftMasters, reprintRequiresAuth,
                                 fetchedAt, layoutScope) {
            ConfigService.applyConfig(allowReturns, payoutEnabled, allowDiscounts, tenderCompleteMode, currencySymbol, paymentMethods,
                                      allowBlindReturn, refundTenderMode, returnRequiresAuth, restockDefault, allowPartialReturn, heldCartExpiry,
                                      payoutCategories, storeName, registerName,
                                      shiftManagementMode, requireAuthBeforeStart, requireAuthAfterEnd, requireAuthDifferentShift,
                                      requireAuthReopenCompleted, shiftMasters, reprintRequiresAuth,
                                      fetchedAt, layoutScope)
        }
        // printerEnabled and scale added in contracts v1.32.0 — whether this box holds a
        // real print transport, and the weighing-scale configuration its reader is running
        // on. Both are device-local and arrive on this arm, never the server one.
        function onDeviceConfigUpdated(paperWidthMm, autoPrintReceipt, copies, printerDevice, printerEnabled, scale) {
            ConfigService.applyDeviceConfig(paperWidthMm, autoPrintReceipt, copies, printerDevice, printerEnabled, scale)
        }
    }

    // Connect to the locally-running engine on startup; on every (re)connect the engine
    // re-pushes the snapshot, so the UI rehydrates with no re-sync logic here (spec §4).
    Component.onCompleted: PosEngineBridge.connectToEngine()

    // The one formatting standard (refinement brief, Phase 1): keep the Format singleton's
    // currency symbol in lockstep with the configured one, so every formatted amount across
    // the UI tracks a config push with no other wiring.
    Binding {
        target: Format
        property: "currencySymbol"
        value: ConfigService.currencySymbol
    }

    // ── Frozen keymap (spec action bar). Each maps to BillingScreen.doAction, the same
    //    handler the on-screen icon buttons call, so button and key stay in lockstep. ──
    Shortcut { sequences: ["F3"];     onActivated: billing.doAction("clear") }    // Void
    Shortcut { sequences: ["F6"];     onActivated: billing.doAction("sundry") }   // Sundry
    Shortcut { sequences: ["F7"];     onActivated: billing.doAction("hold") }     // Hold
    Shortcut { sequences: ["F9"];     onActivated: billing.doAction("return") }   // Return (via History seam too)
    Shortcut { sequences: ["F10"];    onActivated: billing.openTasks() }          // Tasks launcher
    Shortcut { sequences: ["F11"];    onActivated: billing.doAction("history") }  // History
    Shortcut { sequences: ["F12"];    onActivated: billing.doAction("charge") }   // Charge
    // Bill-level discount opens the right-panel takeover (on the bar as Discount).
    Shortcut { sequences: ["Ctrl+D"]; onActivated: billing.doAction("discount") }
    // Payout — gated on payout_enabled (engine relays it via ConfigService); inert if off.
    Shortcut { sequences: ["Ctrl+O"]; onActivated: billing.doAction("payout") }
    // Esc returns the right panel to its product-search home-state (re-focuses search) —
    // but ONLY when nothing modal is up. Qt matches a window Shortcut before the key is
    // delivered to any item, so without this guard the shortcut quietly ate every overlay's
    // own Escape: the exit card offered "Stay  (Esc)" and the key did nothing at all.
    Shortcut {
        sequences: ["Esc"]
        enabled: !billing.modalOpen
        onActivated: billing.focusSearch()
    }

    // ── Leaving the shell: ONE guarded way out (brief §D) ────────────────────
    // The window's own close button (× / Alt+F4) does NOT close the window. It asks the
    // billing screen's exit guard, exactly as the Tasks → Exit item does — so a bill in
    // progress refuses the × as firmly as it refuses the menu item, and the confirmation is
    // the same confirmation. Two independent exits, one of which skipped the bill check, is
    // the defect this closes.
    onClosing: (close) => {
        if (root.exitConfirmed) return   // the guard already cleared it; let the close proceed
        close.accepted = false
        billing.requestExit()
    }
    property bool exitConfirmed: false

    BillingScreen {
        id: billing
        anchors.fill: parent
        // The guard has cleared the exit and recorded it. Stop the bridge FIRST so its session
        // thread is not re-dialling a connection through the teardown, then quit. The ENGINE is
        // untouched: it keeps running, and the shift it holds stays open.
        onCloseRequested: {
            root.exitConfirmed = true
            PosEngineBridge.disconnectFromEngine()
            Qt.quit()
        }
    }
}
