import QtQuick
import Blissmont.Shell

// components/Icon.qml — the ONE icon component. Every glyph in the shell comes from here, so
// weight, grid and optical size stay consistent across the sale screen, the panels, the Tasks
// launcher and the settings page.
//
// The family is IBM CARBON (Apache-2.0). The licence and the untouched 32×32 SVGs are vendored
// under qml/icons/carbon/ — only the icons this shell actually draws — and are rasterised and
// tinted by the `carbon` image provider (src/view/CarbonIconProvider), which also owns the
// table mapping the shell's own names ("charge", "void", "exit") to Carbon's file stems.
//
// This replaced a string table of hand-typed stroke paths. Carbon's glyphs are FILLED, come as
// several paths per icon and sometimes carry a transform, so re-typing them as single stroked
// outlines produced approximations of Carbon rather than Carbon — and nothing in a QML string
// table can be tested. Consuming the shipped SVGs means an icon is either the real one or a
// failing test (tests/unit/CarbonIconProviderTest.cpp walks every name in the vocabulary).
//
// Set `name`, `color`, `size`. An unknown name draws nothing and logs under
// blissmont.shell.icon — it is never a silently blank square.
Item {
    id: root
    property string name: ""
    property color color: Theme.text
    property real size: Theme.iconMd

    implicitWidth: size
    implicitHeight: size

    Image {
        objectName: "icon-image"
        anchors.fill: parent
        // The colour travels in the URL PATH (a '#' would open a URL fragment, and a query
        // string is not guaranteed to reach an image provider's id), so the pixmap cache keys
        // on (name, colour, size) and a theme flip simply requests a different image.
        source: root.name === "" ? ""
              : "image://carbon/" + root.name + "/" + root.color.toString().substring(1)
        // Rasterise at device pixels and let the item scale down: a 26pt icon on a 2× panel is
        // asked for at 52px, not blurred up from 26.
        sourceSize.width: Math.round(root.size * Screen.devicePixelRatio)
        sourceSize.height: Math.round(root.size * Screen.devicePixelRatio)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: false
    }
}
