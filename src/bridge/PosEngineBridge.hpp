// bridge/PosEngineBridge.hpp — the ONLY component that touches gRPC (spec §4).
//
// One QObject, exposed to QML as a singleton. Owns the localhost gRPC channel to the
// engine and the bidirectional `Session` stream. UI -> engine is a set of thin Q_INVOKABLE
// methods that each build one Command oneof and write it. Engine -> UI is: cart lines via
// CartLineModel (full reset per snapshot), totals via CartSummary Q_PROPERTYs, and discrete
// events via Qt signals. The engine is the single source of truth; the bridge never mutates
// cart state itself — it renders snapshots.
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QMutex>
#include <QVariantList>
#include <QWaitCondition>

#include <atomic>
#include <deque>
#include <memory>

#include <grpcpp/grpcpp.h>
#include "terminal/v1/terminal.grpc.pb.h"

#include "models/CartLineModel.hpp"
#include "models/CartSummary.hpp"
#include "models/TenderListModel.hpp"
#include "models/ReturnLineModel.hpp"
#include "models/HistoryListModel.hpp"
#include "models/BillDetailModel.hpp"
#include "models/HeldCartModel.hpp"
#include "models/OperatorModel.hpp"

namespace blissmont::bridge {

class PosEngineBridge : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(blissmont::models::CartLineModel* cart READ cart CONSTANT)
    Q_PROPERTY(blissmont::models::CartSummary* summary READ summary CONSTANT)
    Q_PROPERTY(blissmont::models::TenderListModel* tenders READ tenders CONSTANT)
    Q_PROPERTY(blissmont::models::ReturnLineModel* returnLines READ returnLines CONSTANT)
    Q_PROPERTY(blissmont::models::HistoryListModel* history READ history CONSTANT)
    Q_PROPERTY(blissmont::models::BillDetailModel* billDetail READ billDetail CONSTANT)
    Q_PROPERTY(blissmont::models::HeldCartModel* heldCarts READ heldCarts CONSTANT)
    Q_PROPERTY(blissmont::models::OperatorModel* operators READ operators CONSTANT)
    // The device's product catalogue for the search panel (client-side ranked lookup via
    // LookupController). A QVariantList of QVariantMap rows {id,name,sku,barcode,price,hsn,gst,
    // category}; refreshed on each ProductList reply. Empty until listProducts() is answered.
    Q_PROPERTY(QVariantList products READ products NOTIFY productsListed)
    Q_PROPERTY(bool connected READ connected NOTIFY connectionChanged)

