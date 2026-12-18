// services/AuditService.cpp — see AuditService.hpp.
#include "services/AuditService.hpp"

#include <QLoggingCategory>
#include <QTimeZone>

namespace blissmont::services {
namespace {
Q_LOGGING_CATEGORY(lcAudit, "blissmont.shell.audit")
}  // namespace

QString formatShellExit(const QString& cashier, const QString& shiftId, const QDateTime& when) {
    const QString who = cashier.trimmed().isEmpty() ? QStringLiteral("unknown") : cashier.trimmed();
    const QString shift = shiftId.trimmed().isEmpty() ? QStringLiteral("none") : shiftId.trimmed();
    return QStringLiteral("shell_exit cashier=\"%1\" shift=\"%2\" at=%3")
        .arg(who, shift,
             when.toUTC().toString(Qt::ISODate));
}

AuditService::AuditService(QObject* parent) : QObject(parent) {}

void AuditService::recordShellExit(const QString& cashier, const QString& shiftId) {
    lastRecord_ = formatShellExit(cashier, shiftId, QDateTime::currentDateTimeUtc());
    // qCInfo, not qCDebug: this is meant to survive a default logging configuration. An audit
    // line that only appears when someone turns debug output on is not an audit line.
    qCInfo(lcAudit).noquote() << lastRecord_;
    emit recorded(lastRecord_);
}

}  // namespace blissmont::services
