#include "BrandMarkProvider.hpp"

#include <QColor>

#include "view/BrandMark.hpp"

namespace blissmont::app {
namespace {
// Tall enough that the top bar's mark is crisp on a 2x display without a sourceSize.
constexpr int kDefaultHeight = 48;
}  // namespace

BrandMarkProvider::BrandMarkProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage BrandMarkProvider::requestImage(const QString& id, QSize* size,
                                       const QSize& requestedSize) {
    const QColor ink(QStringLiteral("#") + id);

    // Whichever dimension the caller fixed, the other follows the viewBox: the mark is never
    // stretched to fill a bar.
    const qreal ratio = view::brandMarkAspectRatio();
    QSize target = requestedSize;
    if (target.height() > 0 && target.width() <= 0) {
        target.setWidth(qRound(target.height() * ratio));
    } else if (target.width() > 0 && target.height() <= 0) {
        target.setHeight(qRound(target.width() / ratio));
    } else if (target.isEmpty()) {
        target = QSize(qRound(kDefaultHeight * ratio), kDefaultHeight);
    }

    QImage image = view::renderBrandMark(ink, target);
    if (size) *size = image.size();
    return image;
}

}  // namespace blissmont::app
