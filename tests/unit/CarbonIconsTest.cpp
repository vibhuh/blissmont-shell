// tests/unit/CarbonIconsTest.cpp — the icon vocabulary, headless.
//
// WHY THIS FILE EXISTS. The shell used to carry its icons as a QML string table of hand-typed
// stroke paths. A typo in a path drew a wrong shape, a missing key drew NOTHING, and neither
// could fail anywhere but on a till — a blank square where "Charge" should be is the kind of
// defect that reaches a counter because no build step was ever in a position to notice it.
//
// The icons are now the real IBM Carbon SVGs, vendored under qml/icons/carbon, resolved
// through ONE table in CarbonIconProvider. That makes the whole vocabulary enumerable, so this
// suite walks it: every name the shell can ask for must map to a vendored file, and that file
// must rasterise to visible, correctly-tinted pixels. An icon that is merely declared is not
// an icon.
#include <gtest/gtest.h>

#include <QColor>
#include <QImage>
#include <QSize>
#include <QStringList>

#include "view/CarbonIcons.hpp"

using blissmont::view::carbonStem;
using blissmont::view::iconNames;
using blissmont::view::parseIconRequest;
using blissmont::view::renderIcon;

namespace {

// Fraction of an icon's pixels that carry some alpha. A glyph on a 32×32 grid covers a modest
// share of the box, so this only has to be "not blank".
double inkFraction(const QImage& img) {
    if (img.isNull()) return 0.0;
    int inked = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(img.pixel(x, y)) > 0) ++inked;
        }
    }
    return static_cast<double>(inked) / (img.width() * img.height());
}

}  // namespace

// The one test that cannot be satisfied by a plausible-looking table: ask for every name the
// shell knows and require real pixels back. A name added to the table without its SVG, or an
// SVG dropped from the vendored set, fails here.
TEST(CarbonIcons, EveryNameInTheVocabularyRenders) {
    const QStringList names = iconNames();
    ASSERT_FALSE(names.isEmpty()) << "the icon vocabulary is empty — Icon.qml would draw nothing";

    for (const QString& name : names) {
        const QImage img = renderIcon(name, QColor(Qt::white), 32);
        ASSERT_FALSE(img.isNull()) << "icon '" << name.toStdString()
                                   << "' maps to no vendored Carbon SVG";
        EXPECT_EQ(img.size(), QSize(32, 32)) << "icon '" << name.toStdString() << "'";
        EXPECT_GT(inkFraction(img), 0.01)
            << "icon '" << name.toStdString()
            << "' rasterised to (almost) nothing — a blank square on screen";
    }
}

// The names the SHELL actually binds to. Kept explicit rather than derived from the table, so
// renaming a key in the provider cannot quietly break the QML that asks for it: the two lists
// must be changed together, which is the point.
TEST(CarbonIcons, TheNamesTheShellBindsToAllResolve) {
    const QStringList used = {
        // Bottom action bar — the seven business verbs.
        QStringLiteral("charge"), QStringLiteral("hold"), QStringLiteral("discount"),
        QStringLiteral("sundry"), QStringLiteral("print"), QStringLiteral("void"),
        QStringLiteral("tasks"),
        // Tasks launcher, Exit last.
        QStringLiteral("history"), QStringLiteral("payout"), QStringLiteral("cashin"),
        QStringLiteral("opendrawer"), QStringLiteral("xreport"), QStringLiteral("zreport"),
        QStringLiteral("beginday"), QStringLiteral("closeshift"), QStringLiteral("calculator"),
        QStringLiteral("settings"), QStringLiteral("exit"),
        // Search panel scope + view toggles.
        QStringLiteral("search"), QStringLiteral("barcode"), QStringLiteral("list"),
        QStringLiteral("grid"),
        // Shared controls and devices.
        QStringLiteral("plus"), QStringLiteral("minus"), QStringLiteral("check"),
        QStringLiteral("close"), QStringLiteral("customer"), QStringLiteral("scale"),
    };
    for (const QString& name : used) {
        EXPECT_FALSE(carbonStem(name).isEmpty())
            << "the shell binds Icon.name = '" << name.toStdString()
            << "' but the provider has no entry for it";
    }
}

// Charge is payment, Hold is pause, Void is cancel — NOT a dustbin. These three are pinned by
// name because they are the ones a redesign is most likely to "tidy": a trash can on the Void
// key tells a cashier they are deleting a record, in front of the customer whose bill it is.
TEST(CarbonIcons, TheVerbsMapToTheGlyphThatMeansTheVerb) {
    EXPECT_EQ(carbonStem(QStringLiteral("charge")),
              QStringLiteral("purchase"));
    EXPECT_EQ(carbonStem(QStringLiteral("hold")), QStringLiteral("pause"));
    EXPECT_EQ(carbonStem(QStringLiteral("void")),
              QStringLiteral("misuse--outline"));
    EXPECT_FALSE(carbonStem(QStringLiteral("void")).contains(
        QStringLiteral("trash")))
        << "Void is a refusal, not a deletion";
}

TEST(CarbonIcons, AnUnknownNameRendersNothingRatherThanSomethingWrong) {
    EXPECT_TRUE(carbonStem(QStringLiteral("no-such-icon")).isEmpty());
    EXPECT_TRUE(renderIcon(QStringLiteral("no-such-icon"), Qt::white, 32).isNull())
        << "an unknown name must fail loudly (Image.Error), not draw a stand-in";
}

// The tint is the whole reason the SVGs are rasterised here instead of being shown as images:
// one vendored asset has to serve Theme.text, textMuted, danger, accent and selectionText, in
// light and dark mode, without a second file per colour.
TEST(CarbonIcons, TheGlyphTakesTheRequestedColour) {
    const QColor wanted(0xEF, 0x44, 0x44);  // Theme.danger (dark palette)
    const QImage img = renderIcon(QStringLiteral("void"), wanted, 32);
    ASSERT_FALSE(img.isNull());

    bool sawOpaqueInk = false;
    for (int y = 0; y < img.height() && !sawOpaqueInk; ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QRgb px = img.pixel(x, y);
            if (qAlpha(px) == 255) {
                EXPECT_EQ(qRed(px), wanted.red());
                EXPECT_EQ(qGreen(px), wanted.green());
                EXPECT_EQ(qBlue(px), wanted.blue());
                sawOpaqueInk = true;
                break;
            }
        }
    }
    EXPECT_TRUE(sawOpaqueInk) << "no fully-opaque pixel to check the tint against";
}

// Carbon draws on a 32×32 grid; the bar asks for 26pt and a HiDPI panel asks for twice that.
// Rasterising at the requested size (rather than scaling a 32px bitmap) is what keeps an icon
// crisp on the 1080p touchscreens these tills ship with.
TEST(CarbonIcons, RendersAtTheRequestedPixelSize) {
    for (const int px : {18, 26, 52, 64}) {
        const QImage img = renderIcon(QStringLiteral("charge"), Qt::white, px);
        ASSERT_FALSE(img.isNull());
        EXPECT_EQ(img.size(), QSize(px, px));
        EXPECT_GT(inkFraction(img), 0.01) << "at " << px << "px";
    }
}
