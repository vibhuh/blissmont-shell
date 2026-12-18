import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Blissmont.Shell

// components/TopBar.qml — zone 1 (spec layout): brand mark · store · counter · bill# on the
// left, shift state + the ONE connectivity badge on the right. Identity is projected over the terminal
// contract (R1.5, contracts v1.6.0): the host binds storeName + registerName from config,
// billNo from the cart snapshot's next receipt number, and shiftState from the engine's
// real shift state. Each falls back to a clearly-muted placeholder until projected; the
// connection indicator is live (ConnectionService) and lives ONLY here — the status line used
// to carry a second dot bound to the same property, which cost a reader a glance to learn
// nothing. See components/ConnectionBadge.qml for what this one actually reports.
Rectangle {
    id: bar
    property string storeName: ""
    property string registerName: ""
    property string billNo: ""
    property string shiftState: ""

    implicitHeight: 44
    color: Theme.surface
    radius: Theme.radius
    border.color: Theme.border

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pad
        anchors.rightMargin: Theme.pad
        spacing: Theme.gap

        // ── Identity (left) ───────────────────────────────────────────────────
        // The mark leads the bar, at the height of the line of text beside it (not of the bar,
        // which would make it loom over its own wordmark) and on the text's own baseline box,
        // so it reads as the first word rather than as decoration pinned to a corner. Width
        // follows its viewBox — the mark is wide, and squashing it to a square would be a
        // different mark.
        BrandMark {
            objectName: "brand-mark"
            size: storeText.contentHeight
            color: Theme.text
            Layout.alignment: Qt.AlignVCenter
        }
        Text {
            id: storeText
            text: bar.storeName !== "" ? bar.storeName : qsTr("Store")
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            font.bold: true
        }
        Text { text: "·"; color: Theme.border; font.pixelSize: Theme.fontBody }
        Text {
            text: bar.registerName !== "" ? bar.registerName : qsTr("Counter —")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
        }
        Text { text: "·"; color: Theme.border; font.pixelSize: Theme.fontBody }
        Text {
            text: bar.billNo !== "" ? qsTr("Bill %1").arg(bar.billNo) : qsTr("New bill")
            color: Theme.textMuted
            font.family: Theme.monoFamily
            font.pixelSize: Theme.fontBody
        }

        Item { Layout.fillWidth: true }

        // ── Theme toggle (live light/dark switch, no restart) ─────────────────
        AbstractButton {
            id: themeBtn
            implicitWidth: Theme.iconButton
            implicitHeight: Theme.iconButton
            hoverEnabled: true
            onClicked: Theme.toggle()
            contentItem: Text {
                text: Theme.isDark ? "☀" : "☾"   // sun → go light; moon → go dark
                color: Theme.text
                font.pixelSize: Theme.fontBody
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                radius: Theme.radius
                color: themeBtn.hovered ? Theme.surfaceAlt : "transparent"
                border.color: themeBtn.hovered ? Theme.accent : Theme.border
            }
            ToolTip.text: Theme.isDark ? qsTr("Switch to light theme")
                                       : qsTr("Switch to dark theme")
            ToolTip.visible: hovered
            ToolTip.delay: 300
        }
        Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 18; color: Theme.border }

        // ── Shift state + connection (right) ──────────────────────────────────
        Text {
            text: bar.shiftState !== "" ? bar.shiftState : qsTr("No shift")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
        }
        Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 18; color: Theme.border }
        ConnectionBadge { Layout.alignment: Qt.AlignVCenter }
    }
}