    // ── Weighing scale: the latest reading relayed by the engine ──────────────
    // Mirrors terminal.v1.ScaleReading (contracts v1.29.0) field for field. One live
    // reading, replaced in place — the engine pushes on CHANGE of the
    // (weight, stable, connected) triple, never per serial frame, so this is state,
    // not an event stream (no model, no history).
    //
    // scaleWeightGrams is a DECIMAL STRING in GRAMS, carrying the scale's own digits
    // shifted into grams by the engine. A string because this value becomes a billed
    // quantity and no float may round it (the house convention: qty_str, unit_price_str
    // …) — and the engine's shift is decimal-point surgery on those digits for the same
    // reason, so a kilogram scale's "0.270" arrives as exactly "270". Grams because that
    // is the only unit the wire has: ScaleReading carries no unit field, the engine
    // resolves the device's unit at the port (scale.weight_unit), and nothing converts
    // downstream. Empty while the scale is disconnected: an unplugged scale and
    // a tared one both read 0 g, and the contract refuses to let that ambiguity through
    // the value.
    //
    // scaleStable is the ENGINE's verdict, resolved from whichever stability mode this
    // device is configured for (a flag in the frame, or N identical frames — a per-vendor
    // fork that belongs with the port). The shell must not re-derive it from a value that
    // stopped moving, and must not let a weighed line be committed while it is false.
    //
    // scaleConnected is the SCALE's port, not the Session stream: it says the engine holds
    // an open port. Distinct from `connected` above — a healthy stream can carry
    // scaleConnected=false all day on a till with no scale.
    //
    // scaleReadingValid is the shell's own bit, not the contract's: has the engine ever
    // said ANYTHING about a scale? False means no ScaleReading has arrived — the engine
    // has no `scale` section enabled, or (see below) it has one and the pan simply has not
    // moved since this shell attached. It is NOT the same as scaleConnected=false, which
    // is a scale the engine is actively telling us about and cannot reach.
    //
    // (Was a known gap: ScaleReading used to be absent from the engine's connect-time
    // hydration set, so a shell attaching to an already-settled scale saw nothing until the
    // weight next changed. The engine now replays its last scale event on connect, alongside
    // Config / Cart / Shift / Sync — Engine.hydrate in rachis-core. The popup's "waiting for
    // the scale" state is now a real wait, not a shell that was never told.)
    //
    // scaleError / scaleRemedy (contracts v1.32.0) are the ENGINE's diagnosis of
    // why there is no usable reading, and the operator action that fixes it —
    // empty while the scale reads normally. They exist because every fault used
    // to arrive here as the same thing (scaleConnected=false, empty weight) while
    // the cause sat in the engine's log, which nobody standing at a counter can
    // read. scaleConnected tells the two kinds apart: false = the port would not
    // OPEN (permission, busy, absent); true = the port is open and the bytes are
    // unusable, i.e. a wrong terminator/pattern/baud — the one fault whose cause
    // is a setting on the screen the operator is looking at.
    //
    // Carried, never derived here: the engine keys its diagnosis on a library
    // ERROR CODE, and a second guess at the view layer would drift from the first.
    Q_PROPERTY(QString scaleWeightGrams READ scaleWeightGrams NOTIFY scaleReadingChanged)
    Q_PROPERTY(bool scaleStable READ scaleStable NOTIFY scaleReadingChanged)
    Q_PROPERTY(bool scaleConnected READ scaleConnected NOTIFY scaleReadingChanged)
    Q_PROPERTY(bool scaleReadingValid READ scaleReadingValid NOTIFY scaleReadingChanged)
    Q_PROPERTY(QString scaleError READ scaleError NOTIFY scaleReadingChanged)
    Q_PROPERTY(QString scaleRemedy READ scaleRemedy NOTIFY scaleReadingChanged)

public:
    explicit PosEngineBridge(QObject* parent = nullptr);
    ~PosEngineBridge() override;

    [[nodiscard]] blissmont::models::CartLineModel* cart() const { return cart_; }
    [[nodiscard]] blissmont::models::CartSummary* summary() const { return summary_; }
    [[nodiscard]] blissmont::models::TenderListModel* tenders() const { return tenders_; }
    [[nodiscard]] blissmont::models::ReturnLineModel* returnLines() const { return returnLines_; }
    [[nodiscard]] blissmont::models::HistoryListModel* history() const { return history_; }
    [[nodiscard]] blissmont::models::BillDetailModel* billDetail() const { return billDetail_; }
    [[nodiscard]] blissmont::models::HeldCartModel* heldCarts() const { return heldCarts_; }
    [[nodiscard]] blissmont::models::OperatorModel* operators() const { return operators_; }
    [[nodiscard]] QVariantList products() const { return products_; }
    [[nodiscard]] bool connected() const { return connected_.load(std::memory_order_relaxed); }
    [[nodiscard]] QString scaleWeightGrams() const { return scaleWeightGrams_; }
    [[nodiscard]] bool scaleStable() const { return scaleStable_; }
    [[nodiscard]] bool scaleConnected() const { return scaleConnected_; }
    [[nodiscard]] bool scaleReadingValid() const { return scaleReadingValid_; }
    [[nodiscard]] QString scaleError() const { return scaleError_; }
    [[nodiscard]] QString scaleRemedy() const { return scaleRemedy_; }

