// tests/unit/ConfigServiceTest.cpp — ConfigService hydration, headless, no engine.
// Proves the v1.1.0 gap closure at the service boundary: a ConfigUpdated payload
// (delivered here directly via applyConfig, exactly as PosEngineBridge::configUpdated
// would) populates the view-facing properties and flips `loaded`. The reconnect
// re-apply is idempotent — re-pushing the same config on every (re)connect must not
// emit a spurious `changed()`.
#include <gtest/gtest.h>

#include <QSignalSpy>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "services/ConfigService.hpp"

using blissmont::services::ConfigService;

namespace {
// Build one device-domain payment-method row as the bridge projects it.
QVariantMap pm(const QString& method, int sortOrder, bool enabled,
               const QString& referenceMode = QStringLiteral("none"),
               const QString& hotkey = QString()) {
    return QVariantMap{
        {QStringLiteral("method"), method},
        {QStringLiteral("displayName"), method.toUpper()},
        {QStringLiteral("hotkey"), hotkey},
        {QStringLiteral("sortOrder"), sortOrder},
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("referenceMode"), referenceMode},
    };
}
}  // namespace

TEST(ConfigService, DefaultsUnloadedUntilFirstConfig) {
    ConfigService cfg;
    EXPECT_FALSE(cfg.loaded());  // pre-hydration fallback only
}

TEST(ConfigService, ApplyConfigHydratesPropertiesAndFlipsLoaded) {
    ConfigService cfg;
    QSignalSpy spy(&cfg, &ConfigService::changed);

    cfg.applyConfig(/*allowReturns=*/false, /*payoutEnabled=*/false,
                    /*allowDiscounts=*/true, QStringLiteral("auto"), QStringLiteral("Rs"), {});

    EXPECT_TRUE(cfg.loaded());
    EXPECT_FALSE(cfg.allowReturns());
    EXPECT_FALSE(cfg.payoutEnabled());
    EXPECT_TRUE(cfg.allowDiscounts());
    EXPECT_EQ(cfg.tenderCompleteMode(), QStringLiteral("auto"));
    // The legacy ASCII "Rs" normalizes to the canonical ₹ glyph (R1.3 — no "Rs" in the
    // running UI); it is the same currency, just the proper symbol.
    EXPECT_EQ(cfg.currencySymbol(), QStringLiteral("₹"));
    EXPECT_EQ(spy.count(), 1);
}

TEST(ConfigService, ReapplyingSameConfigIsIdempotent) {
    ConfigService cfg;
    QSignalSpy spy(&cfg, &ConfigService::changed);

    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("₹"), {});
    // The engine re-pushes config on every (re)connect; an unchanged payload must
    // not churn bindings.
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("₹"), {});

    EXPECT_EQ(spy.count(), 1);  // exactly one notify across two identical applies
    EXPECT_TRUE(cfg.loaded());
}

TEST(ConfigService, RehydrationAppliesChangedConfig) {
    ConfigService cfg;
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("₹"), {});

    QSignalSpy spy(&cfg, &ConfigService::changed);
    // Reconnect after a server-side config change: new values must take effect.
    cfg.applyConfig(false, false, true, QStringLiteral("auto"), QStringLiteral("Rs"), {});

    EXPECT_EQ(spy.count(), 1);
    EXPECT_FALSE(cfg.allowReturns());
    EXPECT_EQ(cfg.tenderCompleteMode(), QStringLiteral("auto"));
}

// ── Payment methods (contracts v1.2.0) ────────────────────────────────────────

TEST(ConfigService, EnabledPaymentMethodsDropsDisabledAndSortsBySortOrder) {
    ConfigService cfg;
    QVariantList methods{
        pm(QStringLiteral("card"), /*sortOrder=*/2, /*enabled=*/true),
        pm(QStringLiteral("cash"), /*sortOrder=*/0, /*enabled=*/true),
        pm(QStringLiteral("voucher"), /*sortOrder=*/1, /*enabled=*/false),  // dropped
    };
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), methods);

    const QVariantList e = cfg.enabledPaymentMethods();
    ASSERT_EQ(e.size(), 2);  // voucher (disabled) dropped
    EXPECT_EQ(e[0].toMap().value("method").toString(), QStringLiteral("cash"));  // sortOrder 0
    EXPECT_EQ(e[1].toMap().value("method").toString(), QStringLiteral("card"));  // sortOrder 2
}

