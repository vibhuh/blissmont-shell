// app/main.cpp — GUI bootstrap (spec §5).
// QGuiApplication + QML engine, load the Blissmont.Shell module's Main window. All C++ logic
// lives in libshell (linked here and by the tests); this file is pure presentation wiring.
// The bridge<->service connections and the frozen keymap (F-key Shortcuts) live in QML.
#include <QGuiApplication>
#include <QIcon>
#include <QPixmap>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#include "bridge/PosEngineBridge.hpp"
#include "services/EngineTarget.hpp"
#include "app/BrandMarkProvider.hpp"
#include "app/CarbonIconProvider.hpp"
#include "view/BrandMark.hpp"

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("BlissMont POS"));
    QGuiApplication::setOrganizationName(QStringLiteral("BlissMont"));

    QQuickStyle::setStyle(QStringLiteral("Basic"));  // deterministic, keyboard-first controls

    // ── Window / application icon ────────────────────────────────────────────
    // The same vendored mark the top bar draws. Its mountain is `currentColor`, which inside
    // the app resolves to the live theme's text colour — but a taskbar entry has no theme of
    // ours to follow and is painted once, at startup, so it is rendered in the LIGHT palette's
    // ink: that is the till's default appearance and the only ink the asset itself implies.
    // (If a brand navy is ever specified for the mark outside the app, this is the one place
    // that changes.)
    {
        const QColor iconInk(0x15, 0x18, 0x1d);   // Theme light palette `text`
        QIcon icon;
        for (const int edge : {16, 24, 32, 48, 64, 128, 256}) {
            const QSize box(qRound(edge * blissmont::view::brandMarkAspectRatio()), edge);
            const QImage rendered = blissmont::view::renderBrandMark(iconInk, box);
            if (!rendered.isNull()) icon.addPixmap(QPixmap::fromImage(rendered));
        }
        if (!icon.isNull()) QGuiApplication::setWindowIcon(icon);
    }

    // Where the engine lives: --engine <host:port>, else $BLISSMONT_ENGINE_TARGET, else
    // localhost:50080 (services/EngineTarget.hpp). Resolved BEFORE the QML engine loads, so
    // the bridge singleton cannot be instantiated with one target and connected with another
    // — Main.qml's Component.onCompleted runs during loadFromModule().
    blissmont::bridge::PosEngineBridge::setDefaultTarget(
        blissmont::services::resolveEngineTarget(QCoreApplication::arguments(),
                                                 QProcessEnvironment::systemEnvironment()));

    QQmlApplicationEngine engine;
    // The ONE icon family (IBM Carbon, vendored under qml/icons/carbon). components/Icon.qml
    // requests image://carbon/<name>/<colour>; the provider rasterises the real SVG and tints
    // it. Registered before the module loads so the first frame already has its glyphs.
    engine.addImageProvider(QStringLiteral("carbon"), new blissmont::app::CarbonIconProvider);
    // The brand mark is its own provider: two-coloured, and only half of it follows the ink.
    engine.addImageProvider(QStringLiteral("brand"), new blissmont::app::BrandMarkProvider);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

    engine.loadFromModule("Blissmont.Shell", "Main");

    return app.exec();
}
