// services/ConnectionService.cpp — see ConnectionService.hpp.
#include "services/ConnectionService.hpp"

namespace blissmont::services {

ConnectionService::ConnectionService(QObject* parent) : QObject(parent) {}

QString ConnectionService::statusText() const {
    if (!connected_) {
        // A dropped engine is a transient state the shell is actively working on, and the line
        // has to say which: "Disconnected" on its own was read as "this will not come back".
        if (reconnectAttempt_ > 0) {
            return QStringLiteral("Engine unreachable — reconnecting (attempt %1)")
                .arg(reconnectAttempt_);
        }
        return QStringLiteral("Connecting to engine…");
    }
    // Age of the oldest queued order. Two hours of pending orders is a
    // materially different alarm from two minutes, and the count alone
    // cannot tell them apart.
    QString age;
    if (pendingOutbox_ > 0 && oldestPendingAgeSecs_ > 0) {
        const qint64 h = oldestPendingAgeSecs_ / 3600;
        const qint64 m = (oldestPendingAgeSecs_ % 3600) / 60;
        age = h > 0 ? QStringLiteral(" (%1h %2m)").arg(h).arg(m)
                    : QStringLiteral(" (%1m)").arg(qMax(m, qint64(1)));
    }
    if (!engineOnline_) {
        return pendingOutbox_ > 0
                   ? QStringLiteral("Offline — %1 pending%2").arg(pendingOutbox_).arg(age)
                   : QStringLiteral("Offline");
    }
    return pendingOutbox_ > 0
               ? QStringLiteral("Online — syncing %1%2").arg(pendingOutbox_).arg(age)
               : QStringLiteral("Online");
}

void ConnectionService::setConnected(bool value) {
    // A session that came up clears the retry counter, so the next outage counts from one
    // again rather than continuing a tally from an outage that is over.
    const bool clearedRetries = value && reconnectAttempt_ != 0;
    if (connected_ == value && !clearedRetries) return;
    connected_ = value;
    if (value) {
        reconnectAttempt_ = 0;
        reconnectDelayMs_ = 0;
    }
    emit changed();
}

void ConnectionService::applyReconnect(int attempt, int delayMs) {
    if (reconnectAttempt_ == attempt && reconnectDelayMs_ == delayMs) return;
    reconnectAttempt_ = attempt;
    reconnectDelayMs_ = delayMs;
    emit changed();
}

// configStatusText is what a human is shown when the config has gone stale. The
// two cases read differently on purpose: "the server is reachable and we still
// cannot refresh" is an operational defect worth escalating, while "we have been
// offline a long time" is something the shop already knows and can act on.
QString ConnectionService::configStatusText() const {
    if (!configStale_) return {};
    if (engineOnline_) {
        // Online and unable to refresh: the shape of a server-side fault, not an
        // outage. Say so plainly — this is the case that hid for three weeks.
        return QStringLiteral("Config not updating — contact support");
    }
    return configVerifiedAt_.isEmpty()
               ? QStringLiteral("Config never synced")
               : QStringLiteral("Config last synced %1").arg(configVerifiedAt_);
}

void ConnectionService::applySyncStatus(bool online, int pending, bool configStale,
                                        const QString& configVerifiedAt, bool authFailed,
                                        qint64 oldestPendingAgeSecs) {
    if (engineOnline_ == online && pendingOutbox_ == pending && configStale_ == configStale &&
        configVerifiedAt_ == configVerifiedAt && authFailed_ == authFailed &&
        oldestPendingAgeSecs_ == oldestPendingAgeSecs) {
        return;
    }
    engineOnline_ = online;
    pendingOutbox_ = pending;
    configStale_ = configStale;
    configVerifiedAt_ = configVerifiedAt;
    authFailed_ = authFailed;
    oldestPendingAgeSecs_ = oldestPendingAgeSecs;
    emit changed();
}

}  // namespace blissmont::services
