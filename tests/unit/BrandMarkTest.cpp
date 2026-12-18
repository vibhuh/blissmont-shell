// tests/unit/BrandMarkTest.cpp — the brand symbol is two-coloured, and has to stay that way.
//
// The mark's mountain is `fill="currentColor"` and its sun arc is a fixed #f3ac05. The
// obvious way to theme it — tint the rendered image, the way components/Icon.qml tints a
// Carbon glyph — floods BOTH, and the mark comes out as a single-colour silhouette with the
// brand's own gold repainted. These assertions are what stops that: whatever ink is asked
// for, the arc must still be gold.
#include <QColor>
#include <QFile>
#include <QImage>
#include <QSet>

#include <gtest/gtest.h>

#include "view/BrandMark.hpp"

using blissmont::view::brandMarkAspectRatio;
using blissmont::view::kBrandGold;
using blissmont::view::kCurrentColorToken;
using blissmont::view::renderBrandMark;
using blissmont::view::resolveCurrentColor;

namespace {

// Opaque colours present in the rendered image, ignoring antialiased edge pixels (which are
// blends of the two fills and of transparency, and say nothing about what was painted).
QSet<QRgb> solidColours(const QImage& image) {
    QSet<QRgb> seen;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.alpha() == 255) seen.insert(c.rgb());
        }
    }
    return seen;
}

bool containsNear(const QSet<QRgb>& colours, const QColor& wanted, int tolerance = 6) {
    for (const QRgb rgb : colours) {
        const QColor c(rgb);
        if (std::abs(c.red() - wanted.red()) <= tolerance
            && std::abs(c.green() - wanted.green()) <= tolerance
            && std::abs(c.blue() - wanted.blue()) <= tolerance) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST(BrandMark, TheMountainTakesTheInkAndTheSunArcKeepsTheBrandGold) {
    const QColor ink(0x15, 0x18, 0x1d);   // the light theme's text colour
    const QImage image = renderBrandMark(ink, QSize(240, 97));
    ASSERT_FALSE(image.isNull()) << "the vendored mark did not render at all";

    const QSet<QRgb> colours = solidColours(image);
    EXPECT_TRUE(containsNear(colours, ink))
        << "the mountain does not follow the theme — currentColor was not resolved";
    EXPECT_TRUE(containsNear(colours, QColor(kBrandGold)))
        << "the sun arc is no longer " << kBrandGold
        << " — the mark has been flooded with one colour and lost the half that is "
           "brand-fixed, not theme-fixed";
}

TEST(BrandMark, TheSameGoldSurvivesEveryInk) {
    const QColor light(0x15, 0x18, 0x1d);
    const QColor dark(0xe8, 0xea, 0xed);   // the dark theme's text colour

    const QSet<QRgb> inLight = solidColours(renderBrandMark(light, QSize(240, 97)));
    const QSet<QRgb> inDark = solidColours(renderBrandMark(dark, QSize(240, 97)));

    EXPECT_TRUE(containsNear(inLight, light));
    EXPECT_TRUE(containsNear(inDark, dark));
    EXPECT_TRUE(containsNear(inLight, QColor(kBrandGold)));
    EXPECT_TRUE(containsNear(inDark, QColor(kBrandGold)))
        << "the gold changed with the theme; it is the one part of the mark that must not";
    EXPECT_FALSE(containsNear(inDark, light))
        << "the light theme's ink is still in the dark rendering";
}

TEST(BrandMark, ResolvingCurrentColorTouchesNothingElse) {
    const QByteArray svg =
        R"(<svg><path fill="#f3ac05" d="M0 0"/><path fill="currentColor" d="M1 1"/></svg>)";
    const QByteArray out = resolveCurrentColor(svg, QColor(0x12, 0x34, 0x56));

    EXPECT_TRUE(out.contains("#123456"));
    EXPECT_FALSE(out.contains(kCurrentColorToken));
    EXPECT_TRUE(out.contains("#f3ac05")) << "the fixed fill was rewritten too";
    EXPECT_TRUE(out.contains(R"(d="M0 0")")) << "geometry was altered";
}

// The file carries C2PA provenance metadata. It is vendored exactly as supplied, so the
// renderer has to cope with a namespace it knows nothing about rather than the file being
// trimmed to suit it.
TEST(BrandMark, TheVendoredFileKeepsItsProvenanceMetadataAndStillRenders) {
    QFile file(blissmont::view::brandMarkResourcePath());
    ASSERT_TRUE(file.open(QIODevice::ReadOnly)) << "the mark is not in the resources";
    const QByteArray bytes = file.readAll();

    EXPECT_TRUE(bytes.contains("c2pa:manifest"))
        << "the supplied file's provenance metadata has been stripped";
    EXPECT_TRUE(bytes.contains(kCurrentColorToken))
        << "the file no longer delegates the mountain's colour to its context — someone has "
           "hand-coloured the vendored copy, which is the thing this design avoids";
    EXPECT_FALSE(renderBrandMark(QColor(Qt::black), QSize(64, 26)).isNull());
}

TEST(BrandMark, ItKeepsItsShape) {
    // 1200x485 from the viewBox. A mark squashed to fit a bar is a different mark.
    EXPECT_NEAR(brandMarkAspectRatio(), 1200.0 / 485.0, 0.001);

    const QImage image = renderBrandMark(QColor(Qt::black), QSize(240, 97));
    ASSERT_FALSE(image.isNull());
    EXPECT_EQ(image.width(), 240);
    EXPECT_EQ(image.height(), 97);
}

TEST(BrandMark, AnEmptySizeRendersNothingRatherThanCrashing) {
    EXPECT_TRUE(renderBrandMark(QColor(Qt::black), QSize(0, 0)).isNull());
    EXPECT_TRUE(renderBrandMark(QColor(Qt::black), QSize(10, 0)).isNull());
}
