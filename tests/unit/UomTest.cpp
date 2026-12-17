// tests/unit/UomTest.cpp — "is this item sold by weight?", headless.
//
// This classifier decides whether the sale screen asks the cashier to type a quantity or to
// put the item on the scale. It gets a test because it is a STOPGAP (core/Uom.hpp: the
// terminal contract carries a UOM *code*, never a category) and a stopgap's whole risk is
// quietly becoming the system of record. Pinning the cases makes the next person's edit a
// deliberate one — in particular the deliberate EXCLUSIONS, which look like omissions until
// you read why they are not.
#include <gtest/gtest.h>

#include <QString>

#include "core/Uom.hpp"

using blissmont::core::isGramUom;
using blissmont::core::isWeighedUom;

namespace {
QString s(const char* literal) { return QString::fromUtf8(literal); }
}  // namespace

TEST(Uom, UnEceMassCodesAreWeighed) {
    // The brief's "KGM, GM, etc." — UN/ECE Recommendation 20.
    EXPECT_TRUE(isWeighedUom(s("KGM")));   // kilogram
    EXPECT_TRUE(isWeighedUom(s("GRM")));   // gram
    EXPECT_TRUE(isWeighedUom(s("MGM")));   // milligram
    EXPECT_TRUE(isWeighedUom(s("TNE")));   // tonne
    EXPECT_TRUE(isWeighedUom(s("LBR")));   // pound
}

TEST(Uom, CbicUqcMassCodesAreWeighed) {
    // What pos.v1.ProductCacheItem.uom_code actually carries when the item's UOM has a
    // statutory code: India's CBIC UQC set.
    EXPECT_TRUE(isWeighedUom(s("KGS")));
    EXPECT_TRUE(isWeighedUom(s("GMS")));
    EXPECT_TRUE(isWeighedUom(s("QTL")));
    EXPECT_TRUE(isWeighedUom(s("TON")));
}

TEST(Uom, FreeFormAbbreviationsAreWeighed) {
    // "else the UOM's free-form code" — what a real UOM master holds when nobody mapped a
    // statutory code. This is the arm that can never be complete; these are the common ones.
    EXPECT_TRUE(isWeighedUom(s("kg")));
    EXPECT_TRUE(isWeighedUom(s("g")));
    EXPECT_TRUE(isWeighedUom(s("gm")));
    EXPECT_TRUE(isWeighedUom(s("grams")));
    EXPECT_TRUE(isWeighedUom(s("Kilogram")));
}

TEST(Uom, MatchingIgnoresCaseAndSurroundingSpace) {
    // Catalogue text is typed by humans; " Kg " is the same unit as "KGM" is not.
    EXPECT_TRUE(isWeighedUom(s("  kg  ")));
    EXPECT_TRUE(isWeighedUom(s("kGm")));
}

TEST(Uom, CountedAndNonMassUnitsAreNotWeighed) {
    // The common case by far — and the one that must stay fast and silent: a counted item
    // gets no scale dialog.
    EXPECT_FALSE(isWeighedUom(s("NOS")));   // numbers
    EXPECT_FALSE(isWeighedUom(s("PCS")));   // pieces
    EXPECT_FALSE(isWeighedUom(s("BOX")));
    EXPECT_FALSE(isWeighedUom(s("DOZ")));
    EXPECT_FALSE(isWeighedUom(s("LTR")));   // volume, not mass — a liquid is metered, not weighed
    EXPECT_FALSE(isWeighedUom(s("MLT")));
    EXPECT_FALSE(isWeighedUom(s("MTR")));   // length
    EXPECT_FALSE(isWeighedUom(s("SQM")));   // area
}

TEST(Uom, MissingUomIsCountedNotWeighed) {
    // "Empty means the item has no UOM set" (pos.v1.ProductCacheItem.uom_code). Fail closed:
    // an unknown unit must not open a scale dialog on a till that may have no scale.
    EXPECT_FALSE(isWeighedUom(QString()));
    EXPECT_FALSE(isWeighedUom(s("")));
    EXPECT_FALSE(isWeighedUom(s("   ")));
    EXPECT_FALSE(isWeighedUom(s("WHATEVER")));
}

TEST(Uom, AmbiguousSingleLetterTonneIsExcluded) {
    // Deliberate exclusion, not an oversight: bare "T" reads as tonne but is also a real
    // free-form code for "tin"/"tube" in UOM masters. A false positive here opens a modal
    // scale dialog over a counted item, which is the worse failure of the two.
    EXPECT_FALSE(isWeighedUom(s("T")));
    EXPECT_FALSE(isWeighedUom(s("t")));
}

// ── isGramUom — "is a reading in grams already this item's quantity?" ─────────────────────
// The wire carries grams — the engine converts the device's unit at the port — and nothing
// converts after that, at either end. So this predicate is the only thing standing between
// a kilogram-priced item and a thousandfold overcharge: the popup
// refuses what it says no to. It is a NARROWER question than isWeighedUom — every gram unit
// is a mass unit, but a mass unit is usually not a gram.

TEST(Uom, GramUnitsAreGramPriced) {
    EXPECT_TRUE(isGramUom(s("GRM")));    // UN/ECE Rec 20
    EXPECT_TRUE(isGramUom(s("GMS")));    // CBIC UQC
    EXPECT_TRUE(isGramUom(s("g")));
    EXPECT_TRUE(isGramUom(s("gm")));
    EXPECT_TRUE(isGramUom(s(" Grams ")));
}

TEST(Uom, OtherMassUnitsAreNotGramPriced) {
    // The whole point: these ARE weighed, and their reading must NOT be billed as typed.
    // 250 g of tomatoes priced per kilogram is 0.25, never 250.
    EXPECT_TRUE(isWeighedUom(s("KGM")));
    EXPECT_FALSE(isGramUom(s("KGM")));

    EXPECT_TRUE(isWeighedUom(s("KGS")));
    EXPECT_FALSE(isGramUom(s("KGS")));

    EXPECT_TRUE(isWeighedUom(s("QTL")));
    EXPECT_FALSE(isGramUom(s("QTL")));

    EXPECT_TRUE(isWeighedUom(s("LBR")));
    EXPECT_FALSE(isGramUom(s("LBR")));
}

TEST(Uom, UnknownUnitIsNotGramPriced) {
    // Unknown is NOT "grams by default". The popup distinguishes the two: an unknown unit is
    // an absence it cannot check, a known non-gram unit is a refusal.
    EXPECT_FALSE(isGramUom(QString()));
    EXPECT_FALSE(isGramUom(s("")));
    EXPECT_FALSE(isGramUom(s("NOS")));
}
