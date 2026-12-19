// tests/unit/ConnectionServiceTest.cpp — config-freshness surfacing, headless.
//
// The engine can now tell the shell that its terminal config has stopped
// refreshing (contracts v1.18.0). This pins that the shell SHOWS it, and shows the
// two cases differently.
//
// Why this file exists at all: before v1.18.0 a terminal that booted while the
// backend was unreachable held its config forever, with no retry and no alarm.
// Adding the retry without a surface would have been half a fix — retrying silently
// forever is still silent. So "the verdict reaches a human" is the property under
// test, and it is worth a test precisely because nothing else would notice if the
// badge quietly stopped being populated.
#include <gtest/gtest.h>

#include <QSignalSpy>
#include <QString>

#include <QMetaObject>
#include <QVariant>

#include "services/ConnectionService.hpp"

using blissmont::services::ConnectionService;

namespace {
constexpr bool kOnline = true;
constexpr bool kOffline = false;
constexpr bool kStale = true;
constexpr bool kFresh = false;
}  // namespace

TEST(ConnectionService, HealthyConfigShowsNoWarning) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(kOnline, 0, kFresh, QStringLiteral("2026-08-16T10:00:00Z"), false, 0);

    EXPECT_FALSE(conn.configStale());
    EXPECT_TRUE(conn.configStatusText().isEmpty())
        << "a healthy till must show nothing: a badge that is always present is a badge "
           "nobody reads when it matters";
}

TEST(ConnectionService, StaleWhileOnlineReadsAsAFault) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(kOnline, 0, kStale, QStringLiteral("2026-08-16T09:00:00Z"), false, 0);

    EXPECT_TRUE(conn.configStale());
    const QString text = conn.configStatusText();
    EXPECT_FALSE(text.isEmpty());
    // Online + stale means the server is REACHABLE and the config still will not
    // refresh. That is a defect to escalate, not an outage to wait out, and the
    // wording has to send someone to support rather than to the wifi router.
    EXPECT_TRUE(text.contains(QStringLiteral("support"), Qt::CaseInsensitive))
        << "online-and-stale must read as a fault to escalate, got: " << text.toStdString();
}

TEST(ConnectionService, StaleWhileOfflineReadsAsAnOutage) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(kOffline, 0, kStale, QStringLiteral("2026-08-14T09:00:00Z"), false, 0);

    const QString text = conn.configStatusText();
    EXPECT_FALSE(text.isEmpty());
    // The discriminating half. If both cases produced the same string, the two
    // thresholds the engine goes to the trouble of distinguishing would collapse at
    // the surface, and a real server-side fault would be triaged as flaky shop wifi.
    EXPECT_FALSE(text.contains(QStringLiteral("support"), Qt::CaseInsensitive))
        << "offline staleness must not read as a support case, got: " << text.toStdString();
    EXPECT_TRUE(text.contains(QStringLiteral("2026-08-14T09:00:00Z")))
        << "an offline till should show WHEN it last synced — that is the fact the shop "
           "can act on, got: "
        << text.toStdString();
}

TEST(ConnectionService, NeverSyncedIsDistinctFromStaleWithATimestamp) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(kOffline, 0, kStale, QString(), false, 0);

    // A terminal that has NEVER pulled config is materially different from one whose
    // config is merely old: it is running on defaults nobody chose. Rendering an
    // empty timestamp into "Config last synced " would hide exactly that.
    EXPECT_TRUE(conn.configStatusText().contains(QStringLiteral("never"), Qt::CaseInsensitive))
        << "got: " << conn.configStatusText().toStdString();
}

TEST(ConnectionService, FreshnessChangeNotifiesTheView) {
    ConnectionService conn;
    conn.applySyncStatus(kOnline, 0, kFresh, QStringLiteral("2026-08-16T10:00:00Z"), false, 0);

    QSignalSpy spy(&conn, &ConnectionService::changed);
    conn.applySyncStatus(kOnline, 0, kStale, QStringLiteral("2026-08-16T10:00:00Z"), false, 0);
    EXPECT_EQ(spy.count(), 1)
        << "the config going stale must notify: without it the badge appears only when "
           "some unrelated field happens to change";

    // And an unchanged status must NOT notify — the engine emits SyncStatusChanged on
    // every tick (every 5s), so a service that signalled each time would repaint the
    // whole status bar continuously.
    conn.applySyncStatus(kOnline, 0, kStale, QStringLiteral("2026-08-16T10:00:00Z"), false, 0);
    EXPECT_EQ(spy.count(), 1) << "an identical status re-emitted must not signal";
}

// The badge is shown by QML, and QML reads PROPERTIES — not public C++ methods. configStatusText
// was a plain method, so the binding in BillingScreen resolved to undefined and the warning
// never reached a single till. Asserting it through the meta-object is the only form of this
// test that would have failed: calling conn.configStatusText() directly passes either way.
TEST(ConnectionService, TheWarningIsReadableTheWayTheViewReadsIt) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(kOnline, 0, kStale, QStringLiteral("2026-08-16T10:00:00Z"), false, 0);

    const QVariant viaProperty = conn.property("configStatusText");
    ASSERT_TRUE(viaProperty.isValid())
        << "configStatusText is not a Q_PROPERTY — QML cannot see it, so the badge cannot "
           "appear, however right the text is";
    EXPECT_EQ(viaProperty.toString(), conn.configStatusText());
    EXPECT_FALSE(viaProperty.toString().isEmpty());
}

