pragma Singleton
import QtQuick
import Blissmont.Shell

// theme/Theme.qml — design tokens (spec §2): 8pt spacing, IBM Plex typography, colors.
// Single source of truth for visual constants; every component reads from here.
//
// LIGHT / DARK (SHELL_KEYBOARD_LOOKUP brief, Part 2): the shell was dark-only; retail counters
// are often bright-lit. Colors now resolve through `mode` (light | dark) over two CONSIDERED
// palettes (not a naive invert) — each with its own text/border/accent and, critically, its own
// selected-row highlight so the keyboard lookup's highlight (Part 1) stays clearly visible in
// both. `mode` DEFAULTS from Configuration (ConfigService.themeMode) and is live-switchable
// without restart: Theme.toggle() (or any assignment to `mode`) breaks the config binding and
// flips every bound color instantly. User intent wins — a later config rehydrate won't stomp a
// manual toggle.
QtObject {
    id: theme

    // Active palette. Initial value binds to the configured default; assigning it (toggle())
    // switches live and detaches from config (so the user's choice sticks for the session).
    property string mode: ConfigService.themeMode      // "light" | "dark"
    function toggle() { mode = (mode === "light" ? "dark" : "light") }
    readonly property bool isDark: mode === "dark"

    // Spacing — 8pt scale. A single, consistent scale (Phase 3): use these everywhere so
    // density reads evenly. xs=4 · sm=8 · md=12 · lg=16 · xl=24 · xxl=32.
    readonly property int spaceXs: 4
    readonly property int unit: 8      // sm
    readonly property int spaceMd: 12
    readonly property int gap: 16      // lg
    readonly property int pad: 16
    readonly property int spaceXl: 24
    readonly property int spaceXxl: 32
    readonly property int radius: 6
    readonly property int radiusSmall: 4

    // Interaction sizing.
    readonly property int touchMin: 64   // grid quick-key minimum touch target (spec §quick-keys)
    readonly property int actionButton: 56 // bottom action-bar uniform button edge
    readonly property int iconButton: 32  // inline icon control (scope toggle, list/grid toggle)
    readonly property int chipHeight: 30  // category chip
    readonly property int rowHeight: 40   // bill-grid row (Phase 3: even table density)

    // Icon sizing (one icon family — components/Icon.qml). Stroke-based, themed.
    // Sized up (R2.2) so icons scan at arm's length on an all-day workstation — the
    // bottom action bar (iconMd) and inline line markers (iconSm) read clearly without
    // crowding their controls. One family, uniform stroke.
    readonly property int iconSm: 18
    readonly property int iconMd: 26
    readonly property int iconLg: 30

    // ── Palettes ─────────────────────────────────────────────────────────────
    // Dark — the original values, kept as the dark palette.
    readonly property Palette dark: Palette {
        bg: "#0f1115"
        surface: "#1a1d23"
        surfaceAlt: "#23272f"
        border: "#2a2f37"
        divider: "#21262e"   // subtle in-panel separator (lighter than border)
        text: "#e8eaed"
        textMuted: "#9aa0a6"
        accent: "#3b82f6"
        ok: "#22c55e"
        warn: "#f59e0b"
        danger: "#ef4444"
        selectionBg: "#27406b"   // keyboard-highlight band (clear on dark)
        selectionText: "#ffffff"
        // Table header band — DARKER than `surface` (the body rows), so a column header reads
        // as a header and not as a selected row. In the dark palette that means going down to
        // the window background; surfaceAlt is LIGHTER than surface here and would have read
        // as a highlight.
        tableHeader: "#0b0d11"
        // Control surfaces. An ENABLED secondary button needs a real face: the bar used to
        // draw one as a transparent box with a grey border, which is the same thing it drew
        // for a disabled one at 0.45 opacity — so "off" looked like "on". These three are that
        // face at rest / hover / press.
        control: "#2b313b"
        controlHover: "#39414e"
        controlPressed: "#232931"
        // A disabled control is a FLAT, recessed patch — no face, no border to speak of —
        // which is a different thing from a face, not a fainter one.
        controlDisabled: "#191c22"
    }
    // Light — its own considered values (contrast-checked), not an inversion.
    readonly property Palette light: Palette {
        bg: "#f5f6f8"
        surface: "#ffffff"
        surfaceAlt: "#e7eaef"
        border: "#d2d6dc"
        divider: "#eaedf1"   // subtle in-panel separator (lighter than border)
        text: "#15181d"
        textMuted: "#5b6168"
        accent: "#2563eb"
        ok: "#16a34a"
        warn: "#b45309"
        danger: "#dc2626"
        selectionBg: "#cfe0fb"   // keyboard-highlight band (clear on light)
        selectionText: "#0b2e6b"
        // Table header band — darker than the white body rows (see the dark palette's note).
        tableHeader: "#dfe3ea"
        // Control surfaces (see the dark palette's note).
        // A live secondary button is a CHIP on the white bar, not a tint of it. The first
        // values here (#e9ecf1 and a #f0f1f4 disabled) were 1.8 L* apart — different colours,
        // the same surface to the eye, which is the original defect wearing new numbers.
        // These sit ~10 L* below the disabled patch and ~15 below the bar.
        control: "#cfd6e1"
        controlHover: "#bfc9d9"
        controlPressed: "#adb9cd"
        controlDisabled: "#f0f1f4"
    }
    readonly property Palette palette: isDark ? dark : light

    // ── Color tokens (resolve through the active palette) ─────────────────────
    readonly property color bg: palette.bg
    readonly property color surface: palette.surface
    readonly property color surfaceAlt: palette.surfaceAlt
    readonly property color border: palette.border
    readonly property color divider: palette.divider
    readonly property color text: palette.text
    readonly property color textMuted: palette.textMuted
    readonly property color accent: palette.accent
    readonly property color ok: palette.ok
    readonly property color warn: palette.warn
    readonly property color danger: palette.danger
    // Selected-row highlight for the keyboard lookup (Part 1) — visible in BOTH modes.
    readonly property color selectionBg: palette.selectionBg
    readonly property color selectionText: palette.selectionText
    // Bill-table header band + its label colour (always darker than the body rows).
    readonly property color tableHeader: palette.tableHeader
    readonly property color tableHeaderText: palette.text
    // Control (secondary button) surfaces: rest / hover / pressed / disabled.
    readonly property color control: palette.control
    readonly property color controlHover: palette.controlHover
    readonly property color controlPressed: palette.controlPressed
    readonly property color controlDisabled: palette.controlDisabled

    // Typography — IBM Plex (spec §2); system fallback if unavailable.
    readonly property string fontFamily: "IBM Plex Sans"
    readonly property string monoFamily: "IBM Plex Mono"
    readonly property int fontSmall: 12   // sublines (HSN·GST%), chips, secondary labels
    readonly property int fontBody: 14
    readonly property int fontMedium: 16  // emphasised body (item name, customer name)
    readonly property int fontLarge: 20
    readonly property int fontTotal: 28
    readonly property int fontGrand: 42   // the Grand Total — the most prominent number on screen (Tier 1.2: ~24% larger)

    // ── Readability floor ─────────────────────────────────────────────────────
    // The house minimum for any text a cashier must READ rather than glance at: 12px, and a
    // 7:1 contrast ratio against whatever it sits on (WCAG AAA for body text). It is a TOKEN
    // and not a convention in a comment because it is asserted — tests/qml/tst_Readability.qml
    // computes the ratio from these palettes and fails a tweak that drops below it. The
    // shortcut hints on the action bar were 10px at 55% opacity before this existed.
    // Smallest difference in CIE lightness (L*) that still reads as two different surfaces —
    // used for the live/dead separation on the action bar. L*, not a contrast ratio: ratios
    // compress near white, where two greys 1.05:1 apart look identical on a shop floor.
    readonly property real surfaceSeparation: 8
    readonly property int fontHint: 12
    readonly property real contrastFloor: 7.0

    // Focus ring width for keyboard focus (visualFocus). A keyboard-first till must show where
    // the keyboard is, and must show it with something other than a colour change alone.
    readonly property int focusRing: 2
}
