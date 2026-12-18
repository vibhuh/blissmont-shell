// app/main.cpp — GUI bootstrap (spec §5).
// QGuiApplication + QML engine, load the Blissmont.Shell module's Main window. All C++ logic
// lives in libshell (linked here and by the tests); this file is pure presentation wiring.
// The bridge<->service connections and the frozen keymap (F-key Shortcuts) live in QML.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

#include "bridge/PosEngineBridge.hpp"
#include "services/EngineTarget.hpp"
#include "app/CarbonIconProvider.hpp"

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("BlissMont POS"));
    QGuiApplication::setOrganizationName(QStringLiteral("BlissMont"));

    QQuickStyle::setStyle(QStringLiteral("Basic"));  // deterministic, keyboard-first controls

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

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

    engine.loadFromModule("Blissmont.Shell", "Main");

    return app.exec();
}
