// services/ConnectionService.hpp — engine connectivity + sync status for the UI (spec §5).
//
// View-facing projection of the bridge's connection state and the engine's SyncStatusChanged
// events. The status bar / connectivity indicator binds to these. Wired to the bridge in
// main.cpp (bridge signals -> this service's slots) so the service has no gRPC dependency.
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>

namespace blissmont::services {

class ConnectionService : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    // Which reconnect attempt is pending (0 = none). The shell used to report a dropped engine
    // as a flat "Disconnected from engine" and then do nothing about it forever, so the only
    // honest reading of that line was "relaunch me". Now the bridge re-dials with backoff and
    // this is how far it has got — a status that says something is being done, and how often.
    Q_PROPERTY(int reconnectAttempt READ reconnectAttempt NOTIFY changed)
    Q_PROPERTY(bool engineOnline READ engineOnline NOTIFY changed)  // engine's own backend sync
    Q_PROPERTY(int pendingOutbox READ pendingOutbox NOTIFY changed)
    // The long-form connection sentence, including the age of the oldest queued order
    // ("two hours of pending orders is a materially different alarm from two minutes").
    // NOTHING BINDS TO THIS TODAY: the status line that showed it has handed connectivity to
    // the top-right badge, whose wording is fixed by the badge's own spec. Kept, tested and
    // flagged rather than quietly deleted, because the outbox AGE is a real signal that no
    // surface currently carries — the next thing to want it should find it here instead of
    // deriving it again.
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)

    // ── The connectivity badge (ONE of them, top-right) ──────────────────────
    //
    // "Online" to a cashier does not mean "the shell can reach the engine on this very
    // machine". It means the shop's sales are getting out — reaching the SERVER. The till
    // used to show two indicators, in the top bar and the status line, both bound to
    // `connected` alone: two dots saying the same thing, and the thing they said was the
    // least interesting of the three states a till is actually in.
    //
    // These three signals are all the engine's own (SyncStatusChanged): `connected` is the
    // shell-to-engine stream, `engineOnline` is the engine's backend reachability, and
    // `pendingOutbox` is what it has not yet got out. Nothing here is re-derived or guessed.
    //
    //   "disconnected" — the shell cannot reach the till engine (the reconnect loop is on it)
    //   "offline"      — the engine cannot reach the server; the till keeps selling, and the
    //                    bills are queued
    //   "syncing"      — the server is back and the queue is draining
    //   "online"       — reaching the server with nothing waiting
    Q_PROPERTY(QString linkState READ linkState NOTIFY changed)
    Q_PROPERTY(QString linkText READ linkText NOTIFY changed)

    // ── Config freshness (contracts v1.18.0) ─────────────────────────────────
    //
    // A till holds its whole operating config — permissions, discount caps, payment
    // rails, the cash-variance gate, the receipt layout. Before v1.18.0 a terminal
    // that booted while the backend was unreachable held that config FOREVER with no
    // retry and no alarm, and no surface said so. Retrying silently would have been
    // half a fix: the silence was the defect, so the verdict has to reach a human.
    //
    // configStale is the ENGINE's verdict, deliberately not a raw age the shell
    // re-thresholds. The engine applies two very different thresholds depending on
    // whether it is online (5 min — a server-side defect) or offline (24 h — an
    // outage the POS is designed to trade through), and it holds both signals at the
    // instant it decides. Re-deriving that here would let two surfaces disagree
    // about when to worry.
    Q_PROPERTY(bool configStale READ configStale NOTIFY changed)
    // The sentence the badge shows. It was a plain public method for the whole life of the
    // feature — readable from C++, INVISIBLE to QML, which can only reach properties, slots and
    // invokables. So `configWarning: ConnectionService.configStatusText` in BillingScreen bound
    // to undefined and the badge never appeared on any till: the config-staleness alarm this
    // service exists to raise was built, tested and silently unreachable. qmllint found it.
    Q_PROPERTY(QString configStatusText READ configStatusText NOTIFY changed)
    Q_PROPERTY(QString configVerifiedAt READ configVerifiedAt NOTIFY changed)
    Q_PROPERTY(bool authFailed READ authFailed NOTIFY changed)
    Q_PROPERTY(qint64 oldestPendingAgeSecs READ oldestPendingAgeSecs NOTIFY changed)

public:
    explicit ConnectionService(QObject* parent = nullptr);

    [[nodiscard]] bool connected() const { return connected_; }
    [[nodiscard]] int reconnectAttempt() const { return reconnectAttempt_; }
    [[nodiscard]] bool engineOnline() const { return engineOnline_; }
    [[nodiscard]] int pendingOutbox() const { return pendingOutbox_; }
    [[nodiscard]] QString statusText() const;
    [[nodiscard]] QString linkState() const;
    [[nodiscard]] QString linkText() const;

    [[nodiscard]] bool configStale() const { return configStale_; }
    [[nodiscard]] bool authFailed() const { return authFailed_; }
    [[nodiscard]] qint64 oldestPendingAgeSecs() const { return oldestPendingAgeSecs_; }
    [[nodiscard]] QString configVerifiedAt() const { return configVerifiedAt_; }
    [[nodiscard]] QString configStatusText() const;

public slots:
    void setConnected(bool value);
    // The bridge is waiting `delayMs` before retry number `attempt` (1-based).
    void applyReconnect(int attempt, int delayMs);
    void applySyncStatus(bool online, int pending, bool configStale, const QString& configVerifiedAt, bool authFailed, qint64 oldestPendingAgeSecs);

signals:
    void changed();

private:
    bool connected_ = false;
    int reconnectAttempt_ = 0;
    int reconnectDelayMs_ = 0;
    bool engineOnline_ = false;
    int pendingOutbox_ = 0;
    bool configStale_ = false;
    bool authFailed_ = false;
    qint64 oldestPendingAgeSecs_ = 0;
    QString configVerifiedAt_;
};

}  // namespace blissmont::services
