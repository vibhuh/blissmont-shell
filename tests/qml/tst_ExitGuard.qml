import QtQuick
import QtTest
import Blissmont.Shell

// tst_ExitGuard.qml — the one way out of the shell (brief §D).
//
// Two entry points (Tasks → Exit, and the window's × / Alt+F4) share ONE object, so there is
// no second path that skips the bill check. What is asserted here is the gate itself: a bill
// in progress refuses with the sentence that resolves it, and an exit that is allowed still
// asks before it happens.
TestCase {
    id: suite
    name: "ExitGuard"
    when: windowShown

    Component {
        id: guardComponent
        ExitGuard {}
    }

    function createGuard(props) {
        var g = createTemporaryObject(guardComponent, suite, props)
        verify(g, "ExitGuard failed to instantiate")
        return g
    }

    function test_aBillInProgressRefusesTheExit() {
        var g = createGuard({ billHasLines: true })
        var refusals = signalSpy.createObject(suite, { target: g, signalName: "refused" })
        verify(!g.canExit)
        g.request()
        compare(refusals.count, 1, "the refusal has to be SAID, not just not-done")
        verify(!g.confirming, "a refused exit must not open the confirmation")
        compare(g.refusalReason, "Hold or void the bill first",
                "the message names the two actions that resolve it — a cashier reading "
                + "'cannot exit' has been told nothing")
    }

    // The guard as it is actually MOUNTED: a sibling of the screen's panels, with the keyboard
    // somewhere else (the scan field) when it opens. That is the whole difficulty — a guard
    // tested alone takes focus by default and passes a test that proves nothing.
    Component {
        id: screenLikeComponent
        Item {
            width: 600; height: 400
            property alias guard: g
            property alias field: f
            // Stands in for the scan field: where the keyboard lives before the exit is asked for.
            TextInput { id: f; focus: true; width: 200; height: 30 }
            ExitGuard { id: g; anchors.fill: parent }
        }
    }

    // The card says "Stay  (Esc)". A dialog that advertises a key MUST honour it: the guard
    // sits beside the screen's other panels, not above them in the item tree, so unless it
    // actually TAKES the keyboard when it opens, Esc is delivered to whatever had focus
    // before (the scan field) and bubbles up a branch the guard is not on. The cashier then
    // presses the key the dialog named and nothing happens, in front of a customer.
    function test_escapeStaysEvenWhenTheScanFieldHadTheKeyboard() {
        var host = createTemporaryObject(screenLikeComponent, suite)
        verify(host, "host failed to instantiate")
        host.field.forceActiveFocus()
        verify(host.field.activeFocus, "precondition: the keyboard starts in the scan field")

        host.guard.request()
        verify(host.guard.confirming, "precondition: the confirmation is open")
        keyClick(Qt.Key_Escape)
        verify(!host.guard.confirming,
               "Esc is the key the card itself offers — it has to close it wherever the "
               + "keyboard was when the exit was asked for")
    }

    // The other half of the same promise: Enter is the deliberate way out without a pointer.
    function test_enterLeavesFromTheKeyboard() {
        var host = createTemporaryObject(screenLikeComponent, suite)
        host.field.forceActiveFocus()
        var accepted = signalSpy.createObject(suite, { target: host.guard, signalName: "accepted" })
        host.guard.request()
        keyClick(Qt.Key_Return)
        compare(accepted.count, 1, "Enter on the open confirmation is the keyboard's Exit")
        verify(!host.guard.confirming)
    }

    // And when it closes, the keyboard goes BACK to the till's scan field — a cashier who
    // stays must be able to carry on scanning without clicking anything first.
    function test_stayingReturnsTheKeyboardToTheTill() {
        var host = createTemporaryObject(screenLikeComponent, suite)
        host.field.forceActiveFocus()
        host.guard.request()
        keyClick(Qt.Key_Escape)
        tryCompare(host.field, "activeFocus", true, 1000,
                   "after Stay, the next barcode has to land in the scan field")
    }

    function test_noBillStillAsksBeforeLeaving() {
        var g = createGuard({ billHasLines: false })
        var accepted = signalSpy.createObject(suite, { target: g, signalName: "accepted" })
        verify(g.canExit)
        g.request()
        verify(g.confirming, "closing the till is cheap to do and slow to undo: it confirms")
        compare(accepted.count, 0, "requesting an exit must not BE an exit")
        g.confirm()
        compare(accepted.count, 1)
        verify(!g.confirming)
    }

    function test_cancellingLeavesEverythingAsItWas() {
        var g = createGuard({ billHasLines: false })
        var accepted = signalSpy.createObject(suite, { target: g, signalName: "accepted" })
        g.request()
        verify(g.confirming)
        g.cancel()
        verify(!g.confirming)
        compare(accepted.count, 0)
    }

    // The guard never quits anything itself — it raises `accepted` and the host closes the
    // window. That separation is what keeps the shift and the engine out of its reach: there
    // is no code path from here that can end either.
    function test_theGuardOnlyEverRaisesASignal() {
        var g = createGuard({ billHasLines: false })
        verify(typeof g.request === "function")
        // The bill state is an INPUT: the guard asks the host, it does not inspect the cart.
        g.billHasLines = true
        verify(!g.canExit, "the gate follows the host's bill state, with no cart of its own")
        g.billHasLines = false
        verify(g.canExit)
    }

    Component {
        id: signalSpy
        SignalSpy {}
    }
}
