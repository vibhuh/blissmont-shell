# Carbon icons — vendored

These SVGs are copied **byte for byte** from [`@carbon/icons`] 11.94.0 (IBM Carbon Design
System), the 32×32 set. They are redistributed here under the Apache License 2.0; the
upstream licence text, including IBM's copyright line, is in `LICENSE` beside them and must
stay there.

[`@carbon/icons`]: https://www.npmjs.com/package/@carbon/icons

## What is here, and what is not

Only the icons the shell actually draws. The set is deliberately small: an icon that no
button binds is dead weight in the binary and one more thing to keep in step with upstream.
`tests/unit/CarbonIconsTest.cpp` fails if a name the shell binds has no file, so adding a
binding without adding its SVG is caught at `ctest`, not at the till.

## How they are drawn

Nothing imports an SVG directly. `qml/components/Icon.qml` is the ONE icon component; it
asks the `image://carbon/<name>/<rrggbb>` provider (`src/app/CarbonIconProvider.*`), which
renders through `src/view/CarbonIcons.*` and tints the result to the colour asked for. So
every icon takes its colour from a Theme token at the call site and follows the light/dark
palette with no second copy of the file.

`<name>` is the SHELL's name for the function, not Carbon's file name. The mapping — and
the reasoning for the ones that are not obvious — lives in one table in
`src/view/CarbonIcons.cpp`. Two worth repeating here, because they are the ones a future
change is most likely to get wrong:

* **void → `misuse--outline`**, not a dustbin. Voiding a bill cancels it; it does not throw
  anything away, and a bin reads as "delete this record", which is the opposite of what a
  voided bill is (it stays, marked void).
* **charge → `purchase`**, not a currency glyph. The button takes payment for a basket; a
  bare ₹ or $ names a currency, not the act.
* **the connectivity badge is clouds, except when it isn't.** `cloud`, `cloud--upload` and
  `cloud--offline` carry the three server-sync states, because what the badge reports is
  whether sales are getting OFF this machine. A broken shell-to-engine link gets
  `connection-signal--off` instead: nothing has reached the network at all, the fix is a
  different one, and a cashier must not have to read the colour to tell the two apart.

## Updating

Re-download the same version of the package, copy the files needed, and keep `LICENSE` in
step. Do not hand-edit an SVG: tinting is done at render time, so there is never a reason
to change a path or a fill here, and an edited file silently stops matching upstream.

## `../brand/`

Not Carbon, and not part of this set: `../brand/blissmont-symbol.svg` is the BlissMont mark
itself, vendored byte-identical to the file supplied (C2PA provenance metadata included).
It is the one asset here that is NOT monochrome — its sun arc is a fixed brand gold and only
its mountain follows the theme — so it does not go through `components/Icon.qml`'s tint at
all. See `src/view/BrandMark.cpp` for why, and `components/BrandMark.qml` to use it.