TEST(ConfigService, ReapplyingSamePaymentMethodsIsIdempotent) {
    ConfigService cfg;
    QVariantList methods{pm(QStringLiteral("cash"), 0, true),
                         pm(QStringLiteral("upi"), 1, true, QStringLiteral("required"))};
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), methods);

    QSignalSpy spy(&cfg, &ConfigService::changed);
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), methods);
    EXPECT_EQ(spy.count(), 0);  // unchanged methods -> no churn

    // A change in the methods alone must notify.
    QVariantList changed{pm(QStringLiteral("cash"), 0, true)};
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), changed);
    EXPECT_EQ(spy.count(), 1);
    EXPECT_EQ(cfg.enabledPaymentMethods().size(), 1);
}

// ── Payout categories (terminal.v1 TerminalConfig.payout_categories) ──────────

TEST(ConfigService, ProjectsPayoutCategoryKeys) {
    ConfigService cfg;
    const QStringList cats{QStringLiteral("supplier"), QStringLiteral("petty_cash"),
                           QStringLiteral("drop_to_safe")};
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), {},
                    false, QStringLiteral("cash"), QStringLiteral("never"), false, false,
                    QString(), cats);
    EXPECT_EQ(cfg.payoutCategories(), cats);  // keys ride through verbatim, order preserved
}

TEST(ConfigService, ReapplyingSamePayoutCategoriesIsIdempotent) {
    ConfigService cfg;
    const QStringList cats{QStringLiteral("supplier"), QStringLiteral("owner_draw")};
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), {},
                    false, QStringLiteral("cash"), QStringLiteral("never"), false, false,
                    QString(), cats);

    QSignalSpy spy(&cfg, &ConfigService::changed);
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), {},
                    false, QStringLiteral("cash"), QStringLiteral("never"), false, false,
                    QString(), cats);
    EXPECT_EQ(spy.count(), 0);  // unchanged categories -> no churn

    // A change in the categories alone must notify.
    cfg.applyConfig(true, true, true, QStringLiteral("confirm"), QStringLiteral("Rs"), {},
                    false, QStringLiteral("cash"), QStringLiteral("never"), false, false,
                    QString(), QStringList{QStringLiteral("supplier")});
    EXPECT_EQ(spy.count(), 1);
    EXPECT_EQ(cfg.payoutCategories(), (QStringList{QStringLiteral("supplier")}));
}

// ── Device-local scale settings (contracts v1.32.0) ───────────────────────────
//
// scaleEnabled is the gate the sale screen reads before opening the weigh popup for
// a weighed item. It is DEVICE-LOCAL — "a scale is wired to this till and switched
// on" — and it replaced a tenant flag that could not answer that question and was
// never on the wire in any version, so it held its OFF default on every build (see
// ConfigService.hpp). What is pinned here is the projection from the one map the
// settings form round-trips, because a read and a write that disagree about a key
// name is a form that silently loses a setting.

namespace {
// The effective scale configuration as PosEngineBridge projects it, in the same key
// set PosEngineBridge::setScaleConfig writes.
QVariantMap scaleMap(bool enabled, const QString& device = QStringLiteral("/dev/ttyUSB0")) {
    return QVariantMap{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("device"), device},
        {QStringLiteral("baudRate"), 9600},
        {QStringLiteral("dataBits"), 8},
        {QStringLiteral("parity"), QStringLiteral("none")},
        {QStringLiteral("stopBits"), 1},
        {QStringLiteral("terminator"), QStringLiteral("\\n\\r")},
        {QStringLiteral("weightPattern"), QStringLiteral("  {weight}\\n\\r")},
        {QStringLiteral("weightUnit"), QStringLiteral("kg")},
        {QStringLiteral("stabilityMode"), QStringLiteral("repeat_count")},
        {QStringLiteral("stabilityRepeatCount"), 5},
    };
}
}  // namespace

