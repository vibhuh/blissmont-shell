#include "core/Uom.hpp"

#include <QSet>
#include <QString>

namespace blissmont::core {
namespace {

// The mass-unit code set. Upper-cased, trimmed, and deliberately generous across the
// three systems a catalogue can use (see the header on why this is a stopgap):
//
//   UN/ECE Rec 20 : KGM (kilogram) · HGM (hectogram) · DJ/DG — not used · GRM (gram)
//                   MGM (milligram) · TNE (tonne) · LBR (pound) · ONZ (ounce)
//   CBIC UQC      : KGS (kilograms) · GMS (grams) · QTL (quintal) · TON (tonnes)
//   Free-form     : KG · G · MG · GM · GRAM(S) · KILO(S) · LB · LBS · OZ · T? — see below
//
// Bare "T" is NOT here: it is ambiguous (tonne, but also a free-form "tin"/"tube" in
// real UOM masters), and a wrong hit opens a scale dialog on a counted item. Bare "G"
// IS here — no other unit system uses it, so the collision risk is nil.
const QSet<QString>& massCodes() {
    static const QSet<QString> codes = {
        // UN/ECE Recommendation 20
        QStringLiteral("KGM"), QStringLiteral("HGM"), QStringLiteral("GRM"),
        QStringLiteral("MGM"), QStringLiteral("DTN"), QStringLiteral("TNE"),
        QStringLiteral("LBR"), QStringLiteral("ONZ"),
        // CBIC UQC
        QStringLiteral("KGS"), QStringLiteral("GMS"), QStringLiteral("QTL"),
        QStringLiteral("TON"),
        // Free-form abbreviations a UOM master realistically holds
        QStringLiteral("KG"), QStringLiteral("G"), QStringLiteral("MG"),
        QStringLiteral("GM"), QStringLiteral("GRAM"), QStringLiteral("GRAMS"),
        QStringLiteral("KILO"), QStringLiteral("KILOS"), QStringLiteral("KILOGRAM"),
        QStringLiteral("KILOGRAMS"), QStringLiteral("LB"), QStringLiteral("LBS"),
        QStringLiteral("OZ"), QStringLiteral("POUND"), QStringLiteral("POUNDS"),
        QStringLiteral("TONNE"), QStringLiteral("TONNES"), QStringLiteral("QUINTAL"),
    };
    return codes;
}

}  // namespace

bool isWeighedUom(const QString& code) {
    const QString normalized = code.trimmed().toUpper();
    if (normalized.isEmpty()) return false;   // no UOM set — treat as counted
    return massCodes().contains(normalized);
}

bool isGramUom(const QString& code) {
    static const QSet<QString> grams = {
        QStringLiteral("GRM"),   // UN/ECE Rec 20
        QStringLiteral("GMS"),   // CBIC UQC
        QStringLiteral("G"), QStringLiteral("GM"),
        QStringLiteral("GRAM"), QStringLiteral("GRAMS"),
    };
    const QString normalized = code.trimmed().toUpper();
    if (normalized.isEmpty()) return false;   // unknown unit is not a known-gram unit
    return grams.contains(normalized);
}

}  // namespace blissmont::core
