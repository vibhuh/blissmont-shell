pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Blissmont.Shell

// components/TasksMenu.qml — the Tasks launcher (brief §5). A lightweight popup menu (NOT a
// modal, NOT a workspace): pick an item → the menu closes → the host opens that workflow's
// right-side panel/screen or runs the immediate action. "Menus choose, panels work." Each item
// raises `selected(action)`; the host (BillingScreen.doAction) maps the action to a nav/command.
// Payout is gated on payout_enabled, exactly as its Ctrl+O shortcut is.
//
// Every item carries an ICON that matches its function, from the one icon family (IBM Carbon
// via components/Icon.qml). A menu where some rows have icons and some do not reads as a menu
// that was half finished, and the icons are what let a cashier who uses two of these eleven
// items daily find them without reading.
//
// ── EXIT (brief §D) ──────────────────────────────────────────────────────────
// Ruled: any cashier may leave the shell, no PIN. It is the LAST item, alone in its own group
// after a separator, and it carries NO hotkey — the one thing worse than not being able to quit
// is quitting by reflex, mid-bill, with a customer at the counter. The guard and the
// confirmation live in components/ExitGuard.qml, reached through the host, because the window's
// own close button (× / Alt+F4) has to go through exactly the same gate: one way out, not two.
Menu {
    id: menu
    signal selected(string action)

    // Whether a shift is currently open — gates Begin Day (open a shift only when none is open).
    property bool shiftOpen: false

    // Themed surface for the popup.
    background: Rectangle {
        implicitWidth: 260
        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radius
    }

    // One uniform, themed entry: icon, then label. Touch/keyboard activatable; closes the menu
    // on click (Menu does that), then raises the chosen action to the host.
    component TaskItem: MenuItem {
        id: mi
        // NB: not "action" — AbstractButton.action is FINAL and cannot be overridden.
        property string taskAction: ""
        property string iconName: ""
        // Tasks items have no F-keys of their own today; the property exists so the Exit rule
        // ("no hotkey, ever") is something a test can assert rather than infer from absence.
        property string shortcutHint: ""
        property bool danger: false
        objectName: "task-" + taskAction
        height: visible ? Theme.actionButton : 0

        readonly property color fg: !enabled ? Theme.textMuted
                                    : danger ? Theme.danger
                                    : Theme.text

        contentItem: RowLayout {
            spacing: Theme.spaceMd
            Icon {
                Layout.leftMargin: Theme.unit
                Layout.alignment: Qt.AlignVCenter
                name: mi.iconName
                color: mi.fg
                size: Theme.iconSm
            }
            Text {
                Layout.fillWidth: true
                text: mi.text
                color: mi.fg
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            Text {
                visible: mi.shortcutHint !== ""
                Layout.rightMargin: Theme.unit
                text: mi.shortcutHint
                color: Theme.textMuted
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontHint
            }
        }
        background: Rectangle {
            color: mi.highlighted ? Theme.surfaceAlt : "transparent"
            radius: Theme.radiusSmall
        }
        onTriggered: menu.selected(mi.taskAction)
    }

    TaskItem { text: qsTr("History");     taskAction: "history";    iconName: "history" }
    TaskItem { text: qsTr("Payout");      taskAction: "payout";     iconName: "payout"
               enabled: ConfigService.payoutEnabled }
    TaskItem { text: qsTr("Cash In");     taskAction: "cashin";     iconName: "cashin" }
    MenuSeparator {}
    TaskItem { text: qsTr("Open Drawer"); taskAction: "opendrawer"; iconName: "opendrawer" }
    TaskItem { text: qsTr("X Report");    taskAction: "xreport";    iconName: "xreport" }
    // Shift / day lifecycle (UX §12). Begin Day opens a shift (only when none is open);
    // Close Shift ends the open one; Z Report closes the store's day.
    // In SINGLE shift-management mode there is no explicit shift lifecycle — the register is
    // opened implicitly (auto Open-Register prompt) and closed at EOD — so these two items are
    // hidden (register-session slice, contracts v1.10.0). Z Report (the day close) stays in
    // every mode.
    TaskItem { text: qsTr("Begin Day");   taskAction: "beginday";   iconName: "beginday"
               enabled: !menu.shiftOpen
               visible: ConfigService.shiftManagementMode !== "single" }
    TaskItem { text: qsTr("Close Shift"); taskAction: "closeshift"; iconName: "closeshift"
               enabled: menu.shiftOpen
               visible: ConfigService.shiftManagementMode !== "single" }
    TaskItem { text: qsTr("Z Report");    taskAction: "zreport";    iconName: "zreport" }
    MenuSeparator {}
    TaskItem { text: qsTr("Calculator");  taskAction: "calculator"; iconName: "calculator" }
    TaskItem { text: qsTr("Settings");    taskAction: "settings";   iconName: "settings" }
    // ── Leaving the shell: its own group, at the end, no hotkey. ──
    MenuSeparator {}
    TaskItem { text: qsTr("Exit");        taskAction: "exit";       iconName: "exit" }
}
