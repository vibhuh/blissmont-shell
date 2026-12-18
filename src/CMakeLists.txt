# src/CMakeLists.txt — generated stubs, libshell (logic), and the GUI app.

# ── Generated proto/gRPC stubs (build output, gitignored) ─────────────────────
set(CONTRACTS_PROTO_ROOT ${CMAKE_SOURCE_DIR}/third_party/blissmont-contracts/proto)
blissmont_add_proto_library(shell_proto
  IMPORT_DIR ${CONTRACTS_PROTO_ROOT}
  OUT_DIR    ${CMAKE_SOURCE_DIR}/src/proto
  PROTOS     ${CONTRACTS_PROTO_ROOT}/terminal/v1/terminal.proto)

# ── libshell — the testability keystone (spec §2) ─────────────────────────────
# core + bridge + models + viewmodels + services compile into ONE static lib that
# both the GUI app and the unit tests link. Logic is tested with NO display, NO QML.
# It is a QML module (qt_add_qml_module) so the C++ types register for the QML layer;
# tests instantiate those same C++ classes directly and ignore QML entirely.
qt_add_library(shell STATIC
  core/Money.cpp            core/Money.hpp
  core/Format.cpp           core/Format.hpp
  core/Uom.cpp              core/Uom.hpp
  core/Result.hpp
  bridge/PosEngineBridge.cpp        bridge/PosEngineBridge.hpp
  models/CartLineModel.cpp          models/CartLineModel.hpp
  models/CartSummary.cpp            models/CartSummary.hpp
  models/TenderListModel.cpp        models/TenderListModel.hpp
  models/ReturnLineModel.cpp        models/ReturnLineModel.hpp
  models/HistoryListModel.cpp       models/HistoryListModel.hpp
  models/BillDetailModel.cpp        models/BillDetailModel.hpp
  models/HeldCartModel.cpp          models/HeldCartModel.hpp
  models/OperatorModel.cpp          models/OperatorModel.hpp
  viewmodels/BillingViewModel.cpp   viewmodels/BillingViewModel.hpp
  viewmodels/LookupController.cpp   viewmodels/LookupController.hpp
  viewmodels/TenderViewModel.cpp    viewmodels/TenderViewModel.hpp
  viewmodels/ReturnViewModel.cpp    viewmodels/ReturnViewModel.hpp
  viewmodels/HistoryViewModel.cpp   viewmodels/HistoryViewModel.hpp
  viewmodels/SuspendResumeViewModel.cpp  viewmodels/SuspendResumeViewModel.hpp
  viewmodels/PayoutViewModel.cpp    viewmodels/PayoutViewModel.hpp
  services/ConnectionService.cpp    services/ConnectionService.hpp
  services/ConfigService.cpp        services/ConfigService.hpp
  services/FormatService.cpp        services/FormatService.hpp
  services/EngineTarget.cpp         services/EngineTarget.hpp
  services/AuditService.cpp         services/AuditService.hpp
  view/CarbonIcons.cpp              view/CarbonIcons.hpp
  view/BrandMark.cpp                view/BrandMark.hpp
)

# The Qt-generated <module>_qmltyperegistrations.cpp includes each QML_ELEMENT type's
# header by BARE BASENAME under an __has_include guard (e.g. <PosEngineBridge.hpp>),
# not by its path relative to src/. Our headers live in subdirs (bridge/, services/,
# viewmodels/, models/), so those guards only resolve if the containing dirs are on
# the include path. Add them, or the includes silently drop and the registered types
# are undeclared in the generated TU.
target_include_directories(shell PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/core
  ${CMAKE_CURRENT_SOURCE_DIR}/bridge
  ${CMAKE_CURRENT_SOURCE_DIR}/models
  ${CMAKE_CURRENT_SOURCE_DIR}/viewmodels
  ${CMAKE_CURRENT_SOURCE_DIR}/services
  ${CMAKE_CURRENT_SOURCE_DIR}/view)
