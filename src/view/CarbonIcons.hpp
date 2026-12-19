// view/CarbonIcons.hpp — the renderer behind components/Icon.qml.
//
// The shell draws every glyph from ONE icon family: IBM Carbon (Apache-2.0; the licence and
// the untouched SVGs are vendored under qml/icons/carbon/). Carbon's icons are FILLED paths on
// a 32×32 grid, several paths per icon, some carrying their own transform — so the previous
// approach of re-typing each glyph as stroke path data into a QML string table could not
// render them faithfully, and every hand-typed `d` was a glyph that silently drifted from the
// family it claimed to belong to. The SVGs are therefore consumed AS SHIPPED and rasterised
// here by QSvgRenderer.
//
// Colour is a QPainter SourceIn composite, not a shader or an effect: the shell tints one
// glyph to one theme colour at a time (Theme.text / textMuted / danger / accent /
// selectionText), the result must be identical in light and dark mode, and a mask-based
// MultiEffect pipeline would put that guarantee in a graph of texture providers whose
// behaviour depends on whether the source item happens to be visible. A pixel composite is
// exact, headless-testable, and cached by QQuickPixmapCache per (name, colour, size).
//
// URL form, as components/Icon.qml builds it:
//     image://carbon/<name>/<rrggbb|aarrggbb>
// The colour rides the PATH, not a query string, because a '#' in a URL opens a fragment and a
// query is not guaranteed to reach an image provider's id.
//
// <name> is the SHELL's name for the glyph ("charge", "void", "exit"), not Carbon's file stem.
// The mapping between the two is the whole icon vocabulary of the product and lives here, in
// one table, where a unit test can walk it: a semantic name that maps to nothing is then a
// failing test rather than an empty square on a till at a counter.
//
// This header carries NO Qt Quick dependency — QQuickImageProvider lives in Qt6::Quick, and
// libshell is the part of the shell that compiles and tests without a scene graph (spec §2,
// "library-first"). The eleven-line provider that plugs these functions into the QML engine
// sits in app/CarbonIconProvider, next to the engine it registers with.
#pragma once

#include <QColor>
#include <QImage>
#include <QString>
#include <QStringList>

namespace blissmont::view {

// The Carbon file stem for a shell icon name, or an empty string if the name is not part of
// the vocabulary.
[[nodiscard]] QString carbonStem(const QString& name);
// Every shell icon name, sorted. The test renders all of them.
[[nodiscard]] QStringList iconNames();
// Absolute resource path of a vendored Carbon SVG for a shell icon name ("" if unknown).
[[nodiscard]] QString resourcePath(const QString& name);
// Render one glyph at `pixelSize` px square, tinted. A null QImage for an unknown name or a
// missing SVG — Image then reports Image.Error, which is louder than a blank glyph.
[[nodiscard]] QImage renderIcon(const QString& name, const QColor& color, int pixelSize);

// One image-provider id ("<name>/<colour-hex>") split into its parts. Separated from the
// provider so the URL contract Icon.qml builds against is pinned by a test, not by the first
// till that shows a black icon on a dark panel.
struct IconRequest {
    QString name;
    QColor color;  // invalid when the id carried no parsable colour
};
[[nodiscard]] IconRequest parseIconRequest(const QString& id);

}  // namespace blissmont::view
