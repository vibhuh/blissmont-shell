// services/ConfigService.hpp — resolved terminal config flags for VMs/QML (spec §5).
//
// Holds the server-resolved operating snapshot (which panels/actions are enabled, tender
// behaviour, return policy, …) so the UI can gate features without re-deriving the hierarchy.
//
// ── INTEGRATION GAP CLOSED (contracts v1.1.0) ─────────────────────────────────────────
// This was a validated UI gap (spec §3): the config snapshot (TerminalConfigSnapshot) lived
// only in blissmont.pos.v1 (the terminal<->SERVER contract), not in blissmont.terminal.v1 (the
// UI<->ENGINE contract the shell consumes), so the shell had no path to those flags.
//
// Closed exactly as anticipated — a CONTRACT change, not a patch here: contracts v1.1.0 adds a
// device-domain terminal.v1.TerminalConfig carried by a new ConfigUpdated arm of the existing
// Session Event oneof. The engine maps the server snapshot into that device-domain message and
// pushes it on connect, reconnect, and config change. ConfigService now HYDRATES from that event
// (applyConfig, wired to PosEngineBridge::configUpdated in QML), exactly like ConnectionService
// hydrates from SyncStatusChanged. The defaults below remain only as the pre-hydration fallback
// (before the first ConfigUpdated lands), so the skeleton still runs disconnected.
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace blissmont::services {

class ConfigService : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    Q_PROPERTY(bool allowReturns READ allowReturns NOTIFY changed)
    Q_PROPERTY(bool payoutEnabled READ payoutEnabled NOTIFY changed)
    Q_PROPERTY(bool allowDiscounts READ allowDiscounts NOTIFY changed)
    Q_PROPERTY(QString tenderCompleteMode READ tenderCompleteMode NOTIFY changed)
    Q_PROPERTY(QString currencySymbol READ currencySymbol NOTIFY changed)
    // Top-bar identity (contracts v1.6.0): store name + this terminal's register label.
    Q_PROPERTY(QString storeName READ storeName NOTIFY changed)
    Q_PROPERTY(QString registerName READ registerName NOTIFY changed)
    // Enabled tenders for the tender panel, sorted by sortOrder. Each entry is a
    // QVariantMap {method, displayName, hotkey, sortOrder, enabled, referenceMode}
    // (contracts v1.2.0). Disabled methods are dropped here — only tenderable
    // methods reach the UI.
    Q_PROPERTY(QVariantList enabledPaymentMethods READ enabledPaymentMethods NOTIFY changed)
    // Payout category KEYS for the payout panel's pick-list (contracts terminal.v1
    // TerminalConfig.payout_categories). Only the keys ride the device snapshot — the
    // category→GL-account mapping (pos.v1.PayoutCategory.gl_account) stays server-side.
    // A payout REQUIRES one of these, so the panel selects from this list.
    Q_PROPERTY(QStringList payoutCategories READ payoutCategories NOTIFY changed)
    // ── Returns policy (UX §9) — display/gate hints; the engine enforces each one ──
    Q_PROPERTY(bool allowBlindReturn READ allowBlindReturn NOTIFY changed)
    Q_PROPERTY(QString refundTenderMode READ refundTenderMode NOTIFY changed)     // original|cash|both
    Q_PROPERTY(QString returnRequiresAuth READ returnRequiresAuth NOTIFY changed) // always|config|never
    Q_PROPERTY(QString reprintRequiresAuth READ reprintRequiresAuth NOTIFY changed) // always|never
    Q_PROPERTY(bool restockDefault READ restockDefault NOTIFY changed)
    Q_PROPERTY(bool allowPartialReturn READ allowPartialReturn NOTIFY changed)
    // ── Suspend/resume (UX §10) — display/UX only; the engine enforces expiry ──
    // Duration string (e.g. "24h"); empty means the engine's end-of-day default.
    Q_PROPERTY(QString heldCartExpiry READ heldCartExpiry NOTIFY changed)
    // ── Appearance (SHELL_KEYBOARD_LOOKUP brief, Part 2) — the configurable default theme.
    // "light" | "dark"; Theme.qml binds its initial mode to this. A live toggle in the UI
    // detaches from this, so a manual switch is not overridden by a config rehydrate.
    Q_PROPERTY(QString themeMode READ themeMode NOTIFY changed)
    // Device-local printer settings (contracts v1.24.0). Unlike every other
    // property here these originate on the DEVICE, not the server snapshot —
    // they arrive on their own signal for that reason. autoPrintReceipt is the
    // EFFECTIVE value: the device override where one is set, otherwise the
    // server's. The settings screen shows what will happen, not which layer
    // decided it.
    Q_PROPERTY(int paperWidthMm READ paperWidthMm NOTIFY changed)
    Q_PROPERTY(bool autoPrintReceipt READ autoPrintReceipt NOTIFY changed)
    // Device-local printer extras (contracts v1.27.0): copies (1 or 2; 0 = engine
    // default 1) and printerDevice (OS path e.g. "/dev/usb/lp0"; empty = engine
    // default). Both are READ-ONLY from QML — they are configured in the engine
    // (boot config + SetDeviceConfig) and forwarded here for display only.
    Q_PROPERTY(int copies READ copies NOTIFY changed)
    Q_PROPERTY(QString printerDevice READ printerDevice NOTIFY changed)
    // Server-side config freshness + receipt layout scope (contracts v1.27.0).
    // fetchedAt: RFC3339 timestamp of the last server sync; empty before first connect.
    // layoutScope: "terminal"|"store"|"company"|"" (built-in default, no custom row).
    // Both arrive on configUpdated (the server arm), not deviceConfigUpdated.
    Q_PROPERTY(QString fetchedAt READ fetchedAt NOTIFY changed)
    Q_PROPERTY(QString layoutScope READ layoutScope NOTIFY changed)
    // ── Shift management (contracts v1.10.0) ──────────────────────────────────────────────
    // shiftManagementMode ("single"|"multiple"|"scheduled") selects which Begin-Register screen
    // the shell shows and whether the Tasks menu carries Begin/Close-Shift items. The four
    // require_auth_* bools are the uniform SCHEDULED-open supervisor-auth policy (the engine
    // enforces them; the shell just re-issues with SupervisorAuth when AuthRequired fires).
    // shiftMasters is the company's shift definitions (QVariantMap rows
    // {id, code, name, startTime, endTime, sequence, isActive}), non-empty only in SCHEDULED mode.
    Q_PROPERTY(QString shiftManagementMode READ shiftManagementMode NOTIFY changed)
    Q_PROPERTY(bool requireAuthBeforeStart READ requireAuthBeforeStart NOTIFY changed)
    Q_PROPERTY(bool requireAuthAfterEnd READ requireAuthAfterEnd NOTIFY changed)
    Q_PROPERTY(bool requireAuthDifferentShift READ requireAuthDifferentShift NOTIFY changed)
    Q_PROPERTY(bool requireAuthReopenCompleted READ requireAuthReopenCompleted NOTIFY changed)
    Q_PROPERTY(QVariantList shiftMasters READ shiftMasters NOTIFY changed)
    // ── Weighing scale — DEVICE-LOCAL (contracts v1.32.0) ────────────────────────────
    // scaleEnabled gates the weighed-item prompt on the sale screen, together with the
    // item's own UOM. It is the engine's own `scale.enabled` — whether a scale is wired
    // to THIS box and switched on — relayed on the device arm (deviceConfigUpdated), not
    // the server arm.
    //
    // It REPLACES a `weighingScaleEnabled` tenant flag that this file used to describe at
    // length as "the missing half", waiting on a TerminalConfig field at tag 67. That
    // analysis was wrong in a way worth recording, because the wrong half nearly got
    // built: the question the gate has to answer is "can this till weigh?", and a tenant
    // flag cannot answer it. A tenant that sells by weight still has back-office tills
    // with no scale; a tenant flag would open a modal on every one of them. Meanwhile the
    // flag was never on the wire in any version, so it held its OFF default on every
    // build and the popup could not trigger at all — the walkthrough was unblocked by
    // editing the default to `true` in a local working copy, which is exactly the shape
    // of a control that was never really there.
    //
    // Device-local also makes the gate self-evidently correct: the scale is enabled in
    // the very screen that configures the port it is on, and the live reading beside that
    // switch proves it works. Permission to sell by weight, if it is ever a tenant
    // concern, is a catalogue/pricing question and not this flag.
    Q_PROPERTY(bool scaleEnabled READ scaleEnabled NOTIFY changed)
    // The EFFECTIVE scale configuration the engine's reader is running on, as a
    // QVariantMap with PosEngineBridge::setScaleConfig's keys. One shape for the read and
    // the write, so the settings form sends back exactly what it was shown; see that
    // method. Empty until the first device-config event lands.
    Q_PROPERTY(QVariantMap scaleSettings READ scaleSettings NOTIFY changed)
    // Whether the engine holds a REAL print transport, or the logging stub a box with no
    // printer configured gets (contracts v1.32.0). The settings screen reads this to show
    // its printer section as unavailable rather than offering a paper width and a device
    // picker that cannot apply — the same honesty the read-only company-config note below
    // has always had, applied to controls instead of prose.
    Q_PROPERTY(bool printerEnabled READ printerEnabled NOTIFY changed)

public:
    explicit ConfigService(QObject* parent = nullptr);

    [[nodiscard]] bool loaded() const { return loaded_; }
    [[nodiscard]] bool allowReturns() const { return allowReturns_; }
    [[nodiscard]] bool payoutEnabled() const { return payoutEnabled_; }
    [[nodiscard]] bool allowDiscounts() const { return allowDiscounts_; }
    [[nodiscard]] QString tenderCompleteMode() const { return tenderCompleteMode_; }
    [[nodiscard]] QString currencySymbol() const { return currencySymbol_; }
    [[nodiscard]] QString storeName() const { return storeName_; }
    [[nodiscard]] QString registerName() const { return registerName_; }
    [[nodiscard]] QVariantList enabledPaymentMethods() const { return enabledPaymentMethods_; }
    [[nodiscard]] QStringList payoutCategories() const { return payoutCategories_; }
    [[nodiscard]] bool allowBlindReturn() const { return allowBlindReturn_; }
    [[nodiscard]] QString refundTenderMode() const { return refundTenderMode_; }
    [[nodiscard]] QString returnRequiresAuth() const { return returnRequiresAuth_; }
    [[nodiscard]] QString reprintRequiresAuth() const { return reprintRequiresAuth_; }
    [[nodiscard]] bool restockDefault() const { return restockDefault_; }
    [[nodiscard]] bool allowPartialReturn() const { return allowPartialReturn_; }
    [[nodiscard]] QString heldCartExpiry() const { return heldCartExpiry_; }
    [[nodiscard]] QString themeMode() const { return themeMode_; }
    [[nodiscard]] int paperWidthMm() const { return paperWidthMm_; }
    [[nodiscard]] bool autoPrintReceipt() const { return autoPrintReceipt_; }
    [[nodiscard]] int copies() const { return copies_; }
    [[nodiscard]] QString printerDevice() const { return printerDevice_; }
    [[nodiscard]] QString fetchedAt() const { return fetchedAt_; }
    [[nodiscard]] QString layoutScope() const { return layoutScope_; }
    [[nodiscard]] QString shiftManagementMode() const { return shiftManagementMode_; }
    [[nodiscard]] bool requireAuthBeforeStart() const { return requireAuthBeforeStart_; }
    [[nodiscard]] bool requireAuthAfterEnd() const { return requireAuthAfterEnd_; }
    [[nodiscard]] bool requireAuthDifferentShift() const { return requireAuthDifferentShift_; }
    [[nodiscard]] bool requireAuthReopenCompleted() const { return requireAuthReopenCompleted_; }
    [[nodiscard]] QVariantList shiftMasters() const { return shiftMasters_; }
    [[nodiscard]] bool scaleEnabled() const { return scaleEnabled_; }
    [[nodiscard]] QVariantMap scaleSettings() const { return scaleSettings_; }
    [[nodiscard]] bool printerEnabled() const { return printerEnabled_; }

public slots:
    // Device-local printer settings, from the bridge's deviceConfigUpdated signal.
    // A slot, not a plain method — QML can only call slots and Q_INVOKABLEs.
    // copies and printerDevice added in v1.27.0.
    // printerEnabled and scale added in v1.32.0 — see those properties.
    void applyDeviceConfig(int paperWidthMm, bool autoPrintReceipt,
                           int copies = 0, const QString& printerDevice = QString(),
                           bool printerEnabled = false,
                           const QVariantMap& scale = QVariantMap());
    // Hydrate from an engine ConfigUpdated event (relayed by PosEngineBridge, wired
    // in QML). Idempotent: re-applying the same values is a no-op; this is what makes
    // reconnect rehydration cheap (the engine re-pushes config on every (re)connect).
    // paymentMethods is the full device-domain list; this filters to enabled and
    // sorts by sortOrder before exposing it.
    // fetchedAt and layoutScope added in v1.27.0.
    void applyConfig(bool allowReturns, bool payoutEnabled, bool allowDiscounts,
                     const QString& tenderCompleteMode, const QString& currencySymbol,
                     const QVariantList& paymentMethods,
                     bool allowBlindReturn = false,
                     const QString& refundTenderMode = QStringLiteral("cash"),
                     const QString& returnRequiresAuth = QStringLiteral("never"),
                     bool restockDefault = false, bool allowPartialReturn = false,
                     const QString& heldCartExpiry = QString(),
                     const QStringList& payoutCategories = QStringList(),
                     const QString& storeName = QString(),
                     const QString& registerName = QString(),
                     const QString& shiftManagementMode = QStringLiteral("multiple"),
                     bool requireAuthBeforeStart = false, bool requireAuthAfterEnd = false,
                     bool requireAuthDifferentShift = false,
                     bool requireAuthReopenCompleted = false,
                     const QVariantList& shiftMasters = QVariantList(),
                     const QString& reprintRequiresAuth = QStringLiteral("never"),
                     const QString& fetchedAt = QString(),
                     const QString& layoutScope = QString());

    // Appearance default (SHELL_KEYBOARD_LOOKUP brief, Part 2). Kept OFF the wired
    // ConfigUpdated arm (applyConfig stays arity-matched to the bridge signal — no contract
    // change). Theme.qml binds its initial mode to themeMode; this slot lets a future
    // appearance setting / settings UI change the configured default. Idempotent.
    void setThemeMode(const QString& mode);

signals:
    void changed();

private:
    // Safe defaults until the config-relay contract gap (above) is closed.
    bool loaded_ = false;
    bool allowReturns_ = true;
    bool payoutEnabled_ = true;
    bool allowDiscounts_ = true;
    QString tenderCompleteMode_ = QStringLiteral("confirm");
    QString currencySymbol_ = QStringLiteral("₹");  // ₹
    QString storeName_;                             // top-bar store identity
    QString registerName_;                          // top-bar register/counter label
    QVariantList enabledPaymentMethods_;            // enabled-only, sorted by sortOrder
    QStringList payoutCategories_;                  // payout category keys (display = key)
    bool allowBlindReturn_ = false;
    QString refundTenderMode_ = QStringLiteral("cash");
    QString returnRequiresAuth_ = QStringLiteral("never");
    QString reprintRequiresAuth_ = QStringLiteral("never");
    bool restockDefault_ = false;
    bool allowPartialReturn_ = false;
    QString heldCartExpiry_;  // duration string e.g. "24h"; empty → engine end-of-day default
    QString themeMode_ = QStringLiteral("light");  // configurable default appearance; POS = light
    int  paperWidthMm_     = 0;      // 0 = renderer default until the engine reports
    bool autoPrintReceipt_ = false;
    int  copies_           = 0;      // 0 = engine default (1); valid device values are 1 or 2
    QString printerDevice_;          // OS path e.g. "/dev/usb/lp0"; empty = engine default
    QString fetchedAt_;              // RFC3339 of last server sync; empty pre-connect
    QString layoutScope_;            // "terminal"|"store"|"company"|"" (built-in default)
    // Shift management — default "multiple" matches the engine's COALESCE default (today's
    // unrestricted behaviour), so a pre-hydration shell shows the Multiple screen, not a blank one.
    QString shiftManagementMode_ = QStringLiteral("multiple");
    bool requireAuthBeforeStart_ = false;
    bool requireAuthAfterEnd_ = false;
    bool requireAuthDifferentShift_ = false;
    bool requireAuthReopenCompleted_ = false;
    QVariantList shiftMasters_;  // company shift definitions; non-empty only in SCHEDULED mode
    // Weighing scale — OFF until the engine says this till has one and it is on. Fail-closed:
    // the cost of a missing prompt is a cashier typing a quantity; the cost of a wrong one is
    // a modal dialog waiting on a scale that is not plugged in, on every weighed-looking line.
    bool scaleEnabled_ = false;
    QVariantMap scaleSettings_;  // effective scale config; empty pre-hydration
    // Printer transport — assumed ABSENT until the engine says otherwise, for the same
    // fail-closed reason: a settings screen that offers printer controls before it knows
    // there is a printer is offering controls that may do nothing.
    bool printerEnabled_ = false;
};

}  // namespace blissmont::services
