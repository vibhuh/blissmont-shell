// app/CarbonIconProvider.hpp — the QML engine's adapter onto view/CarbonIcons.
//
// Deliberately thin and deliberately HERE rather than in libshell: QQuickImageProvider lives
// in Qt6::Quick, and libshell is the half of the shell that builds and tests with no scene
// graph (spec §2). Everything this class decides — which SVG, what colour, what size — is a
// function in view/CarbonIcons that the unit suite drives directly; what is left is the
// registration glue, which only a running QML engine can exercise.
#pragma once

#include <QQuickImageProvider>

namespace blissmont::app {

class CarbonIconProvider : public QQuickImageProvider {
public:
    CarbonIconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

}  // namespace blissmont::app
