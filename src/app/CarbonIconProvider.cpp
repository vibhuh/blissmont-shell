// app/CarbonIconProvider.cpp — see CarbonIconProvider.hpp.
#include "app/CarbonIconProvider.hpp"

#include "view/CarbonIcons.hpp"

namespace blissmont::app {
namespace {
// Carbon's own grid, and the floor for a request that carries no size at all.
constexpr int kDefaultPixelSize = 32;
}  // namespace

QImage CarbonIconProvider::requestImage(const QString& id, QSize* size,
                                        const QSize& requestedSize) {
    const view::IconRequest req = view::parseIconRequest(id);
    const int px = requestedSize.width() > 0    ? requestedSize.width()
                   : requestedSize.height() > 0 ? requestedSize.height()
                                                : kDefaultPixelSize;
    QImage img = view::renderIcon(req.name, req.color, px);
    if (size) *size = img.size();
    return img;
}

}  // namespace blissmont::app
