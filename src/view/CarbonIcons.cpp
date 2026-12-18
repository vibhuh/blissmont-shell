// view/CarbonIcons.cpp — see CarbonIcons.hpp.
#include "view/CarbonIcons.hpp"

#include <QColor>
#include <QHash>
#include <QLoggingCategory>
#include <QPainter>
#include <QSvgRenderer>

namespace blissmont::view {
namespace {

Q_LOGGING_CATEGORY(lcIcon, "blissmont.shell.icon")

// The shell's icon vocabulary: our name for a glyph -> the IBM Carbon file vendored under
// qml/icons/carbon/. Carbon's own file stems are kept on disk so the vendored SVGs stay
// byte-identical to the upstream package (provenance survives an upgrade); this table is the
// only place the two naming systems meet.
//
// Each choice is the glyph whose MEANING matches the action, taken from Carbon's own aliases
// rather than from what looks nice:
//   charge   -> purchase        Carbon lists "charge, card, credit card, debit" for it. The
//                               primary verb of the bar is taking payment, and this is the
//                               Carbon icon that says exactly that.
//   void     -> misuse--outline "X, close, error, don't" — CANCEL this bill. Deliberately not
//                               a dustbin: voiding is not deleting a file, it is refusing a
//                               transaction, and the two read differently to a cashier who is
//                               about to press one of them in front of a customer.
//   hold     -> pause           A held bill is paused, not stopped.
//   sundry   -> add--alt        A charge added to the bill that is not a catalogue item; the
//                               alt (ringed) plus separates it from the bare `plus` the line
//                               editor uses for quantity.
//   discount -> percentage      · print -> printer · tasks -> menu (the launcher).
//   payout/cashin/opendrawer -> money / currency / wallet. Three cash-handling glyphs for
//                               three cash-handling tasks; each item carries its text label
//                               beside it in the Tasks menu, which is what distinguishes
//                               "cash in" from "payout" — an arrow decoration Carbon does not
//                               ship would have had to be drawn here, and a hand-drawn glyph
//                               in a vendored family is the defect this table exists to stop.
//   beginday -> login           Opening the register is a sign-on at the till;
//   closeshift -> logout        closing the shift is the sign-off.
//   exit     -> exit            "leave, quit, escape" — leaving the shell, which is a
//                               different act from closing a shift, and reads as one.
//   scale    -> scales          The nearest weighing metaphor Carbon ships (it has no counter
//                               scale). Chosen over inventing one: a single foreign glyph in
//                               an otherwise uniform family is more conspicuous than a
//                               balance beam standing in for a platform scale.
const QHash<QString, QString>& table() {
    static const QHash<QString, QString> kTable = {
        // ── Bottom action bar ──
        {QStringLiteral("charge"), QStringLiteral("purchase")},
        {QStringLiteral("hold"), QStringLiteral("pause")},
        {QStringLiteral("discount"), QStringLiteral("percentage")},
        {QStringLiteral("sundry"), QStringLiteral("add--alt")},
        {QStringLiteral("print"), QStringLiteral("printer")},
        {QStringLiteral("void"), QStringLiteral("misuse--outline")},
        {QStringLiteral("tasks"), QStringLiteral("menu")},
        // ── Tasks launcher ──
        {QStringLiteral("history"), QStringLiteral("recently-viewed")},
        {QStringLiteral("payout"), QStringLiteral("money")},
        {QStringLiteral("cashin"), QStringLiteral("currency")},
        {QStringLiteral("opendrawer"), QStringLiteral("wallet")},
        {QStringLiteral("xreport"), QStringLiteral("report")},
        {QStringLiteral("zreport"), QStringLiteral("report--data")},
        {QStringLiteral("beginday"), QStringLiteral("login")},
        {QStringLiteral("closeshift"), QStringLiteral("logout")},
        {QStringLiteral("calculator"), QStringLiteral("calculator")},
        {QStringLiteral("settings"), QStringLiteral("settings")},
        {QStringLiteral("exit"), QStringLiteral("exit")},
        // ── Search panel + lists ──
        {QStringLiteral("search"), QStringLiteral("search")},
        {QStringLiteral("barcode"), QStringLiteral("barcode")},
        {QStringLiteral("grid"), QStringLiteral("grid")},
        {QStringLiteral("list"), QStringLiteral("list")},
        {QStringLiteral("box"), QStringLiteral("box")},
        {QStringLiteral("price"), QStringLiteral("tag")},
        // ── Shared controls ──
        {QStringLiteral("customer"), QStringLiteral("user")},
        {QStringLiteral("plus"), QStringLiteral("add")},
        {QStringLiteral("minus"), QStringLiteral("subtract")},
        {QStringLiteral("check"), QStringLiteral("checkmark")},
        {QStringLiteral("close"), QStringLiteral("close")},
        {QStringLiteral("chevronDown"), QStringLiteral("chevron--down")},
        {QStringLiteral("chevronLeft"), QStringLiteral("chevron--left")},
        // ── Devices ──
        {QStringLiteral("scale"), QStringLiteral("scales")},
        // ── Connectivity (components/ConnectionBadge.qml) ──
        // The badge is about whether SALES ARE REACHING THE SERVER, so the healthy and
        // degraded states are clouds: the thing being described is off this machine. The
        // broken shell-to-engine link is NOT a cloud — nothing has got as far as the network
        // — so it takes a signal glyph instead, and the two failures cannot be confused.
        {QStringLiteral("cloud"), QStringLiteral("cloud")},
        {QStringLiteral("cloudUpload"), QStringLiteral("cloud--upload")},
        {QStringLiteral("cloudOffline"), QStringLiteral("cloud--offline")},
        {QStringLiteral("signalOff"), QStringLiteral("connection-signal--off")},
    };
    return kTable;
}

constexpr int kDefaultPixelSize = 32;  // Carbon's own grid; the floor for a request with no size

}  // namespace

QString carbonStem(const QString& name) {
    return table().value(name);
}

QStringList iconNames() {
    QStringList out = table().keys();
    out.sort();
    return out;
}

QString resourcePath(const QString& name) {
    const QString stem = carbonStem(name);
    if (stem.isEmpty()) return {};
    // The QML module's resource root (RESOURCE_PREFIX /qt/qml + URI Blissmont.Shell), with the
    // vendored tree aliased under it so Icon.qml's own relative layout and this path agree.
    return QStringLiteral(":/qt/qml/Blissmont/Shell/icons/carbon/%1.svg").arg(stem);
}

QImage renderIcon(const QString& name, const QColor& color, int pixelSize) {
    const QString path = resourcePath(name);
    if (path.isEmpty()) {
        qCWarning(lcIcon) << "unknown icon name" << name << "- nothing will be drawn";
        return {};
    }
    QSvgRenderer renderer(path);
    if (!renderer.isValid()) {
        // The name is in the table but its SVG is not in the resources: a vendored file was
        // dropped, or the resource alias moved. Both are build-time faults, not runtime ones.
        qCWarning(lcIcon) << "icon" << name << "has no vendored SVG at" << path;
        return {};
    }

    const int px = pixelSize > 0 ? pixelSize : kDefaultPixelSize;
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&p);
        // Carbon ships solid black glyphs on transparency. SourceIn keeps the glyph's alpha —
        // antialiased edges included — and replaces its colour wholesale, which is why the
        // same SVG serves every theme colour without a second asset per colour.
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(img.rect(), color.isValid() ? color : QColor(Qt::black));
    }
    return img;
}

IconRequest parseIconRequest(const QString& id) {
    // id = "<name>/<colour-hex>". The colour is optional: a bare name yields an invalid colour
    // and the renderer falls back to black, which is only ever seen if a caller forgot one.
    const qsizetype slash = id.lastIndexOf(QLatin1Char('/'));
    IconRequest req;
    req.name = slash < 0 ? id : id.left(slash);
    const QString hex = slash < 0 ? QString() : id.mid(slash + 1);
    if (!hex.isEmpty()) {
        const QColor parsed(QLatin1Char('#') + hex);
        if (parsed.isValid()) {
            req.color = parsed;
        } else {
            qCWarning(lcIcon) << "icon" << req.name << "asked for unparsable colour" << hex;
        }
    }
    return req;
}

}  // namespace blissmont::view
