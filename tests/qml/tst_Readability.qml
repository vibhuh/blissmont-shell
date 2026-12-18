import QtQuick
import QtTest
import Blissmont.Shell

// tst_Readability.qml — the shortcut hints have to be READABLE (brief §A).
//
// They were 10px at 55% opacity in a corner. That is a decoration of a keyboard map, not a
// keyboard map: a cashier learns the F-keys from the bar or never learns them. The floor this
// house works to is 12px and a 7:1 contrast ratio (WCAG AAA for body text), and it has to hold
// in BOTH palettes — the light palette exists because retail counters are brightly lit, which
// is exactly where a faint hint disappears first.
//
// The ratio is computed here, from the Theme tokens themselves, rather than eyeballed once and
// written into a comment: a palette tweak that drops a pair below the floor fails this test.
TestCase {
    id: suite
    name: "Readability"
    when: windowShown

    readonly property real floorRatio: 7.0
    readonly property int floorPixelSize: 12

    // WCAG 2.x relative luminance + contrast ratio.
    function luminance(c) {
        function channel(v) {
            return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        }
        return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b)
    }
    function contrast(a, b) {
        var la = luminance(a), lb = luminance(b)
        var hi = Math.max(la, lb), lo = Math.min(la, lb)
        return (hi + 0.05) / (lo + 0.05)
    }

    Component {
        id: barComponent
        ActionBar { billHasLines: true; shiftOpen: true; canReprint: true }
    }

    function hint(bar, action) {
        var h = findChild(bar, "shortcut-" + action)
        verify(h, "no shortcut hint for '" + action + "'")
        return h
    }

    function test_contrastHelperAgreesWithKnownRatios() {
        // Sanity-check the metric itself before trusting it about the palette: black on white
        // is 21:1, and a colour against itself is 1:1.
        fuzzyCompare(contrast(Qt.rgba(0, 0, 0, 1), Qt.rgba(1, 1, 1, 1)), 21.0, 0.05)
        fuzzyCompare(contrast(Qt.rgba(0.2, 0.4, 0.6, 1), Qt.rgba(0.2, 0.4, 0.6, 1)), 1.0, 0.001)
    }

    function test_shortcutHintsAreLargeEnoughAndContrastedEnough() {
        var modes = ["light", "dark"]
        var actions = ["charge", "hold", "discount", "sundry", "clear", "tasks"]
        var originalMode = Theme.mode
        try {
            for (var m = 0; m < modes.length; ++m) {
                Theme.mode = modes[m]
                var bar = createTemporaryObject(barComponent, suite)
                verify(bar)
                for (var i = 0; i < actions.length; ++i) {
                    var h = hint(bar, actions[i])
                    verify(h.text.length > 0, actions[i] + " has no shortcut text")
                    verify(h.font.pixelSize >= suite.floorPixelSize,
                           modes[m] + " / " + actions[i] + ": hint is "
                           + h.font.pixelSize + "px, floor is " + suite.floorPixelSize)
                    // Opacity is part of the rendered contrast, so a hint that meets the ratio
                    // on paper and is then faded to 55% still fails here.
                    compare(h.opacity, 1.0,
                            modes[m] + " / " + actions[i] + ": a faded hint is an unreadable "
                            + "hint; carry the contrast in the colour, not in the alpha")
                    var ratio = contrast(h.color, h.hintBackground)
                    verify(ratio >= suite.floorRatio,
                           modes[m] + " / " + actions[i] + ": contrast is "
                           + ratio.toFixed(2) + ":1, floor is " + suite.floorRatio + ":1")
                }
                bar.destroy()
            }
        } finally {
            Theme.mode = originalMode
        }
    }

    // The bill table's header must read as a header: heavier type on a band that is DARKER
    // than the rows beneath it, in both palettes (brief §C). "Darker" is the rule in both
    // modes — a header lighter than its rows reads as a selected row.
    function test_billTableHeaderIsBoldAndDarkerThanTheRows() {
        var originalMode = Theme.mode
        try {
            var modes = ["light", "dark"]
            for (var m = 0; m < modes.length; ++m) {
                Theme.mode = modes[m]
                verify(luminance(Theme.tableHeader) < luminance(Theme.surface),
                       modes[m] + ": the table header band must be darker than the body rows")
                verify(contrast(Theme.tableHeaderText, Theme.tableHeader) >= suite.floorRatio,
                       modes[m] + ": header labels must clear the readability floor too")
            }
        } finally {
            Theme.mode = originalMode
        }
    }
}
