// tests/unit/EngineTargetTest.cpp — where the engine address comes from, and how often the
// shell re-dials when it goes away.
//
// WHY THIS FILE EXISTS. Two defects of the same shape. The engine address was a default
// argument in C++ ("to target a different address, change that default and rebuild"), and the
// reconnect schedule did not exist at all — an engine restart left the shell reading
// "Disconnected from engine" until someone relaunched it. Both are now resolved by pure
// functions, which is the only way either can be asserted without a running engine: the
// address from (args, env), the delay from the attempt number.
#include <gtest/gtest.h>

#include <QProcessEnvironment>
#include <QStringList>

#include "bridge/PosEngineBridge.hpp"
#include "services/EngineTarget.hpp"

using blissmont::bridge::PosEngineBridge;
using blissmont::services::resolveEngineTarget;

namespace {

QProcessEnvironment emptyEnv() { return QProcessEnvironment(); }

QProcessEnvironment envWith(const QString& value) {
    QProcessEnvironment env;
    env.insert(QStringLiteral("BLISSMONT_ENGINE_TARGET"), value);
    return env;
}

const QStringList kBareArgv = {QStringLiteral("blissmont-shell")};

}  // namespace

TEST(EngineTarget, DefaultsToTheLocalEngine) {
    EXPECT_EQ(resolveEngineTarget(kBareArgv, emptyEnv()), QStringLiteral("localhost:50080"))
        << "the engine runs on the same box as the shell; that default does not change";
}

TEST(EngineTarget, EnvironmentOverridesTheDefault) {
    EXPECT_EQ(resolveEngineTarget(kBareArgv, envWith(QStringLiteral("10.0.0.7:50080"))),
              QStringLiteral("10.0.0.7:50080"));
}

TEST(EngineTarget, FlagOverridesTheEnvironment) {
    const QStringList argv = {QStringLiteral("blissmont-shell"), QStringLiteral("--engine"),
                              QStringLiteral("till2.local:50080")};
    EXPECT_EQ(resolveEngineTarget(argv, envWith(QStringLiteral("10.0.0.7:50080"))),
              QStringLiteral("till2.local:50080"))
        << "the most explicit source wins: a flag is this run, a variable is this shell";
}

TEST(EngineTarget, FlagAcceptsTheEqualsForm) {
    const QStringList argv = {QStringLiteral("blissmont-shell"),
                              QStringLiteral("--engine=till2.local:50080")};
    EXPECT_EQ(resolveEngineTarget(argv, emptyEnv()), QStringLiteral("till2.local:50080"));
}

// An empty value is not an address. Honouring one would configure the shell to dial nothing
// and surface it as a gRPC complaint about a URI, which says nothing about the empty flag that
// caused it.
TEST(EngineTarget, EmptyValuesFallThroughInsteadOfDisablingTheShell) {
    const QStringList argv = {QStringLiteral("blissmont-shell"), QStringLiteral("--engine"),
                              QStringLiteral("   ")};
    EXPECT_EQ(resolveEngineTarget(argv, envWith(QStringLiteral("10.0.0.7:50080"))),
              QStringLiteral("10.0.0.7:50080"));
    EXPECT_EQ(resolveEngineTarget(kBareArgv, envWith(QStringLiteral(""))),
              QStringLiteral("localhost:50080"));
}

TEST(EngineTarget, TrailingFlagWithNoValueIsIgnored) {
    const QStringList argv = {QStringLiteral("blissmont-shell"), QStringLiteral("--engine")};
    EXPECT_EQ(resolveEngineTarget(argv, emptyEnv()), QStringLiteral("localhost:50080"));
}

// ── Reconnect schedule ───────────────────────────────────────────────────────

// The first retry has to be quick: an engine restart is over in about a second, and a till
// that waits out a ceiling-length backoff looks broken for no reason.
TEST(ReconnectBackoff, FirstRetryIsPrompt) {
    EXPECT_LE(PosEngineBridge::reconnectDelayMs(0), 1000);
    EXPECT_GT(PosEngineBridge::reconnectDelayMs(0), 0);
}

TEST(ReconnectBackoff, BacksOffMonotonicallyThenHoldsAtACeiling) {
    int previous = 0;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const int delay = PosEngineBridge::reconnectDelayMs(attempt);
        EXPECT_GE(delay, previous) << "attempt " << attempt;
        previous = delay;
    }
    // The ceiling is short on purpose: a cashier who reconnects the cable must see the shell
    // come back without counting to sixty.
    EXPECT_LE(PosEngineBridge::reconnectDelayMs(100), 10000);
    EXPECT_EQ(PosEngineBridge::reconnectDelayMs(100), PosEngineBridge::reconnectDelayMs(1000))
        << "the delay must saturate, not grow without bound over a long outage";
}

TEST(ReconnectBackoff, NegativeAttemptIsTreatedAsTheFirst) {
    EXPECT_EQ(PosEngineBridge::reconnectDelayMs(-1), PosEngineBridge::reconnectDelayMs(0));
}

// main.cpp resolves the target once and hands it to the bridge, so a later connectToEngine()
// with no argument dials the resolved address rather than a literal compiled in last year.
TEST(EngineTarget, BridgeDefaultTargetIsSettableAndNeverEmptied) {
    const QString original = PosEngineBridge::defaultTarget();
    PosEngineBridge::setDefaultTarget(QStringLiteral("till9.local:50080"));
    EXPECT_EQ(PosEngineBridge::defaultTarget(), QStringLiteral("till9.local:50080"));
    PosEngineBridge::setDefaultTarget(QStringLiteral("  "));
    EXPECT_EQ(PosEngineBridge::defaultTarget(), QStringLiteral("till9.local:50080"))
        << "an empty target must not leave the shell with nothing to dial";
    PosEngineBridge::setDefaultTarget(original);
}
