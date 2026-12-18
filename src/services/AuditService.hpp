// services/AuditService.hpp — the shell's own record of things that happened AT the till and
// have no home in the terminal contract.
//
// Right now that is exactly one event: the shell was closed, by whom, and when (brief §D,
// "record who exited and when").
//
// ── THE HONEST LIMIT OF THIS FILE ────────────────────────────────────────────
// terminal.proto carries no command for it. Its Command oneof is 37 verbs of SELLING —
// scan, tender, settle, void, open/close shift, cash movement, payout, EOD — and nothing
// that says "this operator stopped using this terminal". So a DURABLE, auditable record,
// the kind that survives the box and reaches the back office beside the shift it belongs
// to, needs a new terminal.v1 command (and the engine handler + outbox row behind it).
// That contract change has NOT been invented here.
//
// What this does instead is write the fact where the till's own diagnostics go: a
// timestamped line under the blissmont.shell.audit logging category, which the engine's
// journald/stderr capture already collects beside the engine's own log. That is a record a
// human can read after the fact, and it is deliberately NOT presented as more than that —
// it is not queryable from the server and it does not survive a wiped box.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QString>

namespace blissmont::services {

// The one line format, as a pure function of its facts, so the record is pinned by a test
// rather than by whatever a logging call happened to interpolate. `when` is rendered in UTC
// with a seconds resolution: a till's clock is local and a shift can straddle midnight, so a
// local timestamp in an audit line is a question rather than an answer.
[[nodiscard]] QString formatShellExit(const QString& cashier, const QString& shiftId,
                                      const QDateTime& when);

class AuditService : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // The most recent record, so a test (and, later, a Settings diagnostics panel) can read
    // back what was written without scraping a log.
    Q_PROPERTY(QString lastRecord READ lastRecord NOTIFY recorded)

public:
    explicit AuditService(QObject* parent = nullptr);

    [[nodiscard]] QString lastRecord() const { return lastRecord_; }

    // Called from the guarded exit, immediately before the shell closes. `cashier` is the
    // operator the engine named on ShiftStateChanged (empty when no shift is open — an exit
    // from an unopened till is still worth recording, as "unknown"), `shiftId` the shift that
    // STAYS OPEN behind the closed shell.
    Q_INVOKABLE void recordShellExit(const QString& cashier, const QString& shiftId);

signals:
    void recorded(const QString& entry);

private:
    QString lastRecord_;
};

}  // namespace blissmont::services