# Gui + Svg are for view/CarbonIconProvider: QSvgRenderer rasterises the vendored IBM Carbon
# glyphs into a QImage and QPainter tints them. Both are headless — no QGuiApplication, no
# display — which is what keeps the provider (and so the whole icon vocabulary) unit-testable
# in the same suite as the money and cart logic.
target_link_libraries(shell
  PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Svg
    shell_proto)

# The QML sources live under <root>/qml, a sibling of this src/ dir. Qt derives a
# resource alias from each file's path relative to the target's source dir; for files
# outside it that relative path contains "..", which is invalid in a resource — Qt 6.8
# errors unless QT_RESOURCE_ALIAS is set. Map each file to its path relative to qml/.
set(SHELL_QML_FILES
  Main.qml
  screens/BillingScreen.qml
  screens/SettingsScreen.qml
  workflows/EodWorkflow.qml
  workflows/BeginDayWorkflow.qml
  workflows/ShiftCloseWorkflow.qml
  panels/ItemPanel.qml
  panels/ProductSearchPanel.qml
  panels/BillDiscountPanel.qml
  panels/CustomerSearchPanel.qml
  panels/TenderPanel.qml
  panels/ReturnPanel.qml
  panels/HistoryPanel.qml
  panels/SuspendPanel.qml
  panels/PayoutPanel.qml
  panels/SundryPanel.qml
  panels/CashInPanel.qml
  panels/CalculatorPanel.qml
  components/LookupKeys.qml
  components/Icon.qml
  components/ListRow.qml
  components/PinPad.qml
  components/BillTable.qml
  components/ThinScrollBar.qml
  components/StatusLine.qml
  components/BrandMark.qml
  components/ConnectionBadge.qml
  components/ExitGuard.qml
  components/TopBar.qml
  components/ActionBar.qml
  components/TasksMenu.qml
  components/SaleCompleteOverlay.qml
  components/SupervisorAuthDialog.qml
  components/ScaleWeightPopup.qml
  components/TotalsBlock.qml
  components/CustomerBlock.qml
  theme/Theme.qml
  theme/Palette.qml)
foreach(_qml ${SHELL_QML_FILES})
  set_source_files_properties(${CMAKE_SOURCE_DIR}/qml/${_qml}
    PROPERTIES QT_RESOURCE_ALIAS ${_qml})
endforeach()

