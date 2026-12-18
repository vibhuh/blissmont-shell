import QtQuick
import QtTest
import Blissmont.Shell

// tests/qml/tst_BrandMark.qml — the mark in the top bar.
//
// The colour rule is proved against real pixels in C++ (tests/unit/BrandMarkTest.cpp). Here:
// that the mark is where it was asked to be, at the size it was asked to be, and that it
// follows the theme rather than being hard-coded to one of them.
TestCase {
    id: suite
    name: "BrandMark"
    when: windowShown

    Component {
        id: barComponent
        TopBar { width: 900; storeName: "Mount Road"; registerName: "Counter 2" }
    }
    Component {
        id: markComponent
        BrandMark { size: 40 }
    }

    function test_theMarkLeadsTheTopBarAndSitsOnTheTextsOwnHeight() {
        const bar = createTemporaryObject(barComponent, suite)
        verify(bar)
        const mark = findChild(bar, "brand-mark")
        verify(mark, "there is no brand mark in the top bar")

        verify(mark.x >= 0)
        verify(mark.width > 0 && mark.height > 0, "the mark has no size, so nothing is drawn")

        // Sized to the bar's line of text, not to the bar: a 44px-tall mark in a 44px bar
        // would touch both edges and dwarf the wordmark beside it.
        verify(mark.height < bar.height,
               "the mark is as tall as the whole bar — it was asked for the text height")
        verify(mark.height >= Theme.fontBody * 0.8,
               "the mark is smaller than the text it leads")
    }

    function test_itIsTheFirstThingInTheBar() {
        const bar = createTemporaryObject(barComponent, suite)
        const mark = findChild(bar, "brand-mark")
        verify(mark)

        // Nothing that draws anything starts to the left of it.
        var leftmost = mark
        for (var i = 0; i < bar.children.length; ++i) {
            const row = bar.children[i]
            for (var j = 0; j < row.children.length; ++j) {
                const child = row.children[j]
                if (child.width > 0 && child.height > 0 && child.visible
                        && child.x < leftmost.x) {
                    leftmost = child
                }
            }
        }
        compare(leftmost.objectName, "brand-mark",
                "something is drawn to the left of the brand mark")
    }

    function test_itKeepsItsShapeAtAnySize_data() {
        return [{ tag: "bar", size: 14 }, { tag: "medium", size: 40 },
                { tag: "large", size: 120 }]
    }

    function test_itKeepsItsShapeAtAnySize(data) {
        const mark = createTemporaryObject(markComponent, suite, { size: data.size })
        verify(mark)
        compare(mark.height, data.size)
        // 1200x485 from the file's viewBox. A mark stretched to fit is a different mark.
        // The width is a whole number of pixels, so at small sizes the ratio can only be as
        // exact as one pixel allows — hence the tolerance scaling with the size.
        fuzzyCompare(mark.width / mark.height, 1200 / 485, 1.0 / data.size + 0.001)
        compare(mark.width, Math.round(data.size * 1200 / 485))
    }

    // The mountain takes the theme's ink from one vendored file. If this ever reads a literal,
    // someone has hand-coloured a copy.
    function test_theInkFollowsTheThemeRatherThanBeingPickedByHand_data() {
        return [{ tag: "light", mode: "light" }, { tag: "dark", mode: "dark" }]
    }

    function test_theInkFollowsTheThemeRatherThanBeingPickedByHand(data) {
        const previous = Theme.mode
        Theme.mode = data.mode
        try {
            const bar = createTemporaryObject(barComponent, suite)
            const mark = findChild(bar, "brand-mark")
            verify(mark)
            compare(mark.color, Theme.text,
                    "the mark's ink is not the theme's text colour in " + data.mode + " mode")

            const image = findChild(mark, "brand-image")
            verify(image, "the mark renders nothing")
            verify(image.source.toString().indexOf("image://brand/") === 0,
                   "the mark is not coming through the brand provider")
            verify(image.status === Image.Ready,
                   "the mark failed to load: " + image.source)
        } finally {
            Theme.mode = previous
        }
    }
}