    // ── UI -> engine (one per Command oneof; thin: build + write) ─────────────
    // Open (and KEEP open) the Session stream. An empty target means defaultTarget(), which
    // main.cpp resolves once from --engine / $BLISSMONT_ENGINE_TARGET / localhost:50080
    // (services/EngineTarget.hpp) — the shell is no longer re-aimed by editing a default
    // argument and rebuilding.
    //
    // This is a RESILIENT connect, not a one-shot: the session runs on its own thread and that
    // thread owns the whole lifecycle — dial, wait for the channel, stream, and on any drop
    // re-dial with backoff until disconnectFromEngine() stops it. Before this, an engine
    // restart left the shell reading "Disconnected from engine" until it was relaunched, and
    // even a manual re-call was a no-op because the dead stream object was never released.
    Q_INVOKABLE void connectToEngine(const QString& target = QString());
    // Stop for good: no further reconnect attempts. Called from the destructor and by the
    // guarded shell exit.
    Q_INVOKABLE void disconnectFromEngine();

    // The address used when connectToEngine() is called with no target. Set ONCE from
    // main.cpp before the QML engine loads, so the singleton cannot be instantiated with one
    // target and connected with another.
    static void setDefaultTarget(const QString& target);
    [[nodiscard]] static QString defaultTarget();

    // Delay before reconnect attempt `attempt` (0-based: the delay BEFORE the first retry).
    // Exponential from kReconnectBaseMs, capped at kReconnectMaxMs. A pure function so the
    // schedule is asserted in a unit test instead of being read off a stopwatch: the first
    // retry has to be fast (an engine restart is over in about a second and a till must not
    // sit dark waiting for a ceiling-length backoff), and the ceiling has to be short enough
    // that a cashier who fixes the cable sees the shell come back without counting to sixty.
    [[nodiscard]] static int reconnectDelayMs(int attempt);

