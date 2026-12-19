// tests/qml/main.cpp — Qt Quick Test entry for the QML suites in this directory.
//
// WHY A QML SUITE AT ALL. Everything else in this repo is testable without a scene graph
// (spec §2, library-first) and stays that way. But four of the rules in this build live
// irreducibly in QML and nowhere else: which action-bar buttons are ENABLED for a given bill,
// that Exit is the last item of the Tasks menu and refuses to run with a bill open, that the
// shortcut hints are large enough and contrasted enough to read, and that the one Icon
// component actually resolves a glyph. Each of those used to be provable only by looking at a
// screenshot. These suites instantiate the REAL components (components/ActionBar.qml,
// components/TasksMenu.qml, components/ExitGuard.qml, components/Icon.qml, theme/Theme.qml) so
// the rules cannot drift from the thing on the screen.
#include <QQmlEngine>
#include <QtQuickTest>

#include "app/BrandMarkProvider.hpp"
#include "app/CarbonIconProvider.hpp"

// The icon provider is registered here for the same reason app/main.cpp registers it: without
// it, every Icon in the shell is an "Invalid image provider" and a blank square. Registering it
// in the test harness too means tst_Icon.qml proves the whole path — the vocabulary table, the
// vendored resource aliases and the QML URL — in the engine that the app uses, not in a mock.
class ShellQmlTestSetup : public QObject {
    Q_OBJECT

public slots:
    void qmlEngineAvailable(QQmlEngine* engine) {
        engine->addImageProvider(QStringLiteral("carbon"),
                                 new blissmont::app::CarbonIconProvider);
        // The brand mark comes through its own provider, for the same reason: tst_BrandMark
        // then exercises the real vendored SVG and the real currentColor resolution.
        engine->addImageProvider(QStringLiteral("brand"),
                                 new blissmont::app::BrandMarkProvider);
    }
};

QUICK_TEST_MAIN_WITH_SETUP(shell_qml, ShellQmlTestSetup)

#include "main.moc"
