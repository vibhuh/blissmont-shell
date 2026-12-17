// tests/unit/ScaleReadingTest.cpp — the bridge's scale-reading fold, headless.
//
// PosEngineBridge::applyScaleReading is the UI-thread half of the scale path: applyEvent's
// kScaleReading arm decodes the wire message and calls it, the popup binds to what it sets.
// This drives the fold DIRECTLY — which is exactly why applyScaleReading is a public method
// and not buried in the switch — so the assertions below are about the fold, not the decode.
// It mirrors ScaleReading{weight_grams_str, stable, connected} field for field.
//
// The decode arm itself (contracts v1.29.0, pinned since the tag was published) is not
// covered here, the same as every other arm of applyEvent: the bridge keeps applyEvent
// private, and widening it for one arm would be a wider C++ surface bought for one test.
// What that leaves unproven is a stable/connected swap, which compiles clean. It is read
// off the contract (field numbers 1/2/3, argument order matching applyScaleReading) and
// still owes a run against a live scale — it is not asserted anywhere in this suite.
//
// What is worth pinning here is not "the setter sets" but the things a BILLED quantity depends
// on:
//   · the weight string survives verbatim — no parse, no round-trip through a double, no
//     reformat. Whatever the scale said is what reaches AddLine.
//   · a repeated reading does not notify. A counter scale pushes continuously while the pan
//     settles; every redundant notify re-evaluates the popup's bindings, including the
//     confirm button's enablement, for no new information.
//   · the three "no weight" states stay distinct — never reported, reported-but-no-scale, and
//     a real 0 g. Collapsing any two of them turns one fault into two at the counter.
#include <gtest/gtest.h>

#include <QSignalSpy>
#include <QString>

#include "bridge/PosEngineBridge.hpp"

using blissmont::bridge::PosEngineBridge;

namespace {
constexpr bool kStable = true;
constexpr bool kSettling = false;
constexpr bool kScaleUp = true;     // the engine holds an open port to the scale
constexpr bool kNoScale = false;
QString s(const char* literal) { return QString::fromUtf8(literal); }
}  // namespace

TEST(ScaleReading, NoReadingBeforeTheEngineSpeaks) {
    // "Nothing yet" must be distinguishable from a genuine 0 g AND from a scale the engine
    // cannot reach — three different facts, three different things to tell the cashier. This
    // is not hypothetical: the engine does not push a reading when a shell attaches (its
    // hydrate set is CartUpdated/ShiftStateChanged/SyncStatusChanged), so a till with a
    // perfectly good settled scale sits in THIS state until the pan next moves.
    PosEngineBridge bridge;
    EXPECT_FALSE(bridge.scaleReadingValid());
    EXPECT_FALSE(bridge.scaleConnected());
    EXPECT_EQ(bridge.scaleWeightGrams(), QString());
    EXPECT_FALSE(bridge.scaleStable());
}

TEST(ScaleReading, ReadingLandsOnThePropertiesAndNotifiesOnce) {
    PosEngineBridge bridge;
    QSignalSpy spy(&bridge, &PosEngineBridge::scaleReadingChanged);

    bridge.applyScaleReading(s("250"), kSettling, kScaleUp);

    EXPECT_EQ(spy.count(), 1);
    EXPECT_TRUE(bridge.scaleReadingValid());
    EXPECT_EQ(bridge.scaleWeightGrams(), s("250"));
    EXPECT_FALSE(bridge.scaleStable());
    EXPECT_TRUE(bridge.scaleConnected());
}

TEST(ScaleReading, WeightStringIsCarriedVerbatim) {
    // The decimal string is the house boundary convention (qty_str, unit_price_str …): this
    // value becomes a billed quantity, so trailing zeros, precision and all must survive
    // untouched. A float round-trip here would silently reprice loose produce.
    PosEngineBridge bridge;

    bridge.applyScaleReading(s("1005.0"), kStable, kScaleUp);
    EXPECT_EQ(bridge.scaleWeightGrams(), s("1005.0"));

    bridge.applyScaleReading(s("0.0"), kStable, kScaleUp);
    EXPECT_EQ(bridge.scaleWeightGrams(), s("0.0"));   // not "0", not ""
}

TEST(ScaleReading, RepeatedIdenticalReadingDoesNotNotify) {
    // The settling case: the same value arrives many times a second.
    PosEngineBridge bridge;
    bridge.applyScaleReading(s("250"), kSettling, kScaleUp);

    QSignalSpy spy(&bridge, &PosEngineBridge::scaleReadingChanged);
    bridge.applyScaleReading(s("250"), kSettling, kScaleUp);
    bridge.applyScaleReading(s("250"), kSettling, kScaleUp);
    bridge.applyScaleReading(s("250"), kSettling, kScaleUp);

    EXPECT_EQ(spy.count(), 0);
    EXPECT_EQ(bridge.scaleWeightGrams(), s("250"));
}

TEST(ScaleReading, SettlingToStableNotifiesEvenAtTheSameWeight) {
    // The moment the cashier is waiting for: the number has stopped moving but the scale has
    // only just asserted its stable bit. Same weight, different fact — and it is the fact
    // that unlocks "Use this weight", so it MUST notify.
    PosEngineBridge bridge;
    bridge.applyScaleReading(s("250"), kSettling, kScaleUp);

    QSignalSpy spy(&bridge, &PosEngineBridge::scaleReadingChanged);
    bridge.applyScaleReading(s("250"), kStable, kScaleUp);

    EXPECT_EQ(spy.count(), 1);
    EXPECT_TRUE(bridge.scaleStable());
}

TEST(ScaleReading, ScaleUnpluggedMidWeighNotifiesAndEmptiesTheWeight) {
    // The contract sends a disconnect as an EVENT with an EMPTY weight, not as silence and
    // not as "0" — so the shell can say "no scale" instead of going on displaying a weight
    // that is no longer true. Pinning it here because the fold is what preserves that: were
    // the empty string dropped as "no change", the stale 250 would stay on screen, settled
    // and confirmable, with nothing on the pan.
    PosEngineBridge bridge;
    bridge.applyScaleReading(s("250"), kStable, kScaleUp);

    QSignalSpy spy(&bridge, &PosEngineBridge::scaleReadingChanged);
    bridge.applyScaleReading(QString(), kSettling, kNoScale);

    EXPECT_EQ(spy.count(), 1);
    EXPECT_FALSE(bridge.scaleConnected());
    EXPECT_EQ(bridge.scaleWeightGrams(), QString());
    EXPECT_FALSE(bridge.scaleStable());
    // Still "valid": the engine HAS spoken about the scale. That is what separates
    // "no scale plugged in" from "no scale configured / nothing heard yet".
    EXPECT_TRUE(bridge.scaleReadingValid());
}

TEST(ScaleReading, ConnectedFlagAloneNotifies) {
    // Port recovered, pan still empty: same weight digits, a different fact, and the one that
    // moves the popup off "no scale detected".
    PosEngineBridge bridge;
    bridge.applyScaleReading(QString(), kSettling, kNoScale);

    QSignalSpy spy(&bridge, &PosEngineBridge::scaleReadingChanged);
    bridge.applyScaleReading(QString(), kSettling, kScaleUp);

    EXPECT_EQ(spy.count(), 1);
    EXPECT_TRUE(bridge.scaleConnected());
}