    Q_INVOKABLE void scanItem(const QString& barcode);
    Q_INVOKABLE void addLine(const QString& itemId, const QString& qty);
    Q_INVOKABLE void addWeighedLine(const QString& itemId, const QString& weightGrams);
    Q_INVOKABLE void setQty(int lineNo, const QString& qty);
    Q_INVOKABLE void setLineDiscount(int lineNo, const QString& discount);
    // Per-line unit-price override (proto set_price_override, tag 5) — exposed for the
    // expanded-row line action. The engine still gates it on terminal perms.
    Q_INVOKABLE void setPriceOverride(int lineNo, const QString& price);
    Q_INVOKABLE void removeLine(int lineNo);
    Q_INVOKABLE void setOrderDiscount(const QString& discount);
    // Select a customer for the bill (proto select_customer, tag 8); empty id = walk-in.
    Q_INVOKABLE void selectCustomer(const QString& posCustomerId);
    Q_INVOKABLE void addTender(const QString& method, const QString& amount, const QString& reference);
    Q_INVOKABLE void removeTender(int tenderNo);
    Q_INVOKABLE void settle();
    Q_INVOKABLE void voidCart();
    Q_INVOKABLE void addMiscCharge(const QString& description, const QString& amount);
    // Cash drawer movement (UX §12) — type is "cash_in" | "cash_out". Surfaces the
    // existing record_cash_movement command (proto tag 17, already handled engine-side)
    // to the Tasks "Cash In" launcher. No contract change: the proto + engine path exist;
    // this is the missing view-boundary wiring. The engine echoes CashMovementRecorded.
    Q_INVOKABLE void recordCashMovement(const QString& type, const QString& amount,
                                        const QString& reason);
    Q_INVOKABLE void recordPayout(const QString& amount, const QString& category, const QString& note);
    Q_INVOKABLE void startReturn(const QString& receiptNo, bool blind);
    Q_INVOKABLE void setReturnLineQty(int originalLineNo, const QString& qty, bool restock);
    // refundMethod is the cashier's choice ("original" | "cash") under
    // refund_tender_mode="both"; empty for original/cash modes (engine resolves).
    Q_INVOKABLE void commitReturn(const QString& refundMethod = QString());
    // History (UX §10) — all local-first reads. recallRecent / searchByCustomer fill the
    // history model; recallByReceiptNo / reprintBill fill the billDetail model (reprint also
    // marks DUPLICATE engine-side on the printed receipt).
    Q_INVOKABLE void recallRecent(int limit);
    Q_INVOKABLE void recallByReceiptNo(const QString& receiptNo);
    Q_INVOKABLE void searchByCustomer(const QString& query);
    Q_INVOKABLE void reprintBill(const QString& receiptNo,
                                 const QString& authReason = QString(),
                                 const QString& authorizedBy = QString());
    Q_INVOKABLE void runEod();
    Q_INVOKABLE void setDeviceConfig(int paperWidthMm, bool hasAutoPrintOverride, bool autoPrintOverride,
                                     int copies = 0, const QString& printerDevice = QString());
    Q_INVOKABLE void printTestPage();
    // Device-local weighing-scale settings (contracts v1.32.0). A WHOLE-config
    // replace: the settings screen holds the whole form and sends the whole form,
    // and a zero/empty field means "this device's default for it", never "leave
    // the previous value alone" (which would leave no way to restore a default).
    //
    // A QVariantMap rather than eleven positional arguments, deliberately: the
    // screen round-trips exactly the shape ConfigService.scaleSettings gave it,
    // so read and write cannot drift, and an added setting is one key rather
    // than a twelfth argument at four call sites. Keys: enabled, device,
    // baudRate, dataBits, parity, stopBits, terminator, weightPattern,
    // weightUnit, stabilityMode, stabilityRepeatCount. A missing key is sent as
    // its default, which is the same thing the engine would do with it.
    //
    // terminator and weightPattern carry the ESCAPE form ("\\n\\r", two visible
    // characters) in both directions — see terminal.v1.ScaleSettings.
    Q_INVOKABLE void setScaleConfig(const QVariantMap& settings);
    // Ask the engine which ports this box actually has, so neither the scale's
    // serial node nor the printer's device path has to be typed from memory. The
    // engine enumerates (it owns the devices); the reply arrives on
    // devicePortsListed.
    Q_INVOKABLE void listDevicePorts();
    // Begin-Day (UX §12) — open the day's shift with an opening float. The engine emits
    // ShiftStateChanged(open) on success, or CommandRejected(SHIFT_ALREADY_OPEN) if one is
    // already open. cashierUserId identifies the opening cashier (no shell login yet — a
    // device-default is passed for now).
    // shiftMasterId classifies a SCHEDULED-mode session (empty in SINGLE/MULTIPLE). authReason +
    // authorizedBy carry a supervisor attestation on a RE-ISSUE after AuthRequired(open_session_policy):
    // the shell verifies the supervisor device-side (attestation-only for now — no device credential
    // store yet), and the engine trusts the same-device SupervisorAuth and skips the policy gate. Both
    // empty on the first (ungated) attempt.
    // operatorPin (Slice B): the cashier's Begin-Day PIN. The engine bcrypt-verifies it against
    // the locally-synced operator cache (offline) and rejects a wrong/unknown/disabled operator
    // with commandRejected BEFORE opening — so cashierUserId (a real users.id from the picker)
    // only reaches the backend's opened_by after a real operator authenticated. Empty when the
    // device has no synced operators yet (the engine then accepts the id as-is).
    Q_INVOKABLE void openShift(const QString& cashierUserId, const QString& openingCashStr,
                               const QString& shiftMasterId = QString(),
                               const QString& authReason = QString(),
                               const QString& authorizedBy = QString(),
                               const QString& operatorPin = QString());
    // Shift close (UX §12, blind denomination count). denominations is a list of {unit, count}
    // maps (rupee note/coin value → count keyed). The engine sums them (Σ unit×count) as the
    // counted cash, reconciles it against EXPECTED cash (opening + cash sales + cash-in −
    // cash-out − payouts − refunds — the same figure the Z-report prints), computes variance =
    // counted − expected, and replies with ShiftClosed (figures revealed only AFTER commit), or
    // AuthRequired(close_shift_variance) when the variance exceeds tolerance and the config
    // demands sign-off. closingCashStr carries the same total for a single-total count mode.
    // authReason + authorizedBy carry a supervisor attestation on a RE-ISSUE after
    // AuthRequired(close_shift_variance) — same mechanism as openShift's SupervisorAuth. Both empty on
    // the first (ungated) close; the engine holds an over-tolerance variance until they're supplied.
    Q_INVOKABLE void closeShift(const QVariantList& denominations, const QString& closingCashStr,
                                const QString& authReason = QString(),
                                const QString& authorizedBy = QString());
    // Suspend/resume (UX §10) — drafts are terminal-local. holdCart parks the current cart
    // (the engine echoes the minted id via cartHeld); resumeCart restores one by id (the
    // engine re-emits CartUpdated with status="held"); listHeldCarts fills the held-cart model.
    Q_INVOKABLE void holdCart(const QString& label);
    Q_INVOKABLE void resumeCart(const QString& heldCartId);
    Q_INVOKABLE void listHeldCarts();
    // Operator login (Slice B) — fills the operators model with the device's enabled cashiers
    // (engine replies OperatorsList → operatorsListed). Reads the local operator cache; works
    // fully offline. The shell requests this when the Begin-Day screen opens.
    Q_INVOKABLE void listOperators();
    // Catalog search — fills the products list with the device's catalogue (engine replies
    // ProductList → productsListed). Reads the local product cache; works fully offline. The
    // shell requests this when the product-search panel opens.
    Q_INVOKABLE void listProducts();

