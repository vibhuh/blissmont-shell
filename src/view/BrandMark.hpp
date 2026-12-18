// view/BrandMark.hpp — the BlissMont symbol (navy mountain, golden sun arc), rendered.
//
// The mark is ONE vendored file, kept byte-identical to the one supplied (metadata and
// all): qml/icons/brand/blissmont-symbol.svg. It is two-coloured by design —
//
//   · the sun arc is a fixed brand gold (#f3ac05) baked into the file;
//   · the mountain is `fill="currentColor"`, i.e. it takes the colour of the context it
//     is drawn in, which on this till means the theme's text colour.
//
// Qt's QSvgRenderer does not implement `currentColor` (it is an SVG/CSS cascade feature and
// the renderer has no cascade to inherit from). Two ways not to solve that:
//
//   · tint the whole rendered image the way components/Icon.qml tints a Carbon glyph —
//     that is a SourceIn flood, so it repaints the sun arc as well and the mark loses the
//     half of itself that is brand-fixed;
//   · keep two hand-edited copies of the file, one per theme — two files to re-vendor, two
//     chances to drift, and nothing to do when a third surface wants a third ink.
//
// What this does instead is what a browser does: resolve `currentColor` to the ink the
// caller asks for, then render. The substitution happens on a COPY of the bytes in memory,
// so the vendored file is never edited and stays comparable with what was supplied.
#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QSize>
#include <QString>

namespace blissmont::view {

// The brand gold, as authored in the file. Named here so a test can assert it survives
// rendering; the value's home is the SVG, not this header.
inline constexpr char kBrandGold[] = "#f3ac05";

// The token the SVG uses for the part that follows its context.
inline constexpr char kCurrentColorToken[] = "currentColor";

[[nodiscard]] QString brandMarkResourcePath();

// `svg` with every `currentColor` replaced by `ink` as #rrggbb. Pure, so the rule can be
// tested without a renderer.
[[nodiscard]] QByteArray resolveCurrentColor(QByteArray svg, const QColor& ink);

// The mark at `size`, aspect ratio preserved, on transparency. A null QImage if the
// resource is missing or will not parse.
[[nodiscard]] QImage renderBrandMark(const QColor& ink, const QSize& size);

// The mark's natural aspect ratio (width / height), from its viewBox.
[[nodiscard]] qreal brandMarkAspectRatio();

}  // namespace blissmont::view