// The reconnect counter, in the long-form sentence. No surface binds to statusText now (the
// badge carries connectivity, in its own fixed wording) — see the header. What the shell
// SHOWS about reconnecting is asserted by ConnectionBadge.TheBadgeStillShowsThatReconnecting-
// IsHappening; this one keeps the long form honest for whatever picks up the outbox age.
TEST(ConnectionService, ReconnectProgressIsVisibleInTheStatusLine) {
    ConnectionService conn;
    conn.setConnected(false);
    EXPECT_EQ(conn.statusText(), QStringLiteral("Connecting to engine\u2026"));

    conn.applyReconnect(3, 1600);
    EXPECT_EQ(conn.property("reconnectAttempt").toInt(), 3);
    EXPECT_TRUE(conn.statusText().contains(QStringLiteral("reconnecting")))
        << conn.statusText().toStdString()
        << " — a dropped engine is being worked on, and the line has to say so rather than "
           "read as 'relaunch me'";

    // A session that comes up clears the tally, so the next outage counts from one.
    conn.setConnected(true);
    EXPECT_EQ(conn.reconnectAttempt(), 0);
}

// ── The connectivity badge ───────────────────────────────────────────────────
//
// A till that can reach the engine on its own box but cannot reach the server is the state
// a shop most needs to be told about: it is still selling, the bills are piling up in the
// outbox, and nobody finds out until someone goes looking. The old indicator — two of them,
// in fact, both bound to `connected` — called that state "Online".

TEST(ConnectionBadge, ServerReachableAndNothingWaitingIsTheOnlyOnlineState) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(/*online=*/true, /*pending=*/0, kFresh, QString(), false, 0);

    EXPECT_EQ(conn.linkState(), QStringLiteral("online"));
    EXPECT_EQ(conn.linkText(), QStringLiteral("Online — synced"));
}

TEST(ConnectionBadge, ReachingTheEngineButNotTheServerIsOfflineAndSaysHowMuchIsWaiting) {
    ConnectionService conn;
    conn.setConnected(true);   // the shell IS talking to the engine
    conn.applySyncStatus(/*online=*/false, /*pending=*/7, kFresh, QString(), false, 900);

    EXPECT_EQ(conn.linkState(), QStringLiteral("offline"))
        << "a till whose sales are not reaching the server is not online, whatever the "
           "local socket says";
    EXPECT_EQ(conn.linkText(), QStringLiteral("Offline — 7 bills waiting to sync"));
}

TEST(ConnectionBadge, OneWaitingBillIsNotSevenBills) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(false, 1, kFresh, QString(), false, 60);
    EXPECT_EQ(conn.linkText(), QStringLiteral("Offline — 1 bill waiting to sync"));
}

TEST(ConnectionBadge, AnOfflineTillWithAnEmptyOutboxDoesNotClaimBillsAreWaiting) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(false, 0, kFresh, QString(), false, 0);
    EXPECT_EQ(conn.linkState(), QStringLiteral("offline"));
    EXPECT_EQ(conn.linkText(), QStringLiteral("Offline — nothing waiting to sync"));
}

// The server is back and the queue is draining. Reporting "Online — synced" here would be a
// plain untruth while seven bills are still on the till.
TEST(ConnectionBadge, AQueueStillDrainingIsNotSynced) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(true, 3, kFresh, QString(), false, 120);

    EXPECT_EQ(conn.linkState(), QStringLiteral("syncing"));
    EXPECT_EQ(conn.linkText(), QStringLiteral("Online — 3 bills waiting to sync"));
}

// No engine, so the engine's own view of the server is stale by definition — whatever it
// last said, the badge must report the link that is actually broken.
TEST(ConnectionBadge, NoEngineOutranksTheLastThingTheEngineSaid) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(true, 0, kFresh, QString(), false, 0);
    ASSERT_EQ(conn.linkState(), QStringLiteral("online"));

    conn.setConnected(false);
    EXPECT_EQ(conn.linkState(), QStringLiteral("disconnected"));
    EXPECT_EQ(conn.linkText(), QStringLiteral("Till engine not connected"));
}

// Both must be readable from QML, or the badge cannot bind to them — the same trap that
// kept the config-staleness warning off every till.
TEST(ConnectionBadge, TheBadgeCanActuallyReadThem) {
    ConnectionService conn;
    conn.setConnected(true);
    conn.applySyncStatus(false, 2, kFresh, QString(), false, 30);

    EXPECT_EQ(conn.property("linkState").toString(), conn.linkState());
    EXPECT_EQ(conn.property("linkText").toString(), conn.linkText());
}

// The badge replaced the status line that used to count reconnect attempts. Losing that
// count would undo the reconnect work: a flat "not connected" tells a shop nothing about
// whether anything is being done, and the only action it suggests is relaunching the shell.
TEST(ConnectionBadge, TheBadgeStillShowsThatReconnectingIsHappening) {
    ConnectionService conn;
    conn.setConnected(false);

    EXPECT_EQ(conn.linkText(), QStringLiteral("Till engine not connected"))
        << "before any retry has been scheduled there is nothing to count";

    conn.applyReconnect(/*attempt=*/4, /*delayMs=*/3200);
    EXPECT_EQ(conn.linkState(), QStringLiteral("disconnected"));
    EXPECT_EQ(conn.linkText(),
              QStringLiteral("Till engine not connected — retrying (attempt 4)"));

    // And it stops counting the moment the stream is back.
    conn.setConnected(true);
    conn.applySyncStatus(true, 0, kFresh, QString(), false, 0);
    EXPECT_EQ(conn.linkText(), QStringLiteral("Online — synced"));
}