    // ── Engine -> UI (not a Command; the stream's inbound half) ───────────────
    // Fold one scale reading into the scale properties and notify. Called from
    // applyEvent's ScaleReading arm, so it runs on the UI thread like every other
    // event fold; it notifies only when a field actually changed, because a scale
    // repeats the same reading many times a second while the pan is still.
    //
    // Public but deliberately NOT Q_INVOKABLE: the headless unit test drives the
    // same path the stream drives, while QML can only READ the properties. A
    // billed weight must come from the scale, and QML must have no way to forge
    // one — the one thing this type must never let the view do.
    void applyScaleReading(const QString& weightGrams, bool stable, bool scaleConnected,
                           const QString& error = QString(), const QString& remedy = QString());

signals:
    void connectionChanged();
    // A reconnect is pending: `attempt` is 1-based (the first retry is 1) and `delayMs` is
    // how long until it fires. Surfaced so the status line can say "Reconnecting…" rather
    // than the bare "Disconnected" that used to be the shell's last word on the subject.
    void reconnectPending(int attempt, int delayMs);
    // The scale reading changed — weight, stability, or whether there is a scale at
    // all. One notify for all four properties: they arrive together in a single
    // ScaleReading and are never meaningful apart (a weight without its stable bit
    // is not a billable figure), exactly as ConfigService's one `changed()` covers
    // its whole snapshot.
    void scaleReadingChanged();
    // received/change carry the settle-time tender (contracts v1.6.0) so the post-settle
    // confirmation binds to immutable values, not the live cart summary the engine resets.
    void orderSettled(const QString& receiptNo, bool provisional, const QString& total,
                      const QString& received, const QString& change);
    void itemNotFound(const QString& barcode);
    void commandRejected(const QString& code, const QString& message);
    void shiftStateChanged(const QString& shiftId, const QString& status, const QString& cashierName);
    // Blind-count reveal after a successful CloseShift: the opening float, the counted cash, the
    // variance (counted − expected; negative = short, positive = over), and — additive in
    // terminal v1.9.0 — the full drawer reconciliation the variance is measured against:
    // expected cash and the components (cash sales, cash-in/out, payouts, refunds) that make it up.
    void shiftClosed(const QString& openingFloat, const QString& countedCash, const QString& variance,
                     const QString& expectedCash, const QString& cashSales, const QString& cashIn,
                     const QString& cashOut, const QString& payouts, const QString& refunds);
    // Sync status, plus config freshness (contracts v1.18.0). configStale is the
    // ENGINE's verdict, not a raw age: it fires at 5 minutes when the engine is
    // ONLINE and its config pull is failing (a server-side defect), and only after
    // 24 hours when the terminal is simply offline (the designed-for case). Keeping
    // the threshold policy in the engine means the shell cannot disagree with it.
    void syncStatusChanged(bool online, int pending, bool configStale, const QString& configVerifiedAt, bool authFailed, qint64 oldestPendingAgeSecs);
    // Device config relayed by the engine over the Session stream (contracts
    // v1.1.0; payment methods added in v1.2.0). Emitted on connect, on reconnect,
    // and on every config change, with the device-domain fields the UI gates on.
    // Carries plain Qt types so services stay free of any gRPC/proto dependency
    // (the bridge owns that translation). paymentMethods is a QVariantList of
    // QVariantMap rows {method, displayName, hotkey, sortOrder, enabled,
    // referenceMode} — the device-surface fields only; tender secrets never cross.
    // The returns policy axes (allowBlindReturn … allowPartialReturn) ride the same
    // ConfigUpdated relay as the tender block — device-domain scalars the panel gates
    // copy/affordances on (the engine still enforces every one). Added in the returns
    // shell build; ConfigService projects them to QML.
    void configUpdated(bool allowReturns, bool payoutEnabled, bool allowDiscounts,
                       const QString& tenderCompleteMode, const QString& currencySymbol,
                       const QVariantList& paymentMethods,
                       bool allowBlindReturn, const QString& refundTenderMode,
                       const QString& returnRequiresAuth, bool restockDefault,
                       bool allowPartialReturn, const QString& heldCartExpiry,
                       const QStringList& payoutCategories,
                       // Store + register identity for the top bar (contracts v1.6.0:
                       // store_name already on the wire; register_name device-local).
                       const QString& storeName, const QString& registerName,
                       // Shift management (contracts v1.10.0): the mode drives which Begin-Register
                       // screen the shell shows; the four require_auth_* bools are the uniform
                       // supervisor-auth policy the engine gates SCHEDULED opens on; shiftMasters is
                       // the company's shift definitions (QVariantList of QVariantMap
                       // {id, code, name, startTime, endTime, sequence, isActive}), non-empty only in
                       // SCHEDULED mode. ConfigService projects them to QML.
                       const QString& shiftManagementMode,
                       bool requireAuthBeforeStart, bool requireAuthAfterEnd,
                       bool requireAuthDifferentShift, bool requireAuthReopenCompleted,
                       const QVariantList& shiftMasters,
                       // Reprint gate (v1.26.0): "always" | "never". Server policy —
                       // an owner control against reprint malpractice, deliberately
                       // NOT device-local, so the clerk it restricts cannot switch it.
                       const QString& reprintRequiresAuth,
                       // Config freshness + layout scope (v1.27.0).
                       // fetchedAt: RFC3339 timestamp of when the server last refreshed
                       //   the config (field 48). Empty until the first sync completes.
                       // layoutScope: which scope resolved the active receipt layout row:
                       //   "terminal" | "store" | "company" | "" (built-in default).
                       const QString& fetchedAt,
                       const QString& layoutScope);
    // Device-local printer settings, carried on the same ConfigUpdated event but
    // emitted separately: every value on configUpdated above originates on the
    // SERVER and travels server → engine → shell. These two originate on the
    // DEVICE — the engine's own SQLite settings, merged onto the message because
    // one was already going this way. A separate signal keeps that distinction
    // legible rather than hiding two device values among two dozen server ones.
    // copies and printerDevice added in v1.27.0.
    // printerEnabled and scale added in v1.32.0. printerEnabled is whether the
    // engine holds a real print transport at all (false = the logging stub a box
    // with no printer gets), so the screen reads as unavailable instead of
    // offering controls that cannot apply. scale is the EFFECTIVE weighing-scale
    // configuration as a QVariantMap with setScaleConfig's keys — the same shape
    // in both directions, so the form round-trips what it was shown.
    void deviceConfigUpdated(int paperWidthMm, bool autoPrintReceipt,
                             int copies, const QString& printerDevice,
                             bool printerEnabled, const QVariantMap& scale);
    // Reply to listDevicePorts (contracts v1.32.0). serialPorts is a QVariantList
    // of QVariantMap rows {device, description}; printerDevices is a plain path
    // list. `error` is what separates "this box has no serial ports" from "I
    // could not look" — two empty lists would otherwise mean both, and a screen
    // that cannot tell them apart offers to repair a healthy till or reports
    // nothing wrong with a broken one.
    void devicePortsListed(const QVariantList& serialPorts, const QStringList& printerDevices,
                           const QString& error);
    void authRequired(const QString& action, const QString& reason);
    // A payout was recorded (UX §12): the engine echoes the provisional/local payout id,
    // amount and category after RecordPayout. The shell surfaces this as the payout
    // confirmation — display only; the engine + server own the GL posting. The amount is
    // exactly what the engine accepted (never re-keyed here).
    void payoutRecorded(const QString& payoutId, const QString& amount, const QString& category);
    // A cash drawer movement was recorded (UX §12): the engine echoes the provisional/local
    // movement id, type ("cash_in"|"cash_out") and amount after RecordCashMovement. Display
    // only — the engine + server own the GL posting. Mirrors payoutRecorded.
    void cashMovementRecorded(const QString& movementId, const QString& type,
                              const QString& amount);
    // EOD day-close outcome (UX §12). eodResult carries the batch id (provisional until sync);
    // eodBlocked carries the still-open shift ids that prevented the close. Surfaced by the
    // Tasks "Z Report" launcher as a confirmation / blocking notice (display only — the engine
    // owns the close). The proto + engine paths (RunEod / EodResult / EodBlocked) already exist.
    void eodResult(const QString& batchId, bool provisional);
    void eodBlocked(const QStringList& openShiftIds);
    // The original bill's returnable lines have landed in returnLines (full snapshot).
    // Carries the original receipt for the panel title; the line payload is the model.
    void returnContextLoaded(const QString& originalReceiptNo);
    // Provisional credit note issued on CommitReturn (canonical refund follows on sync
    // via refundSettled). credit_note_no / tax_reversed are provisional until then.
    void returnCommitted(const QString& creditNoteNo, bool provisional,
                         const QString& total, const QString& taxReversed);
    // Canonical reconcile of a refund/credit note on sync (slice-2 event). Shares no
    // key with returnCommitted — see the two-event lifecycle in the build brief; the
    // shell uses it for display status only, never to gate print/navigation.
    void refundSettled(const QString& refundNo, bool provisional, const QString& total);
    // A fresh recent/search result set has landed in the history model (full snapshot). The
    // row payload is the model; this is the "results changed" notify.
    void historyResults();
    // A recalled / reprinted bill's detail has landed in the billDetail model (full snapshot).
    // Carries the receipt for the panel title; fires for BOTH recallByReceiptNo (view) and
    // reprintBill (the engine re-emits BillDetail after printing) — the event carries no
    // duplicate flag, so the two are distinguished by the caller's intent, not the payload.
    // Named *Loaded to avoid clashing with the billDetail() property getter.
    void billDetailLoaded(const QString& receiptNo);
    // A cart was suspended (UX §10): the engine echoes the minted held-cart id (it was
    // previously discarded). The shell surfaces this as the hold confirmation.
    void cartHeld(const QString& heldCartId, const QString& label);
    // A fresh active-holds set has landed in the heldCarts model (full snapshot). The row
    // payload IS the model — this is the "holds changed" notify (mirrors historyResults).
    void heldCartsListed();
    // A fresh operator set has landed in the operators model (full snapshot). The row payload
    // IS the model — this is the "operators changed" notify for the Begin-Day picker.
    void operatorsListed();
    // A fresh product catalogue has landed in the products list (full snapshot). The search
    // panel re-feeds its LookupController from products on this notify.
    void productsListed();

private:
    using Command = blissmont::terminal::v1::Command;
    using Event = blissmont::terminal::v1::Event;
    using Stream = grpc::ClientReaderWriter<Command, Event>;

