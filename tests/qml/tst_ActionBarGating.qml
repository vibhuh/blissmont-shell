import QtQuick
import QtTest
import Blissmont.Shell

// tst_ActionBarGating.qml — the bottom bar's enable/disable rules (brief §A).
//
// Each verb has ONE rule and this pins all seven of them, in both directions. The rules
// matter more than they look: before this, every bill-scoped button was gated on the same
// `cartActive` flag derived from the cart STATUS, which meant Sundry — the one action that may
// legitimately START a bill — was dead on an empty bill, and a RESUMED held cart (status
// "held", lines and all) could not be charged, held, discounted or voided at all.
TestCase {
    id: suite
    name: "ActionBarGating"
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
        var btn = findChild(bar, "action-" + action)
        verify(btn, "no action-bar button named '" + action + "'")
        return btn
    }

    // The three inputs the host feeds the bar, and nothing else: whether the bill holds at
    // least one line, whether a shift is open, and whether there is a settled bill to reprint.
    readonly property var emptyBill: ({ billHasLines: false, shiftOpen: true, canReprint: false })
    readonly property var startedBill: ({ billHasLines: true, shiftOpen: true, canReprint: false })

    function test_emptyBillOffersOnlySundryAndTasks() {
        var bar = createBar(suite.emptyBill)
        verify(!button(bar, "charge").enabled,   "Charge must be dead on an empty bill")
        verify(!button(bar, "hold").enabled,     "nothing to hold on an empty bill")
        verify(!button(bar, "discount").enabled, "nothing to discount on an empty bill")
        verify(!button(bar, "clear").enabled,    "nothing to void on an empty bill")
        verify(!button(bar, "print").enabled,    "no settled bill to reprint yet")
        verify(button(bar, "sundry").enabled,
               "a sundry charge may START a bill — it cannot require one to exist")
        verify(button(bar, "tasks").enabled, "the Tasks launcher is always reachable")
    }

    function test_oneLineEnablesTheBillScopedVerbs() {
        var bar = createBar(suite.startedBill)
        verify(button(bar, "charge").enabled)
        verify(button(bar, "hold").enabled)
        verify(button(bar, "clear").enabled)
        verify(button(bar, "sundry").enabled)
        verify(button(bar, "tasks").enabled)
    }

    // A sundry line IS a line: a bill that holds nothing but a delivery charge is a bill, and
    // it must be chargeable, holdable and voidable. The bar takes "has lines" from the host
    // precisely so it cannot have an opinion about what KIND of line it is.
    function test_aSundryOnlyBillIsStillABill() {
        var bar = createBar({ billHasLines: true, shiftOpen: true, canReprint: false })
        verify(button(bar, "charge").enabled, "a sundry-only bill must still be chargeable")
        verify(button(bar, "clear").enabled, "a sundry-only bill must still be voidable")
    }

    function test_discountAlsoObeysTheConfiguredPermission() {
        var bar = createBar(suite.startedBill)
        // The engine relays allow_discounts; whatever it currently says, Discount may never be
        // enabled WITHOUT a line, and never enabled when the permission is off.
        compare(button(bar, "discount").enabled,
                ConfigService.allowDiscounts,
                "with a line present, Discount follows the configured permission exactly")
    }

    function test_printFollowsWhetherThereIsABillToReprint() {
        var noBill = createBar({ billHasLines: false, shiftOpen: true, canReprint: false })
        verify(!button(noBill, "print").enabled)
        var settled = createBar({ billHasLines: false, shiftOpen: true, canReprint: true })
        verify(button(settled, "print").enabled,
               "Print reprints the LAST settled bill — it does not need a bill in progress")
    }

    function test_sundryNeedsAnOpenShift() {
        var closed = createBar({ billHasLines: false, shiftOpen: false, canReprint: false })
        verify(!button(closed, "sundry").enabled,
               "no shift, no taking money — not even a sundry charge")
        verify(button(closed, "tasks").enabled,
               "Tasks stays live with no shift: it is how a shift is opened")
    }

    // The defect that started this: an enabled button and a disabled one were the same
    // transparent box at two opacities, so "off" looked like "on". A disabled button must
    // differ from an enabled one in more than opacity alone.
    function test_enabledAndDisabledAreVisuallyDistinct() {
        var bar = createBar(suite.emptyBill)
        var off = button(bar, "charge")
        var on = button(bar, "sundry")
        verify(off.background && on.background)
        verify(!Qt.colorEqual(off.background.color, on.background.color),
               "an enabled button must carry a different surface from a disabled one, not the "
               + "same surface at a different opacity")
    }

    // Relative luminance (WCAG) and CIE lightness. L* is the one that matters here: a contrast
    // RATIO compresses badly at the top of the scale, so two near-white greys can sit at a
    // respectable-looking 1.05:1 and be indistinguishable on a till under shop lighting —
    // which is exactly what the light palette did until this test was written. L* is
    // perceptually even, so one threshold works in both modes.
    function luminance(c) {
        function ch(v) { return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) }
        return 0.2126 * ch(c.r) + 0.7152 * ch(c.g) + 0.0722 * ch(c.b)
    }
    function lightness(c) {
        var y = luminance(c)
        return y > 0.008856 ? 116 * Math.pow(y, 1 / 3) - 16 : 903.3 * y
    }

    function test_theOffStateIsSeparatedFromTheOnStateInBothModes_data() {
        return [{ tag: "light", mode: "light" }, { tag: "dark", mode: "dark" }]
    }

    // "Nothing reads as pressable and off looks like on" was the measured defect. Different
    // colours is not enough: the two surfaces have to be far enough apart to TELL APART.
    function test_theOffStateIsSeparatedFromTheOnStateInBothModes(data) {
        var previous = Theme.mode
        Theme.mode = data.mode
        try {
            var bar = createBar(suite.emptyBill)
            var off = button(bar, "charge")      // no lines: dead
            var on = button(bar, "sundry")       // shift open: live
            var gap = Math.abs(lightness(on.background.color) - lightness(off.background.color))
            verify(gap >= Theme.surfaceSeparation,
                   data.mode + ": the live and dead button surfaces are " + gap.toFixed(1)
                   + " L* apart, and the floor is " + Theme.surfaceSeparation
                   + " — at this distance a cashier cannot see which keys are available")
        } finally {
            Theme.mode = previous
        }
    }
}
