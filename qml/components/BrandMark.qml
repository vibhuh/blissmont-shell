import QtQuick
import Blissmont.Shell

// components/BrandMark.qml — the BlissMont symbol, themed.
//
// One vendored file (qml/icons/brand/blissmont-symbol.svg, byte-identical to the supplied
// mark, provenance metadata and all) rendered through `image://brand/<rrggbb>`. The sun arc
// is a brand-fixed gold baked into the file; the mountain is `fill="currentColor"` and takes
// the ink given here, which defaults to the theme's text colour. So the mark is dark on the
// light palette and light on the dark one, from one asset and with no colour hard-coded in
// QML — see src/view/BrandMark.cpp for why resolving the token beats tinting the result.
Item {
    id: root

    // The ink the mountain takes. A Theme token at every call site.
    property color color: Theme.text
    // The mark's drawn HEIGHT; the width follows the viewBox, so it is never squashed.
    property real size: Theme.fontBody

    readonly property real aspectRatio: 1200 / 485

    implicitHeight: root.size
    implicitWidth: Math.round(root.size * root.aspectRatio)

    Image {
        objectName: "brand-image"
        anchors.fill: parent
        source: "image://brand/" + root.color.toString().substring(1)
        sourceSize.height: Math.round(root.size * Screen.devicePixelRatio)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: false
    }
}
