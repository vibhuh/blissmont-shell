import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Blissmont.Shell

// components/ActionBar.qml — zone 4 (brief §4): the bill-scoped, icon+label, UNIFORM action bar.
// The final set is the seven business verbs of the current bill:
//   Charge (F12) · Hold · Discount · Sundry · Print · Void · Tasks ▾
// "Save" is gone (a software verb, ambiguous in a POS). Sale actions only live here; operational
// actions live under Tasks ▾ (the ▾ marks a menu, not an immediate action).
//
// Each button is an icon (IBM Carbon, via the one Icon component) over a short TEXT LABEL: the
// constantly-used bar earns explicit labels over icon-only-with-tooltip. All seven keep an
// IDENTICAL footprint — equal width via fillWidth, equal height — with consistent icon size and
// spacing. The PRIMARY verb, Charge, is made unmistakable WITHOUT breaking that uniform
// footprint: it alone carries the accent fill and a bold "₹ Charge" label.
//
// ── WHAT CHANGED, AND WHY (buttons brief §A) ─────────────────────────────────
// An ENABLED secondary button used to be a transparent box with a grey border and plain text;
// a DISABLED one was the same box at 0.45 opacity. Two consequences, both measured on the
// till: nothing read as pressable, and "off" looked like "on" — a cashier could not tell from
// across the counter whether Charge was live. So:
//   · enabled secondary  -> a real face (Theme.control) with a border, i.e. a surface
//   · disabled           -> a flat recessed patch (Theme.controlDisabled), no border to speak
//                           of, muted glyph. Different IN KIND, not in opacity.
//   · hover / pressed    -> their own faces; focus -> a visible accent ring, because a
//                           keyboard-first till has to show where the keyboard is.
// The bar still does NOT mutate state: it raises `triggered(name)` and the host (BillingScreen)
// maps the name to a nav/command, so one handler backs these buttons, the Tasks launcher and
// Main.qml's global F-keys.
Rectangle {
    id: bar

    // ── The three inputs the gating reads (host-bound) ───────────────────────
    // billHasLines: the bill holds AT LEAST ONE LINE — an item or a sundry line. It replaces
    // the old `cartActive`, which was derived from the cart STATUS, and that substitution was
    // wrong twice over: a RESUMED held cart reports status "held" with a full basket, so the
    // cashier could not charge, hold, discount or void the bill they had just recalled; and
    // "status is active" is a roundabout way of asking a question the engine answers directly
    // (CartUpdated.item_count — Σ lines, sundry lines included).
    property bool billHasLines: false
    // canReprint == a bill was settled this session, so Print can reprint it.
    property bool canReprint: false
    // shiftOpen == a shift is currently open. Gates Sundry (see below) and the launcher's
    // Begin-Day item.
    property bool shiftOpen: false
    signal triggered(string name)

    // ── The gating rules, named once ─────────────────────────────────────────
    // One readonly property per verb rather than an expression buried in each button, so the
    // rule can be read in one place and asserted in tests/qml/tst_ActionBarGating.qml.
    //
    // Sundry is the one that is NOT about the bill: a sundry charge may START a bill (a
    // delivery fee, a bag, a service charge rung before anything is scanned), so requiring a
    // line first made the one action that creates lines depend on there already being one. It
    // needs an open shift, because taking money at all does.
    readonly property bool canCharge: bar.billHasLines
    readonly property bool canHold: bar.billHasLines
    readonly property bool canDiscount: bar.billHasLines && ConfigService.allowDiscounts
    readonly property bool canVoid: bar.billHasLines
    readonly property bool canSundry: bar.shiftOpen

    // ── The gate, in ONE place ───────────────────────────────────────────────
    // Each button binds its `enabled` to the properties above; the screen asks these two
    // functions before acting on a SHORTCUT. Every bar action also has an F-key wired
    // straight through in Main.qml, and those keys used to skip the gate entirely — F12 on
    // an empty bill opened the tender panel that the greyed-out Charge button was refusing.
    // Gating that only the mouse obeys is decoration.
    function allows(action) {
        switch (action) {
        case "charge":   return bar.canCharge
        case "hold":     return bar.canHold
        case "discount": return bar.canDiscount
        case "clear":    return bar.canVoid        // Void
        case "sundry":   return bar.canSundry
        case "print":    return bar.canReprint
        case "tasks":    return true
        // Not a bar action (a Tasks-menu item, or navigation): the bar has no say.
        default:         return true
        }
    }

    // Why an action is refused, as a sentence for the cashier — empty when it is allowed.
    // The wording lives here, next to the rule it explains, so the key and the button give
    // the same answer and neither can quietly give none.
    function refusal(action) {
        if (bar.allows(action)) return ""
        switch (action) {
        case "charge":   return qsTr("Nothing to charge — scan an item first")
        case "hold":     return qsTr("Nothing to hold — the bill is empty")
        case "clear":    return qsTr("Nothing to void — the bill is empty")
        case "discount": return bar.billHasLines
                                ? qsTr("Discounts are switched off on this till")
                                : qsTr("Add an item before discounting the bill")
        case "sundry":   return qsTr("Open a shift before charging a sundry")
        case "print":    return qsTr("No settled bill to print yet")
        default:         return qsTr("That is not available just now")
        }
    }

    // Open the Tasks launcher — called by the Tasks button and by the host's global shortcut.
    function openTasks() { tasksMenu.popup(tasksBtn, 0, -tasksMenu.height) }

    // Taller than the old icon-only bar to seat the icon + label stack comfortably.
    implicitHeight: Theme.actionButton + Theme.gap + 2 * Theme.unit
    color: Theme.surface
    radius: Theme.radius
    border.color: Theme.border

    // One uniform action button — icon (from the single icon family) stacked over a short text
    // label. All seven stay identical in width AND height; only the colour/weight changes,
    // never the footprint. Restrained palette: only the PRIMARY verb (Charge) carries the
    // accent fill + a bold label; Void carries danger; the rest are neutral filled controls.
    component ActionButton: AbstractButton {
        id: btn
        property string iconName: ""
        property string label: ""
        property string shortcutHint: ""
        property string actionName: ""
        property bool danger: false
        property bool primary: false
        // Addressable by what it DOES, for the gating tests and for assistive tooling.
        objectName: "action-" + actionName
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.actionButton + Theme.gap
        implicitHeight: Theme.actionButton + Theme.gap
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus

        readonly property color fg: !enabled ? Theme.textMuted
                                    : primary ? Theme.selectionText
                                    : danger  ? Theme.danger
                                    : Theme.text

        contentItem: ColumnLayout {
            spacing: Theme.spaceXs
            Icon {
                Layout.alignment: Qt.AlignHCenter
                name: btn.iconName
                color: btn.fg
                size: Theme.iconMd
            }
            Text {
                Layout.alignment: Qt.AlignHCenter
                Layout.fillWidth: true
                text: btn.label
                color: btn.fg
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                // The primary verb reads heavier — bold label on the accent fill.
                font.bold: btn.primary
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }
        }

        background: Rectangle {
            radius: Theme.radius
            // A real surface when the button is live; a flat recessed patch when it is not.
            // No opacity trick anywhere in this expression — that was the defect.
            color: !btn.enabled
                   ? Theme.controlDisabled
                   : btn.primary
                     ? (btn.down ? Qt.darker(Theme.accent, 1.25)
                                 : (btn.hovered ? Qt.lighter(Theme.accent, 1.08) : Theme.accent))
                     : (btn.down ? Theme.controlPressed
                                 : (btn.hovered ? Theme.controlHover : Theme.control))
            border.width: !btn.enabled ? 1 : (btn.primary ? 0 : 1)
            // Disabled borders recede into the surface they sit on; a live button is outlined,
            // and outlined in danger (Void) or accent (the rest) under the pointer.
            border.color: !btn.enabled ? Theme.controlDisabled
                          : (btn.hovered ? (btn.danger ? Theme.danger : Theme.accent)
                                         : Theme.border)

            // Keyboard focus ring. Drawn INSIDE the face rather than as a border colour change,
            // so focus is visible on the accent-filled primary too.
            Rectangle {
                anchors.fill: parent
                anchors.margins: Theme.focusRing
                radius: Theme.radiusSmall
                color: "transparent"
                border.width: Theme.focusRing
                border.color: btn.primary ? Theme.selectionText : Theme.accent
                visible: btn.visualFocus
            }
        }

        // Visible shortcut badge: the keyboard map on the surface, not only in a tooltip.
        // Drawn as a KEYCAP — a chip in the window-background colour carrying text in the
        // normal text colour — for a reason the previous 10px/55%-opacity corner hint shows
        // well: a hint has to clear the house readability floor (Theme.fontHint px,
        // Theme.contrastFloor:1) on EVERY button, and white-on-accent cannot do that on
        // Charge. Putting the hint on its own chip gives one treatment that reads on all seven.
        Rectangle {
            id: hintChip
            visible: btn.shortcutHint !== ""
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: Theme.spaceXs
            anchors.rightMargin: Theme.spaceXs
            width: hintText.implicitWidth + 2 * Theme.spaceXs
            height: hintText.implicitHeight + Theme.spaceXs
            radius: Theme.radiusSmall
            color: Theme.bg
            border.width: 1
            border.color: Theme.border
            opacity: btn.enabled ? 1.0 : 0.6

            Text {
                id: hintText
                objectName: "shortcut-" + btn.actionName
                anchors.centerIn: parent
                // The surface this text is actually rendered on — read by the readability test
                // so the asserted contrast is the one a cashier sees, not one computed against
                // whatever surface a reader assumed.
                readonly property color hintBackground: hintChip.color
                text: btn.shortcutHint
                color: Theme.text
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontHint
                font.bold: true
            }
        }

        // Tooltip: hover (desktop) + long-press (touch). The full label + shortcut live here.
        ToolTip.text: btn.shortcutHint !== "" ? btn.label + "   (" + btn.shortcutHint + ")"
                                              : btn.label
        ToolTip.visible: hovered || longPress.pressed
        ToolTip.delay: 300
        TapHandler {
            id: longPress
            acceptedDevices: PointerDevice.TouchScreen
            longPressThreshold: 0.5
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.unit
        spacing: Theme.unit

        ActionButton {
            actionName: "charge"; iconName: "charge"; primary: true
            label: Format.currencySymbol + qsTr(" Charge"); shortcutHint: "F12"
            enabled: bar.canCharge; onClicked: bar.triggered("charge")
        }
        ActionButton {
            actionName: "hold"; iconName: "hold"; label: qsTr("Hold"); shortcutHint: "F7"
            enabled: bar.canHold; onClicked: bar.triggered("hold")
        }
        ActionButton {
            actionName: "discount"; iconName: "discount"; label: qsTr("Discount")
            shortcutHint: "Ctrl+D"
            enabled: bar.canDiscount; onClicked: bar.triggered("discount")
        }
        ActionButton {
            actionName: "sundry"; iconName: "sundry"; label: qsTr("Sundry"); shortcutHint: "F6"
            enabled: bar.canSundry; onClicked: bar.triggered("sundry")
        }
        ActionButton {
            actionName: "print"; iconName: "print"; label: qsTr("Print"); shortcutHint: ""
            enabled: bar.canReprint; onClicked: bar.triggered("print")
        }
        ActionButton {
            actionName: "clear"; iconName: "void"; label: qsTr("Void"); shortcutHint: "F3"
            danger: true; enabled: bar.canVoid; onClicked: bar.triggered("clear")
        }
        ActionButton {
            id: tasksBtn
            actionName: "tasks"; iconName: "tasks"; label: qsTr("Tasks ▾"); shortcutHint: "F10"
            enabled: true; onClicked: bar.openTasks()
        }
    }

    // The Tasks launcher popup (brief §5). Selecting an item closes the menu (Menu does that)
    // and re-raises the chosen action through the bar's own triggered(name), so the host maps
    // Tasks actions with the same handler as the bar buttons and F-keys.
    TasksMenu {
        id: tasksMenu
        shiftOpen: bar.shiftOpen
        onSelected: (action) => bar.triggered(action)
    }
}
