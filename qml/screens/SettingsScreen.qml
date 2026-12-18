pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Blissmont.Shell

// screens/SettingsScreen.qml — device settings as a FULL PAGE (contracts v1.32.0).
//
// It replaces panels/SettingsPanel.qml, which put this on the right-hand panel beside the
// bill. The panel is the right home for tools used DURING a sale — History, Payout, Cash-in,
// Calculator — because each of those has to be read against the bill and the customer in
// view. Settings is the opposite case on both counts: it is opened rarely, between sales,
// and what it configures has to be PROVED on screen — a live weight off the scale, a test
// print off the printer — which a 380px column beside a bill cannot show.
//
// It is hosted on BillingScreen's EXISTING full-screen layer (`screen.workflow`, z 200), the
// same host as the EOD and shift workflows, rather than a second full-screen mechanism: one
// host means one z-order, one unload rule, and one place the sale screen's focus is restored
// from.
//
// WHAT IS EDITABLE HERE AND WHY. Everything above the last divider is DEVICE-LOCAL — the
// theme, the printer, the scale. Those legitimately differ between two tills of one company,
// they live in the engine's own store, and they apply immediately. Everything below it is
// company configuration, resolved server-side and relayed read-only; it is shown as fact, not
// as a dead control.
//
// WHO VALIDATES. The engine does, and only the engine. Every scale field goes to it verbatim
// and comes back refused with a reason (commandRejected) or accepted as the EFFECTIVE
// configuration. A second validator here would be a second opinion about what a serial port
// accepts, written where the port cannot be seen — see CLAUDE.md §26 on two names for one job.
// So this screen checks nothing and claims nothing: it sends, and it reports what came back.
Item {
    id: root

    signal closed()
    signal notify(string message)

    // ── The scale form's working copy ────────────────────────────────────────────
    // Edited locally and sent whole on Save, rather than a command per keystroke. Typing a
    // baud rate one digit at a time would otherwise restart the reader on 9, 96, 960 — three
    // configurations that are not the one being typed, two of which cannot open the port.
    //
    // Seeded from ConfigService.scaleSettings, which is the EFFECTIVE configuration the
    // engine's reader is running on, in the same key set setScaleConfig writes. Read and
    // write are the one shape, so the form cannot show a setting under one name and send it
    // under another.
    property var form: ({})
    property bool formDirty: false
    // What the live panel is about to describe. Set on Save and cleared when the engine
    // answers, so "saving…" cannot be mistaken for "saved".
    property bool saving: false

    // Ports as the engine enumerated them, and whether that enumeration has happened at all.
    // portsError and portsLoaded are separate on purpose: "this till has no serial ports" and
    // "I could not look" must not render as the same empty list — one is a till to plug a
    // scale into, the other is a fault to report. (See the empty-state rule in
    // PosEngineBridge::devicePortsListed.)
    property var serialPorts: []
    property var printerDevices: []
    property string portsError: ""
    property bool portsLoaded: false

    // The Athira is the scale this product ships against, so its parameters are one click
    // rather than nine fields. "Custom" is not a separate mode to switch into — it is simply
    // what the form reads as when it does not match this.
    readonly property var athira: ({
        baudRate: 9600, dataBits: 8, parity: "none", stopBits: 1,
        terminator: "\\n\\r", weightPattern: "  {weight}\\n\\r",
        weightUnit: "kg", stabilityMode: "repeat_count", stabilityRepeatCount: 5
    })

    // Terminator presets as NAMES, not escape strings. A cashier or an installer is choosing
    // "the scale ends each reading with a line feed then a carriage return", and `\n\r` is a
    // programmer's way of writing that. The escape form is still what travels on the wire and
    // is still shown under Advanced, so an unlisted framing stays expressible.
    readonly property var terminatorPresets: [
        { label: qsTr("LF CR  (line feed, carriage return)"), value: "\\n\\r" },
        { label: qsTr("CR LF  (carriage return, line feed)"), value: "\\r\\n" },
        { label: qsTr("CR  (carriage return)"),               value: "\\r" },
        { label: qsTr("LF  (line feed)"),                     value: "\\n" }
    ]

    function yesNo(b) { return b ? qsTr("Yes") : qsTr("No") }

    function reseedForm() {
        var s = ConfigService.scaleSettings
        root.form = {
            enabled: s.enabled === true,
            device: s.device || "",
            baudRate: s.baudRate || 0,
            dataBits: s.dataBits || 0,
            parity: s.parity || "",
            stopBits: s.stopBits || 0,
            terminator: s.terminator || "",
            weightPattern: s.weightPattern || "",
            weightUnit: s.weightUnit || "",
            stabilityMode: s.stabilityMode || "",
            stabilityRepeatCount: s.stabilityRepeatCount || 0
        }
        root.formDirty = false
    }

    function setField(key, value) {
        var f = root.form
        if (f[key] === value) return
        f[key] = value
        root.form = f          // reassign: QML does not notify on in-place property writes
        root.formDirty = true
    }

    function applyAthira() {
        var f = root.form
        for (var k in root.athira) f[k] = root.athira[k]
        root.form = f
        root.formDirty = true
    }

    // True when every Athira parameter matches — the framing fields included, since a wrong
    // terminator on otherwise-Athira settings is exactly the state that must NOT read as "the
    // Athira profile is selected".
    readonly property bool isAthira: {
        for (var k in root.athira) {
            if (root.form[k] !== root.athira[k]) return false
        }
        return true
    }

    function saveScale() {
        root.saving = true
        PosEngineBridge.setScaleConfig(root.form)
    }

    focus: true
    Component.onCompleted: {
        root.forceActiveFocus()
        root.reseedForm()
        // Enumerate once on open, so the port picker has something in it before anyone
        // reaches for Refresh.
        PosEngineBridge.listDevicePorts()
    }

    Keys.onEscapePressed: (e) => { root.closed(); e.accepted = true }

    Connections {
        target: ConfigService
        // The engine re-publishes the whole config after it applies a change, so this is the
        // one place the form learns what was ACCEPTED. Re-seeding from it (rather than
        // trusting what was typed) is what makes the form show the effective configuration,
        // including the defaults the engine filled in for fields left blank.
        function onChanged() {
            if (root.saving || !root.formDirty) root.reseedForm()
            root.saving = false
        }
    }

    Connections {
        target: PosEngineBridge
        function onDevicePortsListed(serialPorts, printerDevices, error) {
            root.serialPorts = serialPorts
            root.printerDevices = printerDevices
            root.portsError = error
            root.portsLoaded = true
        }
        function onCommandRejected(code, message) {
            if (code === "INVALID_SCALE_CONFIG" || code === "SCALE_NOT_SUPPORTED" ||
                code === "PRINTER_TRANSPORT_DISABLED" || code === "DEVICE_PORTS_UNAVAILABLE") {
                // The engine's own words, verbatim: they name the field and the accepted
                // values, which "invalid settings" would not — and the person reading it is
                // the one who typed the value.
                root.saving = false
                root.notify(message)
            }
        }
    }

    // Opaque full-screen backdrop — this is a screen, not a translucent overlay.
    Rectangle { anchors.fill: parent; color: Theme.bg }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spaceXl
        spacing: Theme.gap

        // ── Heading ──────────────────────────────────────────────────────────────
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.gap
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: qsTr("Settings")
                    color: Theme.text; font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontTotal; font.bold: true
                }
                Text {
                    text: ConfigService.registerName !== ""
                          ? qsTr("This till · %1").arg(ConfigService.registerName)
                          : qsTr("This till")
                    color: Theme.textMuted; font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                }
            }
            Button {
                text: qsTr("Close")
                onClicked: root.closed()
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: body.implicitHeight
            ScrollBar.vertical: ThinScrollBar {}

            ColumnLayout {
                id: body
                width: parent.width
                spacing: Theme.spaceXl

                // ── Appearance ───────────────────────────────────────────────────
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceMd
                    Text {
                        text: qsTr("Appearance")
                        color: Theme.text; font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMedium; font.bold: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Theme")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        Button {
                            text: Theme.isDark ? qsTr("Dark — switch to Light")
                                               : qsTr("Light — switch to Dark")
                            onClicked: Theme.toggle()
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.divider }

                // ── Printer ──────────────────────────────────────────────────────
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceMd
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.unit
                        Text {
                            text: qsTr("Printer")
                            color: Theme.text; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontMedium; font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: !ConfigService.printerEnabled
                            text: qsTr("— no printer configured on this till")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                    // Shown as unavailable rather than hidden, and rather than offered: the
                    // engine on a till with no print transport REFUSES a device change
                    // (PRINTER_TRANSPORT_DISABLED), so controls here would read as applied
                    // and would not be. Honest beats tidy.
                    Text {
                        Layout.fillWidth: true
                        visible: !ConfigService.printerEnabled
                        text: qsTr("Receipts are logged, not printed. A printer is enabled in this till's installed configuration (printer.enabled), not from this screen.")
                        color: Theme.textMuted; font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.WordWrap
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        visible: ConfigService.printerEnabled
                        columns: 2
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.spaceMd

                        Text {
                            text: qsTr("Paper width")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        ComboBox {
                            id: paperWidth
                            model: [58, 80, 104]
                            // The engine reports 0 until it has a width; show nothing selected
                            // rather than implying a width the printer may not be set to.
                            currentIndex: model.indexOf(ConfigService.paperWidthMm)
                            onActivated: PosEngineBridge.setDeviceConfig(model[currentIndex], false, false)
                        }

                        Text {
                            text: qsTr("Auto-print receipt")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        Switch {
                            checked: ConfigService.autoPrintReceipt
                            onToggled: PosEngineBridge.setDeviceConfig(0, true, checked)
                        }

                        Text {
                            text: qsTr("Copies")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        ComboBox {
                            model: [1, 2]
                            currentIndex: ConfigService.copies <= 1 ? 0 : 1
                            onActivated: PosEngineBridge.setDeviceConfig(0, false, false, model[currentIndex])
                        }

                        Text {
                            text: qsTr("Device")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        RowLayout {
                            spacing: Theme.unit
                            ComboBox {
                                id: printerPicker
                                Layout.preferredWidth: 260
                                model: root.printerDevices
                                currentIndex: root.printerDevices.indexOf(ConfigService.printerDevice)
                                // A path is only applied on activation, never on a model
                                // refresh: re-enumerating ports must not silently repoint a
                                // working printer because the list came back in a new order.
                                onActivated: PosEngineBridge.setDeviceConfig(0, false, false, 0, model[currentIndex])
                            }
                            Text {
                                visible: root.portsLoaded && root.printerDevices.length === 0
                                text: root.portsError !== ""
                                      ? qsTr("could not look")
                                      : qsTr("none found — current: %1").arg(
                                            ConfigService.printerDevice !== "" ? ConfigService.printerDevice : qsTr("unset"))
                                color: Theme.textMuted; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                            }
                        }

                        Text {
                            text: qsTr("Test print")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        Button {
                            text: qsTr("Print test page")
                            onClicked: PosEngineBridge.printTestPage()
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.divider }

                // ── Weighing scale ───────────────────────────────────────────────
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceMd

                    Text {
                        text: qsTr("Weighing scale")
                        color: Theme.text; font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMedium; font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Applies to this till only. Changes take effect immediately — no restart.")
                        color: Theme.textMuted; font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.WordWrap
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.spaceMd

                        Text {
                            text: qsTr("Enabled")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        RowLayout {
                            spacing: Theme.unit
                            Switch {
                                id: scaleEnabled
                                checked: root.form.enabled === true
                                onToggled: root.setField("enabled", checked)
                            }
                            Text {
                                text: qsTr("Weighed items prompt for a reading on this till")
                                color: Theme.textMuted; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                            }
                        }

                        Text {
                            text: qsTr("Port")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        RowLayout {
                            spacing: Theme.unit
                            ComboBox {
                                id: portPicker
                                Layout.preferredWidth: 320
                                model: root.serialPorts
                                textRole: "label"
                                // The model rows are {device, description}; the label adds the
                                // description so two identical-looking adapters can be told
                                // apart. An installer cannot pick between /dev/ttyUSB0 and
                                // /dev/ttyUSB1 from the paths alone.
                                delegate: ItemDelegate {
                                    required property var modelData
                                    width: portPicker.width
                                    text: modelData.description !== ""
                                          ? modelData.device + "   " + modelData.description
                                          : modelData.device
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontBody
                                }
                                displayText: root.form.device !== "" ? root.form.device : qsTr("none selected")
                                onActivated: root.setField("device", root.serialPorts[currentIndex].device)
                            }
                            Button {
                                text: qsTr("Refresh")
                                onClicked: PosEngineBridge.listDevicePorts()
                            }
                            Text {
                                visible: root.portsLoaded && root.serialPorts.length === 0
                                // "could not look" is deliberately a different sentence from
                                // "none found": one asks the operator to plug the scale in,
                                // the other is a fault on this box and nothing the operator
                                // does to the cable will change it.
                                text: root.portsError !== ""
                                      ? qsTr("could not look: %1").arg(root.portsError)
                                      : qsTr("no serial ports found — is the scale plugged in?")
                                color: root.portsError !== "" ? Theme.warn : Theme.textMuted
                                font.family: Theme.fontFamily; font.pixelSize: Theme.fontSmall
                            }
                        }

                        Text {
                            text: qsTr("Profile")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        RowLayout {
                            spacing: Theme.unit
                            Button {
                                text: qsTr("Athira (default)")
                                enabled: !root.isAthira
                                onClicked: root.applyAthira()
                            }
                            Text {
                                text: root.isAthira ? qsTr("Athira (default)") : qsTr("Custom")
                                color: Theme.text; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                            }
                        }
                    }

                    // ── Advanced (collapsed) ─────────────────────────────────────
                    // Collapsed because the Profile button above is the answer for the scale
                    // this product ships with, and nine serial parameters on an open page
                    // invite being changed by someone who is only looking for the switch.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.unit
                        Button {
                            id: advancedToggle
                            property bool open: false
                            text: open ? qsTr("Advanced ▾") : qsTr("Advanced ▸")
                            flat: true
                            onClicked: open = !open
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: !advancedToggle.open
                            text: qsTr("%1 baud · %2%3%4 · %5")
                                  .arg(root.form.baudRate || 0)
                                  .arg(root.form.dataBits || 0)
                                  .arg((root.form.parity || "").charAt(0).toUpperCase())
                                  .arg(root.form.stopBits || 0)
                                  .arg(root.form.weightUnit || "")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        visible: advancedToggle.open
                        columns: 2
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.spaceMd

                        Text {
                            text: qsTr("Baud rate")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        ComboBox {
                            Layout.preferredWidth: 160
                            model: [1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200]
                            currentIndex: model.indexOf(root.form.baudRate)
                            onActivated: root.setField("baudRate", model[currentIndex])
                        }

                        Text {
                            text: qsTr("Data bits")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        ComboBox {
                            Layout.preferredWidth: 160
                            model: [5, 6, 7, 8]
                            currentIndex: model.indexOf(root.form.dataBits)
                            onActivated: root.setField("dataBits", model[currentIndex])
                        }

                        Text {
                            text: qsTr("Parity")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        ComboBox {
                            Layout.preferredWidth: 160
                            model: ["none", "even", "odd"]
                            currentIndex: model.indexOf(root.form.parity)
                            onActivated: root.setField("parity", model[currentIndex])
                        }

                        Text {
                            text: qsTr("Stop bits")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        ComboBox {
                            Layout.preferredWidth: 160
                            model: [1, 2]
                            currentIndex: model.indexOf(root.form.stopBits)
                            onActivated: root.setField("stopBits", model[currentIndex])
                        }

                        Text {
                            text: qsTr("Weight unit")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        RowLayout {
                            spacing: Theme.unit
                            ComboBox {
                                Layout.preferredWidth: 160
                                model: ["kg", "g"]
                                currentIndex: model.indexOf(root.form.weightUnit)
                                onActivated: root.setField("weightUnit", model[currentIndex])
                            }
                            Text {
                                // Named because this is the one setting whose being wrong
                                // LOOKS like a working scale: every reading arrives, settled,
                                // and off by a factor of a thousand.
                                text: qsTr("the unit the scale itself sends")
                                color: Theme.textMuted; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                            }
                        }

                        Text {
                            text: qsTr("Terminator")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        RowLayout {
                            spacing: Theme.unit
                            ComboBox {
                                id: terminatorPicker
                                Layout.preferredWidth: 280
                                model: root.terminatorPresets
                                textRole: "label"
                                currentIndex: {
                                    for (var i = 0; i < root.terminatorPresets.length; i++) {
                                        if (root.terminatorPresets[i].value === root.form.terminator) return i
                                    }
                                    return -1
                                }
                                displayText: currentIndex >= 0 ? root.terminatorPresets[currentIndex].label
                                                               : qsTr("Custom: %1").arg(root.form.terminator || "")
                                onActivated: root.setField("terminator", root.terminatorPresets[currentIndex].value)
                            }
                            Text {
                                text: qsTr("how each reading ends")
                                color: Theme.textMuted; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                            }
                        }

                        Text {
                            text: qsTr("Weight pattern")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        TextField {
                            Layout.preferredWidth: 320
                            text: root.form.weightPattern || ""
                            font.family: Theme.monoFamily
                            font.pixelSize: Theme.fontBody
                            // onEditingFinished, not onTextChanged: a pattern half-typed is a
                            // pattern that matches nothing, and the form is sent on Save.
                            onEditingFinished: root.setField("weightPattern", text)
                        }

                        Text {
                            text: qsTr("Stability")
                            color: Theme.textMuted; font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        RowLayout {
                            spacing: Theme.unit
                            ComboBox {
                                Layout.preferredWidth: 200
                                model: ["repeat_count", "hardware_flag"]
                                currentIndex: model.indexOf(root.form.stabilityMode)
                                onActivated: root.setField("stabilityMode", model[currentIndex])
                            }
                            SpinBox {
                                // Only meaningful for repeat_count — a scale that reports its
                                // own settled flag is not counting anything.
                                visible: root.form.stabilityMode === "repeat_count"
                                from: 1; to: 20
                                value: root.form.stabilityRepeatCount || 1
                                onValueModified: root.setField("stabilityRepeatCount", value)
                            }
                            Text {
                                visible: root.form.stabilityMode === "repeat_count"
                                text: qsTr("identical readings before Stable")
                                color: Theme.textMuted; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.unit
                        Button {
                            text: root.saving ? qsTr("Saving…") : qsTr("Save scale settings")
                            enabled: root.formDirty && !root.saving
                            onClicked: root.saveScale()
                        }
                        Button {
                            text: qsTr("Discard changes")
                            visible: root.formDirty
                            flat: true
                            onClicked: root.reseedForm()
                        }
                        Item { Layout.fillWidth: true }
                    }

                    // ── Live reading ─────────────────────────────────────────────
                    // The proof. Every setting above is a claim about a cable and a serial
                    // frame; this is where the claim is checked, on the same screen that made
                    // it, by putting something on the pan. Without it, a scale is configured
                    // by editing a file as root and finding out at the next sale.
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: liveCol.implicitHeight + 2 * Theme.pad
                        color: Theme.surface
                        border.color: Theme.border
                        border.width: 1
                        radius: Theme.radius

                        ColumnLayout {
                            id: liveCol
                            anchors.fill: parent
                            anchors.margins: Theme.pad
                            spacing: Theme.unit

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.gap
                                Text {
                                    text: qsTr("Live reading")
                                    color: Theme.textMuted; font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSmall
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: PosEngineBridge.scaleConnected ? qsTr("Connected") : qsTr("Not connected")
                                    color: PosEngineBridge.scaleConnected ? Theme.ok : Theme.textMuted
                                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontSmall
                                }
                                Text {
                                    visible: PosEngineBridge.scaleConnected
                                    text: PosEngineBridge.scaleStable ? qsTr("Stable") : qsTr("Settling…")
                                    color: PosEngineBridge.scaleStable ? Theme.ok : Theme.warn
                                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontSmall
                                }
                            }

                            // Grams in the mono face with a flat "g" label — the same
                            // convention ScaleWeightPopup uses, and for the same reason: "g"
                            // is the only unit the wire carries, so rendering it as kg here
                            // and as g at the pan would be two readings of one scale.
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.unit
                                Text {
                                    text: PosEngineBridge.scaleConnected && PosEngineBridge.scaleWeightGrams !== ""
                                          ? PosEngineBridge.scaleWeightGrams : "—"
                                    color: Theme.text; font.family: Theme.monoFamily
                                    font.pixelSize: Theme.fontTotal
                                }
                                Text {
                                    Layout.alignment: Qt.AlignBottom
                                    Layout.bottomMargin: Theme.spaceXs
                                    visible: PosEngineBridge.scaleConnected && PosEngineBridge.scaleWeightGrams !== ""
                                    text: qsTr("g")
                                    color: Theme.textMuted; font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontBody
                                }
                                Item { Layout.fillWidth: true }
                            }

                            // The engine's diagnosis, when there is one. Shown here rather than
                            // only in its log, which is the whole reason the field exists: a
                            // wrong terminator used to be a silently blank panel and a line in
                            // a file nobody at a counter can read.
                            Text {
                                Layout.fillWidth: true
                                visible: PosEngineBridge.scaleError !== ""
                                text: PosEngineBridge.scaleError
                                color: Theme.warn; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: PosEngineBridge.scaleRemedy !== ""
                                text: PosEngineBridge.scaleRemedy
                                color: Theme.textMuted; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                                wrapMode: Text.WordWrap
                            }
                            // Keyed on the APPLIED setting, never on the form. Every other
                            // line in this panel reports what the engine is actually doing,
                            // and this one is a statement about the till, not about the
                            // edit in progress: bound to root.form it appeared the instant
                            // the switch was flicked, so the panel read "Connected ·
                            // Stable · 92 g" and "The scale is switched off on this till"
                            // at the same time, which is two answers to one question.
                            Text {
                                Layout.fillWidth: true
                                visible: !ConfigService.scaleEnabled
                                text: qsTr("The scale is switched off on this till.")
                                color: Theme.textMuted; font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSmall
                            }
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

                // ── Terminal configuration (read-only) ───────────────────────────
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceMd
                    Text {
                        text: qsTr("Terminal configuration")
                        color: Theme.text; font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontMedium; font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Resolved by the server for this terminal. Shown here as fact — company configuration is managed in the back office, not on the till.")
                        color: Theme.textMuted; font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.WordWrap
                    }

                    GridLayout {
                        id: cfgGrid
                        Layout.fillWidth: true
                        columns: 4
                        columnSpacing: Theme.spaceXl
                        rowSpacing: Theme.unit

                        component Key: Text {
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        component Val: Text {
                            Layout.fillWidth: true
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            elide: Text.ElideRight
                        }

                        Key { text: qsTr("Config loaded") }
                        Val { text: root.yesNo(ConfigService.loaded) }
                        Key { text: qsTr("Store") }
                        Val { text: ConfigService.storeName }
                        Key { text: qsTr("Currency") }
                        Val { text: ConfigService.currencySymbol }
                        Key { text: qsTr("Tender complete") }
                        Val { text: ConfigService.tenderCompleteMode }
                        Key { text: qsTr("Discounts") }
                        Val { text: root.yesNo(ConfigService.allowDiscounts) }
                        Key { text: qsTr("Returns") }
                        Val { text: root.yesNo(ConfigService.allowReturns) }
                        Key { text: qsTr("Blind return") }
                        Val { text: root.yesNo(ConfigService.allowBlindReturn) }
                        Key { text: qsTr("Refund tender") }
                        Val { text: ConfigService.refundTenderMode }
                        Key { text: qsTr("Partial return") }
                        Val { text: root.yesNo(ConfigService.allowPartialReturn) }
                        Key { text: qsTr("Payouts") }
                        Val { text: root.yesNo(ConfigService.payoutEnabled) }
                        Key { text: qsTr("Held-cart expiry") }
                        Val { text: ConfigService.heldCartExpiry !== "" ? ConfigService.heldCartExpiry : qsTr("end of day") }
                        Key { text: qsTr("Payment methods") }
                        Val { text: ConfigService.enabledPaymentMethods.length.toString() }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: {
                            var scope = ConfigService.layoutScope;
                            var at = ConfigService.fetchedAt;
                            if (!scope && !at) return qsTr("Receipt layout: not synced");
                            var scopeText = scope === "terminal" ? qsTr("Terminal") :
                                            scope === "store"    ? qsTr("Store")    :
                                            scope === "company"  ? qsTr("Company")  : qsTr("Default");
                            return qsTr("Receipt layout: %1 · synced %2").arg(scopeText).arg(at);
                        }
                        color: Theme.textMuted; font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }
                }
            }
        }
    }
}