    void writeCommand(Command cmd);          // thread-safe writer (1 writer)
    // The whole session lifecycle on one worker thread: dial -> wait for channel -> stream ->
    // read until it drops -> back off -> dial again. It lives on the worker because every step
    // of it blocks (WaitForConnected, Read, the backoff sleep) and none of that may run on the
    // thread painting the till.
    void sessionLoop();
    void applyEvent(const Event& evt);       // UI thread (marshaled via QueuedConnection)
    void setConnected(bool value);
    // Interruptible backoff between dial attempts. Returns false when disconnectFromEngine()
    // asked the loop to stop while it was waiting — so quitting is immediate even mid-backoff.
    bool waitBeforeRetry(int attempt);

    blissmont::models::CartLineModel* cart_;
    blissmont::models::CartSummary* summary_;
    blissmont::models::TenderListModel* tenders_;
    blissmont::models::ReturnLineModel* returnLines_;
    blissmont::models::HistoryListModel* history_;
    blissmont::models::BillDetailModel* billDetail_;
    blissmont::models::HeldCartModel* heldCarts_;
    blissmont::models::OperatorModel* operators_;
    QVariantList products_;

    // Scale reading. PLAIN members, not atomics: applyEvent (and so
    // applyScaleReading) is already marshaled onto the UI thread by readLoop, so
    // these are written and read on one thread only. `connected_` below is atomic
    // because setConnected is called from the READER thread as well — the
    // difference is the reason, not an inconsistency.
    QString scaleWeightGrams_;
    bool scaleStable_{false};
    bool scaleConnected_{false};
    bool scaleReadingValid_{false};
    QString scaleError_;
    QString scaleRemedy_;

