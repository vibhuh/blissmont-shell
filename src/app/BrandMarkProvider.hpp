// app/BrandMarkProvider.hpp — `image://brand/<rrggbb>` for the BlissMont symbol.
//
// A sibling of CarbonIconProvider and deliberately NOT the same provider: a Carbon glyph is
// one colour and is tinted whole, while the brand mark is two-coloured and only its mountain
// follows the ink (view/BrandMark). Serving both from one provider would mean one of the two
// rules quietly applying to the wrong asset.
//
// The colour rides the URL PATH rather than a query, for the same reason it does on the
// Carbon provider: '#' opens a URL fragment, and a query string is not guaranteed to reach
// the provider's id.
#pragma once

#include <QQuickImageProvider>

namespace blissmont::app {

class BrandMarkProvider : public QQuickImageProvider {
public:
    BrandMarkProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

}  // namespace blissmont::app
