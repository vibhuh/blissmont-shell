// tests/unit/AuditServiceTest.cpp — the exit record (brief §D, "record who exited and when").
//
// The brief asked for a record. The terminal contract has no command that carries one — its
// Command oneof is 37 verbs of selling and none of them says "this operator stopped using this
// terminal" — so what the shell can do without inventing a contract change is write the fact
// to its own log. This pins the shape of that line, because an audit line whose format drifts
// is an audit line nobody can grep six months later.
#include <gtest/gtest.h>

#include <QDateTime>
#include <QSignalSpy>
#include <QTimeZone>

#include "services/AuditService.hpp"

using blissmont::services::AuditService;
using blissmont::services::formatShellExit;

namespace {
// A fixed instant in a non-UTC zone, so the "rendered in UTC" rule is actually exercised.
QDateTime atIST(int h, int m) {
    return QDateTime(QDate(2026, 12, 18), QTime(h, m, 0), QTimeZone(5 * 3600 + 30 * 60));
}
}  // namespace

TEST(AuditService, RecordsWhoLeftAndWhen) {
    const QString line = formatShellExit(QStringLiteral("Meena R"), QStringLiteral("shf_8812"),
                                         atIST(21, 45));
    EXPECT_TRUE(line.contains(QStringLiteral("cashier=\"Meena R\""))) << line.toStdString();
    EXPECT_TRUE(line.contains(QStringLiteral("shift=\"shf_8812\""))) << line.toStdString();
    // 21:45 IST is 16:15 UTC. A till's clock is local and a shift can straddle midnight, so a
    // local timestamp in an audit line is a question rather than an answer.
    EXPECT_TRUE(line.contains(QStringLiteral("2026-12-18T16:15:00"))) << line.toStdString();
}

// An exit from a till whose shift was never opened is still worth recording — that is a person
// who came and went, and dropping the record because a field is empty loses exactly the event
// nobody can reconstruct afterwards.
TEST(AuditService, RecordsAnExitWithNoShiftOrCashier) {
    const QString line = formatShellExit(QString(), QString(), atIST(7, 0));
    EXPECT_TRUE(line.contains(QStringLiteral("cashier=\"unknown\""))) << line.toStdString();
    EXPECT_TRUE(line.contains(QStringLiteral("shift=\"none\""))) << line.toStdString();
}

TEST(AuditService, WhitespaceOnlyFieldsAreTreatedAsAbsent) {
    const QString line = formatShellExit(QStringLiteral("   "), QStringLiteral("\t"), atIST(7, 0));
    EXPECT_TRUE(line.contains(QStringLiteral("cashier=\"unknown\""))) << line.toStdString();
    EXPECT_TRUE(line.contains(QStringLiteral("shift=\"none\""))) << line.toStdString();
}

TEST(AuditService, RecordingEmitsAndIsReadableBack) {
    AuditService audit;
    QSignalSpy spy(&audit, &AuditService::recorded);
    EXPECT_TRUE(audit.lastRecord().isEmpty());

    audit.recordShellExit(QStringLiteral("Anil K"), QStringLiteral("shf_1"));

    ASSERT_EQ(spy.count(), 1);
    EXPECT_FALSE(audit.lastRecord().isEmpty());
    EXPECT_EQ(spy.at(0).at(0).toString(), audit.lastRecord());
    EXPECT_TRUE(audit.lastRecord().startsWith(QStringLiteral("shell_exit ")))
        << audit.lastRecord().toStdString();
}
