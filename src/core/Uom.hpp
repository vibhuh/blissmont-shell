// core/Uom.hpp — unit-of-measure classification (pure, no Qt signals, no gRPC).
//
// The shell needs ONE thing from a UOM: is this item sold by WEIGHT? A weighed item
// is rung by putting it on the counter scale, not by typing a count, so the sale
// screen prompts for a reading instead of defaulting the quantity to 1.
//
// ── Why a code list and not a category ────────────────────────────────────────
// This is a STOPGAP, and deliberately a visible one. The authority for "this UOM is
// a mass unit" is the catalogue (units_of_measure has the category server-side); the
// terminal contract carries only a CODE — pos.v1.ProductCacheItem.uom_code is
// documented as "cbic_uqc_code when set ... else the UOM's free-form code, else ''".
// A free-form code means the set below can never be complete, so a tenant who types
// "kilo" into their UOM master gets a count prompt for a weighed item and the cashier
// rings 1.000 kg of tomatoes. The fix is a uom_category field projected onto
// terminal.v1.Product (see PosEngineBridge's ProductList arm); when it lands,
// isWeighedUom() becomes a field read and this list goes away. Until then the list is
// the shell's best guess and is documented as a guess — it must not quietly become
// the system of record.
#pragma once

#include <QString>

namespace blissmont::core {

// True when `code` names a unit of MASS, i.e. the item is sold by weight.
//
// Matching is case- and whitespace-insensitive and spans the three code systems a
// catalogue can hand us: UN/ECE Recommendation 20 (KGM, GRM, TNE — what the "KGM, GM"
// shorthand in the brief refers to), India's CBIC UQC codes (KGS, GMS, QTL, TON), and
// the free-form abbreviations a UOM master realistically holds (kg, g, mg, lb, oz).
//
// Empty, unknown, or a non-mass unit all return false: the caller then treats the item
// as counted. Fail-closed is the right default — a missing scale prompt is a cashier
// typing a quantity, while a spurious one is a scale dialog over a till with no scale.
[[nodiscard]] bool isWeighedUom(const QString& code);

// True when `code` names the GRAM itself (not merely a mass unit): the item's price is
// quoted per gram, so a reading in grams is already its quantity.
//
// This exists because terminal.v1.ScaleReading carries weight_grams_str and NOTHING ELSE —
// there is no unit on the wire. The engine resolves the DEVICE's unit at the port
// (scale.weight_unit) and publishes grams; nothing converts downstream of that, so what
// arrives is grams and only grams. A reading can be used as a line quantity verbatim
// only for a gram-priced item; for a kilogram-priced one the same digits are a thousandfold
// overcharge. Nothing in this shell converts either, deliberately — a weighed line's
// quantity semantics are explicitly unbuilt upstream, and the UI is the wrong place to
// invent them. This predicate is how the popup REFUSES the case it cannot bill, instead of
// guessing at it.
[[nodiscard]] bool isGramUom(const QString& code);

}  // namespace blissmont::core
