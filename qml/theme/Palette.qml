import QtQuick

// theme/Palette.qml — the shape of ONE palette.
//
// Theme.qml used to declare its two palettes as bare inline `QtObject`s. That worked at
// runtime and was invisible to tooling: qmllint types an inline QtObject as QObject, so every
// one of the two dozen `palette.<token>` reads in Theme.qml was reported as a member that does
// not exist, and the warnings were numerous enough to be scrolled past — which is how a REAL
// missing-property defect hides. Declaring the shape once makes `palette` a typed thing.
//
// The properties are `required`, deliberately: a palette that forgets a token is then a load
// error naming the token, not a colour that silently resolves to transparent in one mode only.
QtObject {
    // Surfaces, back to front.
    required property color bg          // the window itself
    required property color surface     // panels, cards, table body rows
    required property color surfaceAlt  // raised/selected rows, popovers
    required property color border
    required property color divider     // subtle in-panel separator (lighter than border)

    // Type.
    required property color text
    required property color textMuted

    // Meaning.
    required property color accent
    required property color ok
    required property color warn
    required property color danger

    // Keyboard-lookup highlight band — must stay clearly visible in BOTH modes, which is why
    // the two palettes are considered pairs rather than inversions of each other.
    required property color selectionBg
    required property color selectionText

    // The bill table's header band. DARKER than `surface` (the body rows) in both palettes, so
    // a column header reads as a header and not as a selected row — in the dark palette that
    // means going below the surface, not above it.
    required property color tableHeader

    // Control (secondary button) surfaces: rest / hover / pressed, and the flat recessed patch
    // a DISABLED control becomes. Four distinct values, because an enabled control drawn as a
    // disabled one at higher opacity is the defect these replaced.
    required property color control
    required property color controlHover
    required property color controlPressed
    required property color controlDisabled
}
