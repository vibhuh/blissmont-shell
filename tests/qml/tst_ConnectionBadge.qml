import QtQuick
import QtTest
import Blissmont.Shell

// tests/qml/tst_ConnectionBadge.qml — the one connectivity indicator.
//
// The state machine itself is proved in C++ (tests/unit/ConnectionServiceTest.cpp). What is
// proved here is the thing only the view can get wrong: that each state is legible WITHOUT
// its colour, and that the status line no longer repeats any of it.
TestCase {
    id: suite
    name: "ConnectionBadge"
    when: windowShown

    Component {
        id: badgeComponent
        ConnectionBadge {}
    }
    Component {
        id: statusComponent
        StatusLine { message: "Ready" }
    }

    function setEngineState(connected, serverOnline, pending) {
        ConnectionService.setConnected(connected)
        ConnectionService.applySyncStatus(serverOnline, pending, false, "", false, 0)
    }

    function cleanup() {
        setEngineState(false, false, 0)
    }

    function stateRows() {
        return [
            { tag: "online", connected: true, server: true, pending: 0, state: "online" },
            { tag: "syncing", connected: true, server: true, pending: 4, state: "syncing" },
            { tag: "offline", connected: true, server: false, pending: 4, state: "offline" },
            { tag: "no engine", connected: false, server: true, pending: 0,
              state: "disconnected" }
        ]
    }

    function test_everyStateCarriesAnIconAndWords_data() { return suite.stateRows() }

    function test_everyStateCarriesAnIconAndWords(data) {
        suite.setEngineState(data.connected, data.server, data.pending)
        const badge = createTemporaryObject(badgeComponent, suite)
        verify(badge)

        compare(badge.state, data.state)

        const icon = findChild(badge, "connection-icon")
        const label = findChild(badge, "connection-label")
        verify(icon, "no icon — the badge would be colour alone")
        verify(label, "no label — the badge would be an unexplained glyph")
        // That it takes space AND that its glyph actually resolved: an Icon whose name is
        // missing from the vocabulary table lays out at full size and draws nothing, which
        // would leave the badge as wording plus a colour.
        tryVerify(() => icon.width > 0 && icon.height > 0, 2000,
                  "the icon takes no space")
        const glyph = findChild(icon, "icon-image")
        verify(glyph, "the icon has no image")
        tryVerify(() => glyph.status === Image.Ready, 2000,
                  "the glyph for state '" + data.state + "' did not load: " + glyph.source)
        verify(label.text.length > 0, "the label says nothing")
    }

    // The point of the rule. Render every state in greyscale — i.e. ignore every colour — and
    // a cashier must STILL be able to tell them apart, by glyph and by sentence.
    function test_theStatesAreToldApartWithNoColourAtAll() {
        var glyphs = {}
        var words = {}
        const rows = suite.stateRows()

        for (var i = 0; i < rows.length; ++i) {
            suite.setEngineState(rows[i].connected, rows[i].server, rows[i].pending)
            const badge = createTemporaryObject(badgeComponent, suite)
            verify(badge)

            const glyph = badge.iconName
            const text = findChild(badge, "connection-label").text

            verify(glyphs[glyph] === undefined,
                   "'" + rows[i].tag + "' reuses the glyph of '" + glyphs[glyph]
                   + "' — the two states are then told apart by colour alone")
            verify(words[text] === undefined,
                   "'" + rows[i].tag + "' reuses the wording of '" + words[text] + "'")
            glyphs[glyph] = rows[i].tag
            words[text] = rows[i].tag
            badge.destroy()
        }
    }

    // A till that cannot ring a sale and a till that is selling but not syncing are different
    // emergencies, and the shop reacts differently to each.
    function test_colourEscalatesWithWhatIsActuallyBroken() {
        suite.setEngineState(true, true, 0)
        const ok = createTemporaryObject(badgeComponent, suite)
        compare(ok.tone, Theme.textMuted, "a healthy till should not shout")
        ok.destroy()

        suite.setEngineState(true, false, 3)
        const queued = createTemporaryObject(badgeComponent, suite)
        compare(queued.tone, Theme.warn,
                "a till that still sells is a warning, not a stoppage — staff who learn to "
                + "ignore a red badge are worse off than staff who never had one")
        queued.destroy()

        suite.setEngineState(false, true, 0)
        const dead = createTemporaryObject(badgeComponent, suite)
        compare(dead.tone, Theme.danger, "no engine means no sales — that one is red")
        dead.destroy()
    }

    // The duplicate. Two indicators bound to the same property is the defect being removed;
    // this is what stops it coming back.
    function test_theStatusLineNoLongerRepeatsTheConnection() {
        const line = createTemporaryObject(statusComponent, suite)
        verify(line)
        compare(line.connectionText, undefined,
                "the status line has a connection sentence again — connectivity belongs to "
                + "the top-right badge, once")
        compare(line.online, undefined,
                "the status line is bound to connectivity again")
    }

    function test_theBadgeTracksTheEngineLive() {
        suite.setEngineState(true, true, 0)
        const badge = createTemporaryObject(badgeComponent, suite)
        compare(badge.state, "online")

        // The server drops while the till keeps selling.
        suite.setEngineState(true, false, 2)
        compare(badge.state, "offline")
        verify(findChild(badge, "connection-label").text.indexOf("2") >= 0,
               "the badge does not say how much is waiting")

        // And comes back, with the queue not yet drained.
        suite.setEngineState(true, true, 2)
        compare(badge.state, "syncing")

        suite.setEngineState(true, true, 0)
        compare(badge.state, "online")
    }
}
