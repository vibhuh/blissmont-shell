// bridge/PosEngineBridge.cpp — see PosEngineBridge.hpp.
#include "bridge/PosEngineBridge.hpp"

#include "core/Uom.hpp"
#include "services/EngineTarget.hpp"

#include <QDebug>
#include <QMetaObject>
#include <QVariantMap>

#include <algorithm>
#include <chrono>
#include <utility>

namespace blissmont::bridge {
namespace {

// The effective weighing-scale configuration, projected into the SAME key set
// PosEngineBridge::setScaleConfig reads (contracts v1.32.0).
//
// One shape for both directions is the whole design: the settings form is handed
// this map, edits keys in it, and sends it straight back — so a read and a write
// of the same setting cannot disagree about its name, its type or its units, and
// a new scale setting is one key added in two adjacent places rather than a
// field added to one of them.
QVariantMap scaleSettingsToMap(const blissmont::terminal::v1::ScaleSettings& s) {
    QVariantMap m;
    m[QStringLiteral("enabled")] = s.enabled();
    m[QStringLiteral("device")] = QString::fromStdString(s.device());
    m[QStringLiteral("baudRate")] = s.baud_rate();
    m[QStringLiteral("dataBits")] = s.data_bits();
    m[QStringLiteral("parity")] = QString::fromStdString(s.parity());
    m[QStringLiteral("stopBits")] = s.stop_bits();
    m[QStringLiteral("terminator")] = QString::fromStdString(s.terminator());
    m[QStringLiteral("weightPattern")] = QString::fromStdString(s.weight_pattern());
    m[QStringLiteral("weightUnit")] = QString::fromStdString(s.weight_unit());
    m[QStringLiteral("stabilityMode")] = QString::fromStdString(s.stability_mode());
    m[QStringLiteral("stabilityRepeatCount")] = s.stability_repeat_count();
    return m;
}

}  // namespace

PosEngineBridge::PosEngineBridge(QObject* parent)
    : QObject(parent),
      cart_(new blissmont::models::CartLineModel(this)),
      summary_(new blissmont::models::CartSummary(this)),
      tenders_(new blissmont::models::TenderListModel(this)),
      returnLines_(new blissmont::models::ReturnLineModel(this)),
      history_(new blissmont::models::HistoryListModel(this)),
      billDetail_(new blissmont::models::BillDetailModel(this)),
      heldCarts_(new blissmont::models::HeldCartModel(this)),
      operators_(new blissmont::models::OperatorModel(this)) {}

PosEngineBridge::~PosEngineBridge() { disconnectFromEngine(); }

void PosEngineBridge::setConnected(bool value) {
    if (connected_.exchange(value, std::memory_order_relaxed) != value) {
        // Hop to the UI thread for the notify (we may be on the reader thread).
        QMetaObject::invokeMethod(this, [this, value] {
            // A scale reading outlives the stream that produced it by nothing: once
            // the Session drops, the pan can be emptied, reloaded or the scale
            // unplugged and no event will say so. Invalidate it here so the popup
            // falls back to "waiting for scale" instead of offering a stale weight
            // the cashier could still confirm onto a bill.
            if (!value && scaleReadingValid_) {
                scaleReadingValid_ = false;
                emit scaleReadingChanged();
            }
            emit connectionChanged();
        }, Qt::QueuedConnection);
    }
}

// One scale reading folded into the scale properties. UI thread (applyEvent is
// marshaled there by readLoop), so no locking and a direct emit — unlike
// setConnected above, which hops threads for its notify.
//
// Notifies only on a real change: a counter scale repeats the same reading many
// times a second while the pan is still, and every redundant notify re-evaluates
// every binding on the popup (the big weight, the stability indicator, the confirm
// button's enablement) for no new information.
void PosEngineBridge::applyScaleReading(const QString& weightGrams, bool stable,
                                        bool scaleConnected, const QString& error,
                                        const QString& remedy) {
    const bool changed = !scaleReadingValid_ || weightGrams != scaleWeightGrams_ ||
                         stable != scaleStable_ || scaleConnected != scaleConnected_ ||
                         error != scaleError_ || remedy != scaleRemedy_;
    scaleWeightGrams_ = weightGrams;
    scaleStable_ = stable;
    scaleConnected_ = scaleConnected;
    scaleError_ = error;
    scaleRemedy_ = remedy;
    scaleReadingValid_ = true;
    if (changed) emit scaleReadingChanged();
}

// The default Session address. A function-local static rather than a namespace one so it is
// initialised before any use, and guarded because QML may read it from the GUI thread while
// main.cpp has only just set it. In practice it is written exactly once, before load.
namespace {
QMutex& defaultTargetMutex() {
    static QMutex m;
    return m;
}
QString& defaultTargetRef() {
    static QString target = QString::fromLatin1(blissmont::services::kDefaultEngineTarget);
    return target;
}
}  // namespace

void PosEngineBridge::setDefaultTarget(const QString& target) {
    if (target.trimmed().isEmpty()) return;  // never leave the shell with nothing to dial
    QMutexLocker lock(&defaultTargetMutex());
    defaultTargetRef() = target.trimmed();
}

QString PosEngineBridge::defaultTarget() {
    QMutexLocker lock(&defaultTargetMutex());
    return defaultTargetRef();
}

int PosEngineBridge::reconnectDelayMs(int attempt) {
    if (attempt <= 0) return kReconnectBaseMs;
    // Double per attempt, in a form that cannot overflow on a long outage: compare before
    // shifting rather than shifting and clamping afterwards.
    long long delay = kReconnectBaseMs;
    for (int i = 0; i < attempt && delay < kReconnectMaxMs; ++i) delay *= 2;
    return static_cast<int>(std::min<long long>(delay, kReconnectMaxMs));
}

void PosEngineBridge::connectToEngine(const QString& target) {
    // Already connected, or already dialling: the session thread owns the whole lifecycle, so
    // a second call while it runs would start a second one. (It used to test `stream_`, which
    // a dropped session left dangling and non-null — that is exactly why a manual reconnect
    // after an engine restart did nothing at all.)
    if (sessionThread_ && sessionThread_->isRunning()) return;
    if (sessionThread_) {
        sessionThread_->wait();
        sessionThread_.reset();
    }

    target_ = target.trimmed().isEmpty() ? defaultTarget() : target.trimmed();
    stopping_.store(false, std::memory_order_relaxed);

    sessionThread_.reset(QThread::create([this] { sessionLoop(); }));
    sessionThread_->setObjectName(QStringLiteral("pos-engine-session"));
    sessionThread_->start();
}

void PosEngineBridge::disconnectFromEngine() {
    stopping_.store(true, std::memory_order_relaxed);
    {
        // Cancel whatever the session thread is blocked on — a dial, or a Read on a live
        // stream. TryCancel is the only way out of a blocking sync-API Read.
        QMutexLocker lock(&writeMutex_);
        if (ctx_) ctx_->TryCancel();
    }
    retryWake_.wakeAll();  // and out of a backoff sleep
    if (sessionThread_) {
        sessionThread_->wait();
        sessionThread_.reset();
    }
    {
        QMutexLocker lock(&writeMutex_);
        stream_.reset();
        stub_.reset();
        ctx_.reset();
        channel_.reset();
    }
    setConnected(false);
}

bool PosEngineBridge::waitBeforeRetry(int attempt) {
    const int delay = reconnectDelayMs(attempt);
    // `attempt` is 0-based here (the wait BEFORE retry n+1); the signal is 1-based because it
    // is read by a human: "attempt 1" is the first retry.
    QMetaObject::invokeMethod(
        this, [this, attempt, delay] { emit reconnectPending(attempt + 1, delay); },
        Qt::QueuedConnection);
    QMutexLocker lock(&retryMutex_);
    if (stopping_.load(std::memory_order_relaxed)) return false;
    retryWake_.wait(&retryMutex_, static_cast<unsigned long>(delay));
    return !stopping_.load(std::memory_order_relaxed);
}

// The session lifecycle, on the worker thread. Each decoded Event is marshaled to the UI
// thread (where `this` lives) via a queued lambda — no protobuf Qt-metatype registration
// needed.
//
// Dialling happens HERE, not in connectToEngine, for one reason that matters: a gRPC channel
// is lazy, so `stub->Session(ctx)` against a stopped engine hands back a stream object
// immediately and only fails on the first Read. Creating the stream on the GUI thread
// therefore meant announcing "connected", then dropping a moment later — an engine that was
// simply absent made the status line flap between states instead of reading "Reconnecting".
// Waiting for the channel (bounded by kConnectTimeoutMs) makes a failed dial a failed dial.
void PosEngineBridge::sessionLoop() {
    int attempt = 0;
    while (!stopping_.load(std::memory_order_relaxed)) {
        auto channel = grpc::CreateChannel(target_.toStdString(),
                                           grpc::InsecureChannelCredentials());
        const auto deadline = std::chrono::system_clock::now() +
                              std::chrono::milliseconds(kConnectTimeoutMs);
        if (!channel->WaitForConnected(deadline)) {
            if (!waitBeforeRetry(attempt++)) break;
            continue;
        }

        auto stub = blissmont::terminal::v1::TerminalEngine::NewStub(channel);
        auto ctx = std::make_unique<grpc::ClientContext>();
        auto stream = stub->Session(ctx.get());

        Stream* reader = nullptr;
        {
            // Publish the stream and flush anything queued while it did not exist (startup
            // order: a panel may request the catalogue in Component.onCompleted, before the
            // first connect — and after a drop, anything the cashier pressed in between).
            QMutexLocker lock(&writeMutex_);
            if (stopping_.load(std::memory_order_relaxed)) break;
            channel_ = std::move(channel);
            stub_ = std::move(stub);
            ctx_ = std::move(ctx);
            stream_ = std::move(stream);
            reader = stream_.get();
            while (!pendingWrites_.empty()) {
                stream_->Write(pendingWrites_.front());
                pendingWrites_.pop_front();
            }
        }

        attempt = 0;  // a session that came up resets the schedule
        setConnected(true);

        // The engine re-pushes its whole snapshot (config, cart, shift, sync, last scale
        // reading) on every (re)connect, so state rehydrates with no re-sync logic here.
        Event evt;
        while (!stopping_.load(std::memory_order_relaxed) && reader->Read(&evt)) {
            Event copy = evt;
            QMetaObject::invokeMethod(this, [this, copy = std::move(copy)] { applyEvent(copy); },
                                      Qt::QueuedConnection);
            evt.Clear();
        }

        {
            // Drop the stream under the write lock so an in-flight writeCommand cannot be
            // holding it, and so commands issued from here on queue for the next session
            // instead of being written to a dead stream.
            QMutexLocker lock(&writeMutex_);
            stream_.reset();
            ctx_.reset();
            stub_.reset();
            channel_.reset();
        }
        setConnected(false);
        if (stopping_.load(std::memory_order_relaxed)) break;
        if (!waitBeforeRetry(attempt++)) break;
    }
    setConnected(false);
}

void PosEngineBridge::writeCommand(Command cmd) {
    QMutexLocker lock(&writeMutex_);
    if (!stream_) {
        // No stream yet: queue and flush on connect (see connectToEngine) instead of
        // silently dropping. Fixes the startup-order trap — a request issued in a
        // panel's Component.onCompleted runs before Main.qml's connectToEngine, so the
        // stream doesn't exist yet. Bounded: drop the oldest past the cap so a stream
        // that never comes up can't grow this without limit.
        if (pendingWrites_.size() >= static_cast<std::size_t>(kMaxPendingWrites)) {
            pendingWrites_.pop_front();
            qWarning("PosEngineBridge: pre-connect write queue full (%d); dropped oldest command",
                     kMaxPendingWrites);
        }
        pendingWrites_.push_back(std::move(cmd));
        return;
    }
    stream_->Write(cmd);
}

// ── UI thread: fold one engine Event into models/signals (spec §4) ────────────
void PosEngineBridge::applyEvent(const Event& evt) {
    using E = blissmont::terminal::v1::Event;
    switch (evt.evt_case()) {
        case E::kCartUpdated:
            cart_->reset(evt.cart_updated());        // full snapshot reset — carts are small
            summary_->update(evt.cart_updated());
            tenders_->reset(evt.cart_updated());     // running tenders ride the same snapshot
            break;
        case E::kOrderSettled:
            emit orderSettled(QString::fromStdString(evt.order_settled().receipt_no()),
                              evt.order_settled().provisional(),
                              QString::fromStdString(evt.order_settled().total_str()),
                              QString::fromStdString(evt.order_settled().received_str()),
                              QString::fromStdString(evt.order_settled().change_str()));
            break;
        case E::kItemNotFound:
            emit itemNotFound(QString::fromStdString(evt.item_not_found().barcode()));
            break;
        case E::kCommandRejected:
            emit commandRejected(QString::fromStdString(evt.command_rejected().code()),
                                 QString::fromStdString(evt.command_rejected().message()));
            break;
        case E::kShiftStateChanged:
            emit shiftStateChanged(QString::fromStdString(evt.shift_state_changed().shift_id()),
                                   QString::fromStdString(evt.shift_state_changed().status()),
                                   QString::fromStdString(evt.shift_state_changed().cashier()));
            break;
        case E::kShiftClosed:
            emit shiftClosed(QString::fromStdString(evt.shift_closed().opening_float_str()),
                             QString::fromStdString(evt.shift_closed().counted_cash_str()),
                             QString::fromStdString(evt.shift_closed().variance_str()),
                             QString::fromStdString(evt.shift_closed().expected_cash_str()),
                             QString::fromStdString(evt.shift_closed().cash_sales_str()),
                             QString::fromStdString(evt.shift_closed().cash_in_str()),
                             QString::fromStdString(evt.shift_closed().cash_out_str()),
                             QString::fromStdString(evt.shift_closed().payouts_str()),
                             QString::fromStdString(evt.shift_closed().refunds_str()));
            break;
        case E::kSyncStatusChanged:
            emit syncStatusChanged(
                evt.sync_status_changed().online(), evt.sync_status_changed().pending(),
                evt.sync_status_changed().config_stale(),
                QString::fromStdString(evt.sync_status_changed().config_verified_at()),
                evt.sync_status_changed().auth_failed(),
                static_cast<qint64>(evt.sync_status_changed().oldest_pending_age_secs()));
            break;
        case E::kConfigUpdated: {
            // Engine-relayed device config (spec §3 gap, closed in contracts v1.1.0).
            // Project the device-domain TerminalConfig onto plain Qt types for the
            // services; the same snapshot lands on connect, reconnect, and change.
            const auto& cfg = evt.config_updated().config();
            // Project the repeated device-domain PaymentMethod into plain Qt rows
            // (contracts v1.2.0). Only the device-surface fields cross — the proto
            // type carries no secrets, so the boundary is enforced by the contract.
            QVariantList paymentMethods;
            paymentMethods.reserve(cfg.payment_methods_size());
            for (const auto& pm : cfg.payment_methods()) {
                QVariantMap row;
                row[QStringLiteral("method")] = QString::fromStdString(pm.method());
                row[QStringLiteral("displayName")] = QString::fromStdString(pm.display_name());
                row[QStringLiteral("hotkey")] = QString::fromStdString(pm.hotkey());
                row[QStringLiteral("sortOrder")] = pm.sort_order();
                row[QStringLiteral("enabled")] = pm.enabled();
                row[QStringLiteral("referenceMode")] = QString::fromStdString(pm.reference_mode());
                paymentMethods.push_back(row);
            }
            // Payout category KEYS only (the category→GL mapping stays server-side).
            QStringList payoutCategories;
            payoutCategories.reserve(cfg.payout_categories_size());
            for (const auto& key : cfg.payout_categories()) {
                payoutCategories.push_back(QString::fromStdString(key));
            }
            // Shift management (contracts v1.10.0): mode + policy bools + the company's shift
            // definitions. Classification only — cash accountability is identical across modes,
            // so nothing here touches the cart/settle path; the shell gates which Begin-Register
            // screen shows and which Tasks items appear.
            QVariantList shiftMasters;
            shiftMasters.reserve(cfg.shift_masters_size());
            for (const auto& sm : cfg.shift_masters()) {
                QVariantMap row;
                row[QStringLiteral("id")] = QString::fromStdString(sm.id());
                row[QStringLiteral("code")] = QString::fromStdString(sm.code());
                row[QStringLiteral("name")] = QString::fromStdString(sm.name());
                row[QStringLiteral("startTime")] = QString::fromStdString(sm.start_time());
                row[QStringLiteral("endTime")] = QString::fromStdString(sm.end_time());
                row[QStringLiteral("sequence")] = sm.sequence();
                row[QStringLiteral("isActive")] = sm.is_active();
                shiftMasters.push_back(row);
            }
            emit configUpdated(cfg.allow_returns(), cfg.payout_enabled(),
                               cfg.allow_discounts(),
                               QString::fromStdString(cfg.tender_complete_mode()),
                               QString::fromStdString(cfg.currency_symbol()),
                               paymentMethods,
                               cfg.allow_blind_return(),
                               QString::fromStdString(cfg.refund_tender_mode()),
                               QString::fromStdString(cfg.return_requires_auth()),
                               cfg.restock_default(),
                               cfg.allow_partial_return(),
                               QString::fromStdString(cfg.held_cart_expiry()),
                               payoutCategories,
                               QString::fromStdString(cfg.store_name()),
                               QString::fromStdString(cfg.register_name()),
                               QString::fromStdString(cfg.shift_management_mode()),
                               cfg.require_auth_before_start(), cfg.require_auth_after_end(),
                               cfg.require_auth_different_shift(), cfg.require_auth_reopen_completed(),
                               shiftMasters,
                               QString::fromStdString(cfg.reprint_requires_auth()),
                               QString::fromStdString(cfg.fetched_at()),
                               QString::fromStdString(cfg.receipt_layout_scope()));
            // Device-local settings on the same event — see the signal comment.
            // The scale's EFFECTIVE configuration (v1.32.0) is projected into the
            // same QVariantMap shape setScaleConfig accepts, so the settings form
            // writes back exactly what it was shown and the two cannot drift.
            emit deviceConfigUpdated(cfg.paper_width_mm(), cfg.auto_print_receipt(),
                                     cfg.copies(), QString::fromStdString(cfg.printer_device()),
                                     cfg.printer_enabled(), scaleSettingsToMap(cfg.scale()));
            break;
        }
        case E::kPayoutRecorded:
            // The engine echoes the recorded payout (UX §12) — surface it as the
            // confirmation. Display only; the engine/server own the GL posting.
            emit payoutRecorded(QString::fromStdString(evt.payout_recorded().payout_id()),
                                QString::fromStdString(evt.payout_recorded().amount_str()),
                                QString::fromStdString(evt.payout_recorded().category()));
            break;
        case E::kCashMovementRecorded:
            // The engine echoes the recorded cash movement (UX §12) — surface it as the
            // Cash In confirmation. Display only; the engine/server own the GL posting.
            emit cashMovementRecorded(
                QString::fromStdString(evt.cash_movement_recorded().movement_id()),
                QString::fromStdString(evt.cash_movement_recorded().type()),
                QString::fromStdString(evt.cash_movement_recorded().amount_str()));
            break;
        case E::kEodResult:
            // Manual day-close succeeded (UX §12) — the batch id is provisional until sync.
            emit eodResult(QString::fromStdString(evt.eod_result().batch_id()),
                           evt.eod_result().provisional());
            break;
        case E::kEodBlocked: {
            // Day-close attempted with shift(s) still open (UX §12) — surface the open ids
            // so the cashier knows what to close first.
            QStringList openShiftIds;
            openShiftIds.reserve(evt.eod_blocked().open_shift_ids_size());
            for (const auto& id : evt.eod_blocked().open_shift_ids()) {
                openShiftIds.push_back(QString::fromStdString(id));
            }
            emit eodBlocked(openShiftIds);
            break;
        }
        case E::kAuthRequired:
            emit authRequired(QString::fromStdString(evt.auth_required().action()),
                              QString::fromStdString(evt.auth_required().reason()));
            break;
        case E::kReturnContextLoaded:
            // Full-snapshot reset of the returnable lines (same discipline as the cart),
            // then notify with the original receipt for the panel title.
            returnLines_->reset(evt.return_context_loaded());
            emit returnContextLoaded(
                QString::fromStdString(evt.return_context_loaded().original_receipt_no()));
            break;
        case E::kReturnCommitted:
            // The engine clears its return context on commit; mirror that here so the
            // returnable-lines model empties (the panel's "active" state ends).
            returnLines_->clear();
            emit returnCommitted(
                QString::fromStdString(evt.return_committed().credit_note_no()),
                evt.return_committed().provisional(),
                QString::fromStdString(evt.return_committed().total_str()),
                QString::fromStdString(evt.return_committed().tax_reversed_str()));
            break;
        case E::kRefundSettled:
            emit refundSettled(QString::fromStdString(evt.refund_settled().refund_no()),
                               evt.refund_settled().provisional(),
                               QString::fromStdString(evt.refund_settled().total_str()));
            break;
        case E::kHistoryResults:
            // Full-snapshot reset of the recent/search rows (same discipline as the cart),
            // then notify — the row payload IS the model, never a bare signal.
            history_->reset(evt.history_results());
            emit historyResults();
            break;
        case E::kBillDetail:
            // Recall (view) or reprint source — fill the detail model wholesale, then notify
            // with the receipt for the panel title.
            billDetail_->reset(evt.bill_detail());
            emit billDetailLoaded(QString::fromStdString(evt.bill_detail().receipt_no()));
            break;
        case E::kCartHeld:
            // The engine echoes the minted id after a hold (UX §10); surface it as the
            // hold confirmation. The cart itself clears via the following CartUpdated.
            emit cartHeld(QString::fromStdString(evt.cart_held().held_cart_id()),
                          QString::fromStdString(evt.cart_held().label()));
            break;
        case E::kHeldCartsList:
            // Full-snapshot reset of the active holds (same discipline as the cart/history),
            // then notify — the row payload IS the model, never a bare signal.
            heldCarts_->reset(evt.held_carts_list());
            emit heldCartsListed();
            break;
        case E::kOperatorsList:
            // Full-snapshot reset of the Begin-Day operator picker (mirrors kHeldCartsList).
            operators_->reset(evt.operators_list());
            emit operatorsListed();
            break;
        case E::kProductList: {
            // Full-snapshot rebuild of the search catalogue as QVariantMap rows the
            // LookupController ranks (keys match ProductSearchPanel's searchKeys + display).
            QVariantList rows;
            rows.reserve(evt.product_list().products_size());
            for (const auto& p : evt.product_list().products()) {
                const double taxRate = QString::fromStdString(p.tax_rate_str()).toDouble();
                QVariantMap row;
                row["id"] = QString::fromStdString(p.item_id());
                row["name"] = QString::fromStdString(p.name());
                row["sku"] = QString::fromStdString(p.sku());
                row["barcode"] = QString::fromStdString(p.barcode());
                row["price"] = QString::fromStdString(p.unit_price_str());
                row["hsn"] = QString::fromStdString(p.hsn());
                row["gst"] = QString::number(taxRate * 100.0, 'g', 4); // "18"
                row["category"] = QStringLiteral("All"); // no category on the device cache (yet)
                // UOM — the unit the item is sold in, and the one verdict the sale
                // screen needs from it: weighed or counted (core/Uom.hpp). A weighed
                // item is rung off the counter scale, so ProductSearchPanel prompts
                // for a reading instead of adding the line at qty 1.
                //
                // terminal.v1.Product.uom_code (field 8, contracts v1.30.0) carries
                // this across from pos.v1.ProductCacheItem.uom_code via the engine's
                // handleListProducts mapper; empty means the item has no sales UOM
                // set (treated as a non-weighed, whole-unit product).
                const QString uom = QString::fromStdString(p.uom_code());
                row["uom"] = uom;
                row["isWeighed"] = blissmont::core::isWeighedUom(uom);
                // Whether a reading in GRAMS is already this item's quantity. The wire
                // carries grams — the engine resolves the device's own unit at the port
                // and nothing converts downstream of that, here least of all — so a
                // kilogram-priced item's reading cannot be billed as typed. The popup
                // refuses that case rather than scaling it (see ScaleWeightPopup).
                row["isPricedInGrams"] = blissmont::core::isGramUom(uom);
                rows.push_back(row);
            }
            products_ = std::move(rows);
            emit productsListed();
            break;
        }
        // ── Weighing scale (contracts v1.29.0) ────────────────────────────────
        // The reading arrives as its own arm of the Event oneof and folds into the
        // scale properties exactly like every other engine push. Field names are the
        // CONTRACT's, read off v1.29.0 — ScaleReading { weight_grams_str = 1;
        // stable = 2; connected = 3; } at Event tag 25, additive over v1.28.0.
        //
        // The weight is NOT re-parsed, re-derived or re-rendered here: the string the
        // engine sent is the string that reaches the popup and, from there, AddLine.
        // It is already in GRAMS. The engine converts from the scale's OWN unit
        // (scale.weight_unit — the Athira on the counter streams kilograms, measured on
        // the device 2026-12-17) by a decimal-point shift before publishing, so "0.270"
        // off the port arrives here as exactly "270". The shell must never apply a
        // factor of its own: two converters in one path is how a 270 g purchase gets
        // billed as 270 kg, and the unit lives with the port, not with the view.
        case E::kScaleReading:
            applyScaleReading(
                QString::fromStdString(evt.scale_reading().weight_grams_str()),
                evt.scale_reading().stable(),
                evt.scale_reading().connected(),
                // error/remedy (v1.32.0) — the engine's own diagnosis, relayed
                // verbatim. Never re-worded or re-derived here: the engine keyed
                // it on a library error code, and this layer has no access to
                // that, so any text invented here would be a guess that drifts.
                QString::fromStdString(evt.scale_reading().error()),
                QString::fromStdString(evt.scale_reading().remedy()));
            break;
        case E::kDevicePortsList: {
            // Reply to listDevicePorts (v1.32.0). `error` is relayed as its own
            // argument so the screen can distinguish "no ports on this box" from
            // "could not look" — the lists are not evidence when it is set.
            QVariantList serialPorts;
            serialPorts.reserve(evt.device_ports_list().serial_ports_size());
            for (const auto& sp : evt.device_ports_list().serial_ports()) {
                QVariantMap row;
                row[QStringLiteral("device")] = QString::fromStdString(sp.device());
                row[QStringLiteral("description")] = QString::fromStdString(sp.description());
                serialPorts.push_back(row);
            }
            QStringList printerDevices;
            printerDevices.reserve(evt.device_ports_list().printer_devices_size());
            for (const auto& d : evt.device_ports_list().printer_devices()) {
                printerDevices.push_back(QString::fromStdString(d));
            }
            emit devicePortsListed(serialPorts, printerDevices,
                                   QString::fromStdString(evt.device_ports_list().error()));
            break;
        }
        default:
            break;  // events filled in as panels land
    }
}

// ── Command builders — thin: one oneof field set, then write ──────────────────
void PosEngineBridge::scanItem(const QString& barcode) {
    Command cmd;
    cmd.mutable_scan_item()->set_barcode(barcode.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::addLine(const QString& itemId, const QString& qty) {
    Command cmd;
    auto* m = cmd.mutable_add_line();
    m->set_item_id(itemId.toStdString());
    m->set_qty_str(qty.toStdString());
    writeCommand(std::move(cmd));
}

// A weighed line's quantity is NOT yet in the item's sales unit — it is the raw
// weight_grams_str off the scale (terminal.v1.ScaleReading, always grams). The
// engine converts grams -> sales-unit quantity using the item's synced UOM
// factor (contracts v1.31.0) and posts the line exactly as addLine would.
// Replaces the earlier addLine(itemId, weightGrams) reuse, which only billed
// correctly for a gram-priced item.
void PosEngineBridge::addWeighedLine(const QString& itemId, const QString& weightGrams) {
    Command cmd;
    auto* m = cmd.mutable_add_weighed_line();
    m->set_item_id(itemId.toStdString());
    m->set_weight_grams_str(weightGrams.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::setQty(int lineNo, const QString& qty) {
    Command cmd;
    auto* m = cmd.mutable_set_qty();
    m->set_line_no(lineNo);
    m->set_qty_str(qty.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::setLineDiscount(int lineNo, const QString& discount) {
    Command cmd;
    auto* m = cmd.mutable_set_line_discount();
    m->set_line_no(lineNo);
    m->set_discount_str(discount.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::setPriceOverride(int lineNo, const QString& price) {
    Command cmd;
    auto* m = cmd.mutable_set_price_override();
    m->set_line_no(lineNo);
    m->set_price_str(price.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::removeLine(int lineNo) {
    Command cmd;
    cmd.mutable_remove_line()->set_line_no(lineNo);
    writeCommand(std::move(cmd));
}

void PosEngineBridge::setOrderDiscount(const QString& discount) {
    Command cmd;
    cmd.mutable_set_order_discount()->set_discount_str(discount.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::selectCustomer(const QString& posCustomerId) {
    Command cmd;
    cmd.mutable_select_customer()->set_pos_customer_id(posCustomerId.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::addTender(const QString& method, const QString& amount,
                                const QString& reference) {
    Command cmd;
    auto* m = cmd.mutable_add_tender();
    m->set_method(method.toStdString());
    m->set_amount_str(amount.toStdString());
    m->set_reference(reference.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::removeTender(int tenderNo) {
    Command cmd;
    cmd.mutable_remove_tender()->set_tender_no(tenderNo);
    writeCommand(std::move(cmd));
}

void PosEngineBridge::settle() {
    Command cmd;
    cmd.mutable_settle();
    writeCommand(std::move(cmd));
}

void PosEngineBridge::voidCart() {
    Command cmd;
    cmd.mutable_void_cart();
    writeCommand(std::move(cmd));
}

void PosEngineBridge::addMiscCharge(const QString& description, const QString& amount) {
    Command cmd;
    auto* m = cmd.mutable_add_misc_charge();
    m->set_description(description.toStdString());
    m->set_amount_str(amount.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::recordCashMovement(const QString& type, const QString& amount,
                                         const QString& reason) {
    Command cmd;
    auto* m = cmd.mutable_record_cash_movement();
    m->set_type(type.toStdString());
    m->set_amount_str(amount.toStdString());
    m->set_reason(reason.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::recordPayout(const QString& amount, const QString& category,
                                   const QString& note) {
    Command cmd;
    auto* m = cmd.mutable_record_payout();
    m->set_amount_str(amount.toStdString());
    m->set_category(category.toStdString());
    m->set_note(note.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::startReturn(const QString& receiptNo, bool blind) {
    Command cmd;
    auto* m = cmd.mutable_start_return();
    m->set_original_receipt_no(receiptNo.toStdString());
    m->set_blind(blind);
    writeCommand(std::move(cmd));
}

void PosEngineBridge::setReturnLineQty(int originalLineNo, const QString& qty, bool restock) {
    Command cmd;
    auto* m = cmd.mutable_set_return_line_qty();
    m->set_original_line_no(originalLineNo);
    m->set_qty_str(qty.toStdString());
    m->set_restock(restock);
    writeCommand(std::move(cmd));
}

void PosEngineBridge::commitReturn(const QString& refundMethod) {
    Command cmd;
    cmd.mutable_commit_return()->set_refund_method(refundMethod.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::recallRecent(int limit) {
    Command cmd;
    cmd.mutable_recall_recent()->set_limit(limit);
    writeCommand(std::move(cmd));
}

void PosEngineBridge::recallByReceiptNo(const QString& receiptNo) {
    Command cmd;
    cmd.mutable_recall_by_receipt_no()->set_receipt_no(receiptNo.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::searchByCustomer(const QString& query) {
    Command cmd;
    cmd.mutable_search_by_customer()->set_query(query.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::reprintBill(const QString& receiptNo, const QString& authReason,
                                  const QString& authorizedBy) {
    Command cmd;
    auto* rb = cmd.mutable_reprint_bill();
    rb->set_receipt_no(receiptNo.toStdString());
    // Supervisor attestation on a re-issue after AuthRequired(reprint) — clears the
    // engine's reprint_requires_auth hold. Same mechanism as closeShift.
    if (!authReason.isEmpty() || !authorizedBy.isEmpty()) {
        auto* sa = rb->mutable_supervisor_auth();
        sa->set_reason(authReason.toStdString());
        sa->set_authorized_by(authorizedBy.toStdString());
    }
    writeCommand(std::move(cmd));
}

void PosEngineBridge::runEod() {
    Command cmd;
    cmd.mutable_run_eod();
    writeCommand(std::move(cmd));
}
// Device-local printer settings. paperWidthMm of 0 leaves the width unchanged.
// The auto-print override is tri-state on the wire (BoolValue): absent means
// "clear the override and follow the server snapshot", so hasAutoPrintOverride
// false deliberately sends no value at all.
void PosEngineBridge::setDeviceConfig(int paperWidthMm, bool hasAutoPrintOverride,
                                      bool autoPrintOverride, int copies,
                                      const QString& printerDevice) {
    Command cmd;
    auto* sdc = cmd.mutable_set_device_config();
    sdc->set_paper_width_mm(paperWidthMm);
    if (hasAutoPrintOverride) {
        sdc->mutable_auto_print_override()->set_value(autoPrintOverride);
    }
    if (copies > 0) {
        sdc->set_copies(copies);
    }
    // Empty = unchanged, the same shape paper_width_mm's 0 has (v1.32.0), so a
    // caller changing only the width need not re-send a path it did not touch.
    if (!printerDevice.isEmpty()) {
        sdc->set_printer_device(printerDevice.toStdString());
    }
    writeCommand(std::move(cmd));
}

// Whole-config replace of the weighing-scale settings (v1.32.0). Every field is
// written, including the ones the map omits — a missing key is sent as its proto
// default, which the engine then fills with this device's default, exactly as it
// does for an omitted key in the install config. There is deliberately no
// "unchanged" encoding: the screen holds the whole form, and "absent means
// unchanged" would leave no way to put a field back to its default.
void PosEngineBridge::setScaleConfig(const QVariantMap& settings) {
    Command cmd;
    auto* sc = cmd.mutable_set_scale_config()->mutable_scale();
    sc->set_enabled(settings.value(QStringLiteral("enabled")).toBool());
    sc->set_device(settings.value(QStringLiteral("device")).toString().toStdString());
    sc->set_baud_rate(settings.value(QStringLiteral("baudRate")).toInt());
    sc->set_data_bits(settings.value(QStringLiteral("dataBits")).toInt());
    sc->set_parity(settings.value(QStringLiteral("parity")).toString().toStdString());
    sc->set_stop_bits(settings.value(QStringLiteral("stopBits")).toInt());
    sc->set_terminator(settings.value(QStringLiteral("terminator")).toString().toStdString());
    sc->set_weight_pattern(settings.value(QStringLiteral("weightPattern")).toString().toStdString());
    sc->set_weight_unit(settings.value(QStringLiteral("weightUnit")).toString().toStdString());
    sc->set_stability_mode(settings.value(QStringLiteral("stabilityMode")).toString().toStdString());
    sc->set_stability_repeat_count(settings.value(QStringLiteral("stabilityRepeatCount")).toInt());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::listDevicePorts() {
    Command cmd;
    cmd.mutable_list_device_ports();
    writeCommand(std::move(cmd));
}

void PosEngineBridge::printTestPage() {
    Command cmd;
    cmd.mutable_print_test_page();
    writeCommand(std::move(cmd));
}
void PosEngineBridge::openShift(const QString& cashierUserId, const QString& openingCashStr,
                                const QString& shiftMasterId, const QString& authReason,
                                const QString& authorizedBy, const QString& operatorPin) {
    Command cmd;
    auto* os = cmd.mutable_open_shift();
    os->set_cashier_user_id(cashierUserId.toStdString());
    os->set_opening_cash_str(openingCashStr.toStdString());
    if (!shiftMasterId.isEmpty()) os->set_shift_master_id(shiftMasterId.toStdString());
    // The Begin-Day PIN — the engine bcrypt-verifies it against the local operator cache
    // (offline) and rejects a wrong/unknown/disabled operator before opening. Empty when the
    // device has no synced operators yet (engine accepts the id as-is). Never logged here.
    if (!operatorPin.isEmpty()) os->set_operator_pin(operatorPin.toStdString());
    // Attestation only on a re-issue after AuthRequired(open_session_policy). Presence — not any
    // PIN check on the wire — is what clears the engine's SCHEDULED policy gate (same-device trust).
    if (!authReason.isEmpty() || !authorizedBy.isEmpty()) {
        auto* sa = os->mutable_supervisor_auth();
        sa->set_reason(authReason.toStdString());
        sa->set_authorized_by(authorizedBy.toStdString());
    }
    writeCommand(std::move(cmd));
}

void PosEngineBridge::closeShift(const QVariantList& denominations, const QString& closingCashStr,
                                 const QString& authReason, const QString& authorizedBy) {
    Command cmd;
    auto* cs = cmd.mutable_close_shift();
    for (const auto& d : denominations) {
        const QVariantMap row = d.toMap();
        auto* denom = cs->add_denominations();
        denom->set_unit_value(row.value(QStringLiteral("unit")).toInt());
        denom->set_count(row.value(QStringLiteral("count")).toInt());
    }
    cs->set_closing_cash_str(closingCashStr.toStdString());
    // Supervisor attestation on a re-issue after AuthRequired(close_shift_variance) — clears the
    // engine's over-tolerance variance hold. Same mechanism as openShift.
    if (!authReason.isEmpty() || !authorizedBy.isEmpty()) {
        auto* sa = cs->mutable_supervisor_auth();
        sa->set_reason(authReason.toStdString());
        sa->set_authorized_by(authorizedBy.toStdString());
    }
    writeCommand(std::move(cmd));
}

void PosEngineBridge::holdCart(const QString& label) {
    Command cmd;
    cmd.mutable_hold_cart()->set_label(label.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::resumeCart(const QString& heldCartId) {
    Command cmd;
    cmd.mutable_resume_cart()->set_held_cart_id(heldCartId.toStdString());
    writeCommand(std::move(cmd));
}

void PosEngineBridge::listHeldCarts() {
    Command cmd;
    cmd.mutable_list_held_carts();
    writeCommand(std::move(cmd));
}

void PosEngineBridge::listOperators() {
    Command cmd;
    cmd.mutable_list_operators();
    writeCommand(std::move(cmd));
}

void PosEngineBridge::listProducts() {
    Command cmd;
    cmd.mutable_list_products();
    writeCommand(std::move(cmd));
}

}  // namespace blissmont::bridge