    // The address this session dials, fixed for the life of the connection (every reconnect
    // goes to the same place). Written by connectToEngine before the session thread starts and
    // read only by that thread, so it needs no lock.
    QString target_;

    std::shared_ptr<grpc::Channel> channel_;
    std::unique_ptr<blissmont::terminal::v1::TerminalEngine::Stub> stub_;
    std::unique_ptr<grpc::ClientContext> ctx_;
    std::unique_ptr<Stream> stream_;

    // The session thread (dial + read + backoff). Named readerThread_ no longer: it owns the
    // connection, not just the inbound half.
    std::unique_ptr<QThread> sessionThread_;
    QMutex writeMutex_;
    // Backoff wait. Separate from writeMutex_ on purpose: a write must never block because a
    // reconnect is sleeping, and the sleep must be interruptible without taking the lock the
    // writer holds.
    QMutex retryMutex_;
    QWaitCondition retryWake_;
    // Commands issued before the Session stream exists (e.g. a panel requesting the
    // catalog in Component.onCompleted, which runs before Main.qml's connectToEngine)
    // are queued here and flushed on connect instead of being silently dropped.
    // Bounded — the oldest is dropped past the cap so a stream that never comes up
    // can't grow this without limit. Guarded by writeMutex_.
    static constexpr int kMaxPendingWrites = 64;
    std::deque<Command> pendingWrites_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> stopping_{false};

    // Reconnect schedule. 400 ms first, doubling to a 10 s ceiling: fast enough that a
    // restarted engine is picked up before the cashier reaches for the mouse, slow enough that
    // a box with no engine at all is not dialling in a tight loop all day.
    static constexpr int kReconnectBaseMs = 400;
    static constexpr int kReconnectMaxMs = 10000;
    // How long one dial may wait for the channel before it counts as a failed attempt. Shorter
    // than the ceiling so a dead target still produces a visible, countable retry cadence.
    static constexpr int kConnectTimeoutMs = 2000;
};

}  // namespace blissmont::bridge
