import QtQuick
import QtTest
import Blissmont.Shell

// tst_Icon.qml — the one icon component resolves real glyphs (brief §B).
//
// tests/unit/CarbonIconsTest.cpp proves the vocabulary and the rasteriser in isolation. This
// proves the LAST mile, which that cannot reach: the URL components/Icon.qml builds, the
// `carbon` provider being registered on the engine, and the vendored SVGs being reachable at
// the resource alias the QML module gives them. All three were silent failures before — an
// unregistered provider or a misaligned alias shows up as a blank square and nothing else.
TestCase {
    id: suite
    name: "Icon"
    when: windowShown

    Component {
        id: iconComponent
        Icon {}
    }

    function image(icon) {
        var img = findChild(icon, "icon-image")
        verify(img, "Icon has no image child")
        return img
    }

    function test_everyIconTheShellBindsToLoads_data() {
        return [
            // The bottom bar's seven verbs.
            { tag: "charge", name: "charge" },
            { tag: "hold", name: "hold" },
            { tag: "discount", name: "discount" },
            { tag: "sundry", name: "sundry" },
            { tag: "print", name: "print" },
            { tag: "void", name: "void" },
            { tag: "tasks", name: "tasks" },
            // The Tasks launcher, Exit included.
            { tag: "history", name: "history" },
            { tag: "payout", name: "payout" },
            { tag: "cashin", name: "cashin" },
            { tag: "opendrawer", name: "opendrawer" },
            { tag: "xreport", name: "xreport" },
            { tag: "zreport", name: "zreport" },
            { tag: "beginday", name: "beginday" },
            { tag: "closeshift", name: "closeshift" },
            { tag: "calculator", name: "calculator" },
            { tag: "settings", name: "settings" },
            { tag: "exit", name: "exit" },
            // Search panel toggles and shared controls.
            { tag: "search", name: "search" },
            { tag: "barcode", name: "barcode" },
            { tag: "list", name: "list" },
            { tag: "grid", name: "grid" },
            { tag: "plus", name: "plus" },
            { tag: "minus", name: "minus" },
            { tag: "check", name: "check" },
            { tag: "close", name: "close" },
            { tag: "customer", name: "customer" },
            { tag: "scale", name: "scale" },
        ]
    }

    function test_everyIconTheShellBindsToLoads(row) {
        var icon = createTemporaryObject(iconComponent, suite,
                                         { name: row.name, size: 26, color: "#ffffff" })
        verify(icon)
        var img = image(icon)
        tryCompare(img, "status", Image.Ready, 2000,
                   "icon '" + row.name + "' did not load: " + img.source)
        verify(img.sourceSize.width > 0)
    }

    // An unknown name must FAIL, not draw a stand-in. A fallback glyph is how a wrong icon
    // ships: it looks deliberate.
    function test_anUnknownNameFailsVisibly() {
        var icon = createTemporaryObject(iconComponent, suite,
                                         { name: "definitely-not-an-icon", size: 26 })
        verify(icon)
        tryCompare(image(icon), "status", Image.Error, 2000)
    }

    // An empty name is the DEFAULT (an Icon whose name has not been bound yet) and must be
    // quiet — no request, no error, nothing drawn.
    function test_anEmptyNameRequestsNothing() {
        var icon = createTemporaryObject(iconComponent, suite, { size: 26 })
        verify(icon)
        compare(image(icon).status, Image.Null)
    }
}