# ── Vendored IBM Carbon icons (Apache-2.0) ────────────────────────────────────
# Only the glyphs this shell draws, byte-identical to the @carbon/icons package, with the
# upstream LICENSE beside them. They ship as module RESOURCES (not QML_FILES) and keep the
# same relative layout as qml/, so the path components/Icon.qml resolves and the one
# src/view/CarbonIconProvider builds agree by construction.
# Both the Carbon glyph set and the single brand mark. Globbed, so vendoring a file is
# copying it in — there is no second list to forget.
file(GLOB SHELL_ICON_SVGS RELATIVE ${CMAKE_SOURCE_DIR}/qml
  ${CMAKE_SOURCE_DIR}/qml/icons/carbon/*.svg
  ${CMAKE_SOURCE_DIR}/qml/icons/brand/*.svg)
set(SHELL_ICON_RESOURCES "")
foreach(_svg ${SHELL_ICON_SVGS})
  set_source_files_properties(${CMAKE_SOURCE_DIR}/qml/${_svg}
    PROPERTIES QT_RESOURCE_ALIAS ${_svg})
  list(APPEND SHELL_ICON_RESOURCES ${CMAKE_SOURCE_DIR}/qml/${_svg})
endforeach()
if(NOT SHELL_ICON_RESOURCES)
  message(FATAL_ERROR "No Carbon icon SVGs found under qml/icons/carbon — components/Icon.qml "
                      "would render nothing at all.")
endif()

# Theme.qml is a `pragma Singleton` — tell the QML module system so it registers as one.
set_source_files_properties(${CMAKE_SOURCE_DIR}/qml/theme/Theme.qml
  PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(shell
  URI Blissmont.Shell
  VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  # The module's on-disk output has to MIRROR its URI (<build>/Blissmont/Shell), or Qt warns at
  # configure time that "tooling such as qmllint may not work correctly" — and it means it: with
  # the default (<build>/src) qmllint could not import Blissmont.Shell at all, so every type the
  # module defines read as unresolved and every C++ property as missing. That turned the lint
  # output into ~130 warnings about nothing, which is how a real one hides in it (the
  # config-staleness badge binding to a non-property went unnoticed for exactly that reason).
  OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/Blissmont/Shell
  QML_FILES
    ${CMAKE_SOURCE_DIR}/qml/Main.qml
    ${CMAKE_SOURCE_DIR}/qml/screens/BillingScreen.qml
    ${CMAKE_SOURCE_DIR}/qml/screens/SettingsScreen.qml
    ${CMAKE_SOURCE_DIR}/qml/workflows/EodWorkflow.qml
    ${CMAKE_SOURCE_DIR}/qml/workflows/BeginDayWorkflow.qml
    ${CMAKE_SOURCE_DIR}/qml/workflows/ShiftCloseWorkflow.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/ItemPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/ProductSearchPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/BillDiscountPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/CustomerSearchPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/TenderPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/ReturnPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/HistoryPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/SuspendPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/PayoutPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/SundryPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/CashInPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/panels/CalculatorPanel.qml
    ${CMAKE_SOURCE_DIR}/qml/components/LookupKeys.qml
    ${CMAKE_SOURCE_DIR}/qml/components/Icon.qml
    ${CMAKE_SOURCE_DIR}/qml/components/ListRow.qml
    ${CMAKE_SOURCE_DIR}/qml/components/PinPad.qml
    ${CMAKE_SOURCE_DIR}/qml/components/BillTable.qml
    ${CMAKE_SOURCE_DIR}/qml/components/ThinScrollBar.qml
    ${CMAKE_SOURCE_DIR}/qml/components/StatusLine.qml
    ${CMAKE_SOURCE_DIR}/qml/components/BrandMark.qml
    ${CMAKE_SOURCE_DIR}/qml/components/ConnectionBadge.qml
    ${CMAKE_SOURCE_DIR}/qml/components/ExitGuard.qml
    ${CMAKE_SOURCE_DIR}/qml/components/TopBar.qml
    ${CMAKE_SOURCE_DIR}/qml/components/ActionBar.qml
    ${CMAKE_SOURCE_DIR}/qml/components/TasksMenu.qml
    ${CMAKE_SOURCE_DIR}/qml/components/SaleCompleteOverlay.qml
    ${CMAKE_SOURCE_DIR}/qml/components/SupervisorAuthDialog.qml
    ${CMAKE_SOURCE_DIR}/qml/components/ScaleWeightPopup.qml
    ${CMAKE_SOURCE_DIR}/qml/components/TotalsBlock.qml
    ${CMAKE_SOURCE_DIR}/qml/components/CustomerBlock.qml
    ${CMAKE_SOURCE_DIR}/qml/theme/Theme.qml
    ${CMAKE_SOURCE_DIR}/qml/theme/Palette.qml
  RESOURCES
    ${SHELL_ICON_RESOURCES}
)

# ── GUI application ───────────────────────────────────────────────────────────
qt_add_executable(blissmont-shell
  app/main.cpp
  app/CarbonIconProvider.cpp  app/CarbonIconProvider.hpp
  app/BrandMarkProvider.cpp   app/BrandMarkProvider.hpp)
target_link_libraries(blissmont-shell
  PRIVATE
    shell
    shellplugin            # QML plugin generated by qt_add_qml_module(shell)
    Qt6::Gui
    Qt6::Quick
    Qt6::QuickControls2)

set_target_properties(blissmont-shell PROPERTIES
  WIN32_EXECUTABLE ON
  MACOSX_BUNDLE ON)