TEST(ConfigService, ScaleDefaultsOffBeforeAnyDeviceConfig) {
    ConfigService cfg;
    // Fail closed. A modal waiting on a scale that is not plugged in, on every
    // weighed-looking line, is worse than a cashier typing a quantity.
    EXPECT_FALSE(cfg.scaleEnabled());
    EXPECT_TRUE(cfg.scaleSettings().isEmpty());
    EXPECT_FALSE(cfg.printerEnabled());
}

TEST(ConfigService, ApplyDeviceConfigProjectsScaleAndPrinter) {
    ConfigService cfg;
    cfg.applyDeviceConfig(80, true, 1, QStringLiteral("/dev/usb/lp0"), true, scaleMap(true));

    EXPECT_TRUE(cfg.scaleEnabled());
    EXPECT_TRUE(cfg.printerEnabled());
    // The whole map is kept, not just the flag: the settings form sends back exactly
    // what it was shown, so anything dropped here is a setting the next Save silently
    // resets to this device's default.
    EXPECT_EQ(cfg.scaleSettings().value(QStringLiteral("device")).toString(),
              QStringLiteral("/dev/ttyUSB0"));
    EXPECT_EQ(cfg.scaleSettings().value(QStringLiteral("terminator")).toString(),
              QStringLiteral("\\n\\r"));
    EXPECT_EQ(cfg.scaleSettings().size(), scaleMap(true).size());
}

TEST(ConfigService, ScaleCanBeTurnedOffByADeviceConfig) {
    ConfigService cfg;
    cfg.applyDeviceConfig(80, true, 1, QStringLiteral("/dev/usb/lp0"), true, scaleMap(true));
    ASSERT_TRUE(cfg.scaleEnabled());
    QSignalSpy spy(&cfg, &ConfigService::changed);

    // Switching the scale off on the settings page must reach the sale screen's gate:
    // the same weighed item then adds at quantity 1 instead of opening a popup that
    // will never fill.
    cfg.applyDeviceConfig(80, true, 1, QStringLiteral("/dev/usb/lp0"), true, scaleMap(false));

    EXPECT_FALSE(cfg.scaleEnabled());
    EXPECT_EQ(spy.count(), 1);
}

TEST(ConfigService, ReapplyingTheSameDeviceConfigIsIdempotent) {
    ConfigService cfg;
    cfg.applyDeviceConfig(80, true, 1, QStringLiteral("/dev/usb/lp0"), true, scaleMap(true));
    QSignalSpy spy(&cfg, &ConfigService::changed);

    // The engine re-pushes the whole config on every (re)connect. Re-notifying would
    // re-seed the settings form underneath whoever is editing it.
    cfg.applyDeviceConfig(80, true, 1, QStringLiteral("/dev/usb/lp0"), true, scaleMap(true));

    EXPECT_EQ(spy.count(), 0);
}

TEST(ConfigService, AChangeInsideTheScaleMapAloneNotifies) {
    ConfigService cfg;
    cfg.applyDeviceConfig(80, true, 1, QStringLiteral("/dev/usb/lp0"), true, scaleMap(true));
    QSignalSpy spy(&cfg, &ConfigService::changed);

    // The positive control for idempotence: a comparison that only looked at the
    // enabled flag would pass the test above and then leave the settings form showing
    // the OLD port after a successful save to a new one.
    cfg.applyDeviceConfig(80, true, 1, QStringLiteral("/dev/usb/lp0"), true,
                          scaleMap(true, QStringLiteral("/dev/ttyUSB1")));

    EXPECT_EQ(spy.count(), 1);
    EXPECT_EQ(cfg.scaleSettings().value(QStringLiteral("device")).toString(),
              QStringLiteral("/dev/ttyUSB1"));
}
