import QtQuick
import QtQuick.Layouts
import Blissmont.Shell

// components/ConnectionBadge.qml — the ONE connectivity indicator, top-right.
//
// There used to be two, in the top bar and the status line, both bound to
// ConnectionService.connected — the same fact drawn twice, and not the fact that matters.
// "Online" to a cashier means the shop's sales are getting OUT, to the server; whether the
// shell can reach an engine on the same box is a different question with a different fix.
// ConnectionService.linkState distinguishes them from the engine's own signals (see its
// header); this draws the answer.
//
// Icon AND label in every state, never colour alone: the till is read across a counter, in
// daylight, by whoever is on shift, and a colour-blind cashier has to be told the same thing
// as everyone else. Colour only reinforces, and it escalates the way the trouble does —
// muted when the till is fine or catching up, warn when it is selling but not syncing (a
// "get this looked at"), danger only when the till cannot ring a sale at all.
RowLayout {
    id: badge

    readonly property string state: ConnectionService.linkState
    readonly property string label: ConnectionService.linkText

    readonly property string iconName: badge.state === "online" ? "cloud"
                                     : badge.state === "syncing" ? "cloudUpload"
                                     : badge.state === "offline" ? "cloudOffline"
                                     : "signalOff"

    readonly property color tone: badge.state === "disconnected" ? Theme.danger
                                : badge.state === "offline" ? Theme.warn
                                : Theme.textMuted

    objectName: "connection-badge"
    spacing: Theme.unit

    Icon {
        objectName: "connection-icon"
        name: badge.iconName
        color: badge.tone
        size: Theme.fontBody + 2
    }
    Text {
        objectName: "connection-label"
        text: badge.label
        color: badge.tone
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
    }
}
