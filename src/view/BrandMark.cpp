#include "BrandMark.hpp"

#include <QFile>
#include <QLoggingCategory>
#include <QPainter>
#include <QSvgRenderer>

namespace blissmont::view {
namespace {
Q_LOGGING_CATEGORY(lcBrand, "blissmont.shell.brand")

// From the file's viewBox ("195 95 1200 485"). Held here rather than parsed because the
// mark is a fixed asset: if it is ever re-drawn at another ratio, the test that compares a
// rendered mark against this number is what says so.
constexpr qreal kViewBoxWidth = 1200.0;
constexpr qreal kViewBoxHeight = 485.0;
}  // namespace

QString brandMarkResourcePath() {
    return QStringLiteral(":/qt/qml/Blissmont/Shell/icons/brand/blissmont-symbol.svg");
}

qreal brandMarkAspectRatio() { return kViewBoxWidth / kViewBoxHeight; }

QByteArray resolveCurrentColor(QByteArray svg, const QColor& ink) {
    if (!ink.isValid()) return svg;
    // name() is #rrggbb — the form the SVG's own fills use, so the file stays uniform.
    return svg.replace(kCurrentColorToken, ink.name(QColor::HexRgb).toLatin1());
}

QImage renderBrandMark(const QColor& ink, const QSize& size) {
    if (size.isEmpty()) return {};

    QFile file(brandMarkResourcePath());
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcBrand) << "brand mark missing from resources:" << brandMarkResourcePath();
        return {};
    }
    const QByteArray resolved = resolveCurrentColor(file.readAll(), ink);

    QSvgRenderer renderer(resolved);
    if (!renderer.isValid()) {
        qCWarning(lcBrand) << "brand mark will not parse";
        return {};
    }

    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // No composition trick afterwards: the colours are already correct in the SVG, which is
    // the whole point of resolving the token instead of repainting the result.
    renderer.render(&painter);
    painter.end();
    return image;
}

}  // namespace blissmont::view
