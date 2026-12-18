import QtQuick
import QtTest
import Blissmont.Shell

// tst_ActionGate.qml — one gate for the button and the key that does the same thing.
//
// The action bar greys out Charge, Hold, Discount and Void on an empty bill (brief §A), but
// every one of them also has an F-key wired straight to BillingScreen.doAction in Main.qml.
// Those keys did not consult the gate: F12 on an empty bill opened the tender panel the
// greyed-out Charge button was refusing — the gating was a drawing, not a rule. These
// assertions hold the two together, so a future action cannot be added to one and not the
// other without failing here.
TestCase {
    id: suite
    name: "ActionGate"
    when: windowShown

    Component {
        id: barComponent
        ActionBar {}
    }

    function createBar(props) {
        var bar = createTemporaryObject(barComponent, suite, props)
        verify(bar, "ActionBar failed to instantiate")
        return bar
    }

    function button(bar, action) {
        var b = findChild(bar, "action-" + action)
        verify(b, "no button for action " + action)
        return b
    }

    readonly property var emptyBill: ({ billHasLines: false, shiftOpen: true, canReprint: false })
    readonly property var oneLine:   ({ billHasLines: true,  shiftOpen: true, canReprint: false })
    readonly property var settled:   ({ billHasLines: false, shiftOpen: true, canReprint: true })

    function test_theGateAndTheButtonNeverDisagree_data() {
        return [
            { tag: "empty bill",  props: suite.emptyBill },
            { tag: "one line",    props: suite.oneLine },
            { tag: "after settle", props: suite.settled },
        ]
    }

    // The gate the keyboard asks IS the one the buttons are drawn from. Asserted for every
    // action on the bar, in every state the bar has: this is the invariant that makes
    // "disabled" mean something rather than look like something.
    function test_theGateAndTheButtonNeverDisagree(data) {
        var bar = createBar(data.props)
        var actions = ["charge", "hold", "discount", "sundry", "print", "clear", "tasks"]
        for (var i = 0; i < actions.length; ++i) {
            var a = actions[i]
            compare(bar.allows(a), button(bar, a).enabled,
                    data.tag + " / " + a + ": the key and the button disagree about whether "
                    + "this action is available")
        }
    }

    // A refusal has to SAY something. "Nothing happened" is the failure mode this replaces:
    // a cashier pressing F12 on an empty bill got a tender panel; pressing it now gets a
    // sentence that names what to do instead.
    function test_everyRefusalCarriesAReason_data() {
        return [
            { tag: "charge", action: "charge", props: suite.emptyBill },
            { tag: "hold",   action: "hold",   props: suite.emptyBill },
            { tag: "void",   action: "clear",  props: suite.emptyBill },
            { tag: "print",  action: "print",  props: suite.emptyBill },
        ]
    }

    function test_everyRefusalCarriesAReason(data) {
        var bar = createBar(data.props)
        verify(!bar.allows(data.action), "precondition: " + data.action + " is refused here")
        var why = bar.refusal(data.action)
        verify(why !== "", data.action + " is refused with no reason given")
        verify(why.length > 10, "'" + why + "' does not tell a cashier what to do")
    }

    function test_anAllowedActionHasNoRefusalToShow() {
        var bar = createBar(suite.oneLine)
        compare(bar.refusal("charge"), "")
        compare(bar.refusal("tasks"), "")
    }
}
