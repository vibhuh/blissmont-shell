// models/CartSummary.hpp — bill totals as bindable Q_PROPERTYs (spec §4).
// Updated from each CartUpdated snapshot; QML binds the footer to these. Strings, not
// doubles — amounts are the engine's exact decimal strings, rendered verbatim.
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>

#include "terminal/v1/terminal.pb.h"

namespace blissmont::models {

class CartSummary : public QObject {
    Q_OBJECT
    // Registered as an ANONYMOUS QML type: it is never instantiated from QML, only reached
    // through a property on the bridge (PosEngineBridge.summary). Unregistered, the QML tooling
    // cannot see the type at all: every binding through that property reads as "unresolved
    // type", and a real mistake — a renamed role, a typo'd property — hides in that noise.
    QML_ANONYMOUS
    Q_PROPERTY(QString subtotal READ subtotal NOTIFY changed)
    Q_PROPERTY(QString orderDiscount READ orderDiscount NOTIFY changed)
    Q_PROPERTY(QString taxTotal READ taxTotal NOTIFY changed)
    Q_PROPERTY(QString total READ total NOTIFY changed)
    Q_PROPERTY(QString amountTendered READ amountTendered NOTIFY changed)
    Q_PROPERTY(QString balanceDue READ balanceDue NOTIFY changed)
    Q_PROPERTY(QString changeDue READ changeDue NOTIFY changed)
    Q_PROPERTY(QString customerLabel READ customerLabel NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    // ── Fiscal projection (sale-screen totals block, contracts v1.5.0) ──
    // Engine's exact decimal strings; the UI renders them verbatim (no tax math here).
    Q_PROPERTY(QString taxableValue READ taxableValue NOTIFY changed)
    Q_PROPERTY(QString cgst READ cgst NOTIFY changed)
    Q_PROPERTY(QString sgst READ sgst NOTIFY changed)
    Q_PROPERTY(QString igst READ igst NOTIFY changed)
    Q_PROPERTY(QString roundOff READ roundOff NOTIFY changed)
    Q_PROPERTY(bool taxInterstate READ taxInterstate NOTIFY changed)
    Q_PROPERTY(int itemCount READ itemCount NOTIFY changed)
    Q_PROPERTY(QString unitCount READ unitCount NOTIFY changed)
    // Receipt number the next settle will assign — the bill being rung (top-bar
    // identity, contracts v1.6.0). Empty until the engine projects it.
    Q_PROPERTY(QString nextReceiptNo READ nextReceiptNo NOTIFY changed)
    // "You Save" (MRP − charged), projected from the same snapshot as the totals
    // (contracts v1.11.0). "0.00"/empty when nothing saved — the panel zero-suppresses.
    Q_PROPERTY(QString youSave READ youSave NOTIFY changed)

public:
    explicit CartSummary(QObject* parent = nullptr);

    [[nodiscard]] QString subtotal() const { return subtotal_; }
    [[nodiscard]] QString orderDiscount() const { return orderDiscount_; }
    [[nodiscard]] QString taxTotal() const { return taxTotal_; }
    [[nodiscard]] QString total() const { return total_; }
    [[nodiscard]] QString amountTendered() const { return amountTendered_; }
    [[nodiscard]] QString balanceDue() const { return balanceDue_; }
    [[nodiscard]] QString changeDue() const { return changeDue_; }
    [[nodiscard]] QString customerLabel() const { return customerLabel_; }
    [[nodiscard]] QString status() const { return status_; }
    [[nodiscard]] QString taxableValue() const { return taxableValue_; }
    [[nodiscard]] QString cgst() const { return cgst_; }
    [[nodiscard]] QString sgst() const { return sgst_; }
    [[nodiscard]] QString igst() const { return igst_; }
    [[nodiscard]] QString roundOff() const { return roundOff_; }
    [[nodiscard]] bool taxInterstate() const { return taxInterstate_; }
    [[nodiscard]] int itemCount() const { return itemCount_; }
    [[nodiscard]] QString unitCount() const { return unitCount_; }
    [[nodiscard]] QString nextReceiptNo() const { return nextReceiptNo_; }
    [[nodiscard]] QString youSave() const { return youSave_; }

    void update(const blissmont::terminal::v1::CartUpdated& snapshot);

signals:
    void changed();

private:
    QString subtotal_, orderDiscount_, taxTotal_, total_;
    QString amountTendered_, balanceDue_, changeDue_;
    QString customerLabel_, status_;
    QString taxableValue_, cgst_, sgst_, igst_, roundOff_, unitCount_;
    QString nextReceiptNo_;
    QString youSave_;
    bool taxInterstate_ = false;
    int itemCount_ = 0;
};

}  // namespace blissmont::models
