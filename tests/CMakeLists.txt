find_package(Qt6 REQUIRED COMPONENTS Test Qml Quick QuickControls2)

# No test may reach the driver, and with it the fans, of this computer.
set(RO_CONTROL_TEST_ENV
    "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Basic;RO_CONTROL_NVML_LIBRARY=/nonexistent"
)

add_library(fake_nvml MODULE fakenvml.cpp)
target_link_libraries(fake_nvml PRIVATE Qt6::Core)

function(ro_control_use_fake_nvml target_name)
    add_dependencies(${target_name} fake_nvml)
    target_compile_definitions(${target_name} PRIVATE
        FAKE_NVML_LIBRARY="$<TARGET_FILE:fake_nvml>"
    )
endfunction()

function(ro_control_configure_test target_name)
    target_include_directories(${target_name} PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/backend
    )
endfunction()

function(ro_control_register_test test_name)
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES
        ENVIRONMENT "${RO_CONTROL_TEST_ENV}"
        TIMEOUT 30
    )
endfunction()

# ─── Detector Tests ──────────────────────────────────────────────────────────
qt_add_executable(test_detector
    test_detector.cpp
)

ro_control_configure_test(test_detector)

target_link_libraries(test_detector PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_detector)

# ─── Updater/Version Parser Tests ────────────────────────────────────────────
qt_add_executable(test_updater
    test_updater.cpp
)

ro_control_configure_test(test_updater)

target_link_libraries(test_updater PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_updater)

# ─── NVIDIA Library Tests ────────────────────────────────────────────────────
qt_add_executable(test_nvml
    test_nvml.cpp
)

ro_control_configure_test(test_nvml)
ro_control_use_fake_nvml(test_nvml)

target_link_libraries(test_nvml PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_nvml)

# ─── NVIDIA GPU / Driver Branch Table Tests ─────────────────────────────────
qt_add_executable(test_nvidia_support
    test_nvidia_support.cpp
)

ro_control_configure_test(test_nvidia_support)

target_link_libraries(test_nvidia_support PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_nvidia_support)

# ─── Driver Transaction & Recovery Tests ────────────────────────────────────
qt_add_executable(test_driver_transaction
    test_driver_transaction.cpp
)

ro_control_configure_test(test_driver_transaction)

target_link_libraries(test_driver_transaction PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_driver_transaction)

# ─── Monitor Tests ───────────────────────────────────────────────────────────
qt_add_executable(test_monitor
    test_monitor.cpp
)

ro_control_configure_test(test_monitor)

target_link_libraries(test_monitor PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_monitor)

# ─── Process Monitor Tests ───────────────────────────────────────────────────
qt_add_executable(test_processmonitor
    test_processmonitor.cpp
)

ro_control_configure_test(test_processmonitor)

target_link_libraries(test_processmonitor PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_processmonitor)

# ─── Process Group Tests ─────────────────────────────────────────────────────
qt_add_executable(test_processgroups
    test_processgroups.cpp
)

ro_control_configure_test(test_processgroups)

target_link_libraries(test_processgroups PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_processgroups)

# ─── Disk Monitor Tests ─────────────────────────────────────────────────────
qt_add_executable(test_diskmonitor
    test_diskmonitor.cpp
)

ro_control_configure_test(test_diskmonitor)

target_link_libraries(test_diskmonitor PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_diskmonitor)

# ─── Network Monitor Tests ───────────────────────────────────────────────────
qt_add_executable(test_networkmonitor
    test_networkmonitor.cpp
)

ro_control_configure_test(test_networkmonitor)

target_link_libraries(test_networkmonitor PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_networkmonitor)

# ─── Fan Controller Tests ───────────────────────────────────────────────────
qt_add_executable(test_fan_controller
    test_fan_controller.cpp
)

ro_control_configure_test(test_fan_controller)
ro_control_use_fake_nvml(test_fan_controller)

target_link_libraries(test_fan_controller PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_fan_controller)

# ─── Preferences / Localization Tests ───────────────────────────────────────
qt_add_executable(test_preferences
    test_preferences.cpp
)

ro_control_configure_test(test_preferences)

target_link_libraries(test_preferences PRIVATE
    Qt6::Widgets
    Qt6::Qml
    Qt6::Test
    ro-control-backend
)

if(TARGET Qt6::lrelease)
    target_compile_definitions(test_preferences PRIVATE RO_CONTROL_TEST_TRANSLATIONS=1)
    qt_add_translations(test_preferences
        TS_FILES
            ${CMAKE_SOURCE_DIR}/i18n/ro-control_tr.ts
            ${CMAKE_SOURCE_DIR}/i18n/ro-control_de.ts
            ${CMAKE_SOURCE_DIR}/i18n/ro-control_en.ts
            ${CMAKE_SOURCE_DIR}/i18n/ro-control_es.ts
        QM_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        RESOURCE_PREFIX "/i18n"
    )
endif()

ro_control_register_test(test_preferences)

# ─── System Integration Tests ───────────────────────────────────────────────
qt_add_executable(test_system_integration
    test_system_integration.cpp
)

ro_control_configure_test(test_system_integration)

target_link_libraries(test_system_integration PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_system_integration)

# ─── Metadata Tests ──────────────────────────────────────────────────────────
qt_add_executable(test_metadata
    test_metadata.cpp
)

target_compile_definitions(test_metadata PRIVATE
    "RO_CONTROL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
    "RO_CONTROL_PROJECT_VERSION=\"${RO_CONTROL_VERSION}\""
)

target_link_libraries(test_metadata PRIVATE
    Qt6::Core
    Qt6::Test
)

ro_control_register_test(test_metadata)

# ─── CLI Tests ───────────────────────────────────────────────────────────────
qt_add_executable(test_cli
    test_cli.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/cli.cpp
)

ro_control_configure_test(test_cli)

target_link_libraries(test_cli PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_cli)

# ─── Driver Page QML Integration Tests ──────────────────────────────────────
qt_add_executable(test_driver_page
    test_driver_page.cpp
)

ro_control_configure_test(test_driver_page)

target_compile_definitions(test_driver_page PRIVATE
    "RO_CONTROL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
)

target_link_libraries(test_driver_page PRIVATE
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_driver_page)

# ─── Power Controller Tests ──────────────────────────────────────────────────
qt_add_executable(test_power_controller
    test_power_controller.cpp
)

ro_control_configure_test(test_power_controller)
ro_control_use_fake_nvml(test_power_controller)

target_link_libraries(test_power_controller PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_power_controller)

# ─── Health Guard Tests ──────────────────────────────────────────────────────
qt_add_executable(test_health_guard
    test_health_guard.cpp
)

ro_control_configure_test(test_health_guard)

target_link_libraries(test_health_guard PRIVATE
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_health_guard)

# ─── Main Window Tests ──────────────────────────────────────────────────────
qt_add_executable(test_main_window
    test_main_window.cpp
)

ro_control_configure_test(test_main_window)

target_link_libraries(test_main_window PRIVATE
    Qt6::Gui
    Qt6::Quick
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_main_window)

# ─── Control1 Owner Handover Tests (ROC-STAB-001) ───────────────────────────
qt_add_executable(test_control_owner_handover
    test_control_owner_handover.cpp
)
ro_control_configure_test(test_control_owner_handover)
target_link_libraries(test_control_owner_handover PRIVATE
    Qt6::DBus
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_control_owner_handover)

# ─── D-Bus Service Tests ─────────────────────────────────────────────────────
qt_add_executable(test_dbus_service
    test_dbus_service.cpp
)

ro_control_configure_test(test_dbus_service)
ro_control_use_fake_nvml(test_dbus_service)

target_link_libraries(test_dbus_service PRIVATE
    Qt6::DBus
    Qt6::Test
    ro-control-backend
)

ro_control_register_test(test_dbus_service)
# Measure timer cadence without competing CTest processes. The scenario that
# waits for the real 30 s production deadline runs as its own entry: the 60 s
# limit still applies to each entry, but that deliberate idle wait no longer
# consumes the budget of the 21 unrelated scenarios (ROC-STAB-001).
add_test(NAME test_dbus_service_deadline COMMAND test_dbus_service)
set_tests_properties(test_dbus_service PROPERTIES
    ENVIRONMENT "${RO_CONTROL_TEST_ENV};RO_CONTROL_DBUS_TEST_GROUP=main"
    TIMEOUT 60
    RUN_SERIAL TRUE
)
set_tests_properties(test_dbus_service_deadline PROPERTIES
    ENVIRONMENT "${RO_CONTROL_TEST_ENV};RO_CONTROL_DBUS_TEST_GROUP=deadline"
    TIMEOUT 60
    RUN_SERIAL TRUE
)

# ─── Sampling Pace Tests ─────────────────────────────────────────────────────
qt_add_executable(test_sampling_pace
    test_sampling_pace.cpp
)
ro_control_configure_test(test_sampling_pace)
ro_control_use_fake_nvml(test_sampling_pace)
target_link_libraries(test_sampling_pace PRIVATE
    Qt6::DBus
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_sampling_pace)
set_tests_properties(test_sampling_pace PROPERTIES
    TIMEOUT 120
    RUN_SERIAL TRUE
)

# Shared palette contrast and real keyboard interaction in Qt Quick controls.
find_package(Qt6 REQUIRED COMPONENTS QuickTest)
qt_add_executable(test_theme test_theme.cpp)
target_link_libraries(test_theme PRIVATE Qt6::QuickTest Qt6::QuickControls2)
target_compile_definitions(test_theme PRIVATE
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml"
)
ro_control_register_test(test_theme)
set_tests_properties(test_theme PROPERTIES
    ENVIRONMENT "${RO_CONTROL_TEST_ENV};QT_QUICK_BACKEND=software"
)

qt_add_executable(test_gui_instance test_gui_instance.cpp)
ro_control_configure_test(test_gui_instance)
target_link_libraries(test_gui_instance PRIVATE Qt6::Test ro-control-backend)
ro_control_register_test(test_gui_instance)

# ─── Services Provider & Model Tests ─────────────────────────────────────────
qt_add_executable(test_services
    test_services.cpp
)
ro_control_configure_test(test_services)
target_compile_definitions(test_services PRIVATE
    "RO_CONTROL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
)
target_link_libraries(test_services PRIVATE
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_services)

# ─── Journald Logs Provider & Model Tests ────────────────────────────────────
qt_add_executable(test_logs
    test_logs.cpp
)
ro_control_configure_test(test_logs)
target_compile_definitions(test_logs PRIVATE
    "RO_CONTROL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
)
target_link_libraries(test_logs PRIVATE
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_logs)

# ─── Telemetry & Performance Regression Tests ───────────────────────────────
qt_add_executable(test_performance
    test_performance.cpp
)
ro_control_configure_test(test_performance)
target_link_libraries(test_performance PRIVATE
    Qt6::DBus
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_performance)

# ─── Modular Architecture & Shared Provider Tests ───────────────────────────
qt_add_executable(test_architecture
    test_architecture.cpp
)
ro_control_configure_test(test_architecture)
target_link_libraries(test_architecture PRIVATE
    Qt6::DBus
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_architecture)

qt_add_executable(test_advanced_metrics test_advanced_metrics.cpp)
ro_control_configure_test(test_advanced_metrics)
target_link_libraries(test_advanced_metrics PRIVATE Qt6::Test ro-control-backend)
ro_control_register_test(test_advanced_metrics)

# ─── Universal Driver Center Tests (ROC-DRV-001) ────────────────────────────
qt_add_executable(test_driver_center test_driver_center.cpp)
ro_control_configure_test(test_driver_center)
target_compile_definitions(test_driver_center PRIVATE
    "RO_CONTROL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
)
target_link_libraries(test_driver_center PRIVATE
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_driver_center)

# ─── OEM Vendor Detection & Provider Tests (ROC-OEM-001) ────────────────────
qt_add_executable(test_oem_providers test_oem_providers.cpp)
ro_control_configure_test(test_oem_providers)
target_link_libraries(test_oem_providers PRIVATE
    Qt6::DBus
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_oem_providers)

# ─── RO-Kernel & Ecosystem Integration Tests (ROC-INT-002) ──────────────────
qt_add_executable(test_kernel_ecosystem
    test_kernel_ecosystem.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/cli.cpp
)
ro_control_configure_test(test_kernel_ecosystem)
target_compile_definitions(test_kernel_ecosystem PRIVATE
    "RO_CONTROL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
)
target_link_libraries(test_kernel_ecosystem PRIVATE
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_kernel_ecosystem)

# ─── Local AI Hardware & Runtime Tests (ROC-AI-001) ─────────────────────────
qt_add_executable(test_ai_runtime
    test_ai_runtime.cpp
    ${CMAKE_SOURCE_DIR}/src/cli/cli.cpp
)
ro_control_configure_test(test_ai_runtime)
target_compile_definitions(test_ai_runtime PRIVATE
    "RO_CONTROL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
)
target_link_libraries(test_ai_runtime PRIVATE
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_ai_runtime)

# ─── Sentinel IPC, Model Compatibility & Ro-Infra Tests (ROC-AI-002) ────────
qt_add_executable(test_sentinel_integration
    test_sentinel_integration.cpp
)
ro_control_configure_test(test_sentinel_integration)
target_link_libraries(test_sentinel_integration PRIVATE
    Qt6::Network
    Qt6::Test
    ro-control-backend
)
ro_control_register_test(test_sentinel_integration)

qt_add_executable(test_diagnostics test_diagnostics.cpp)
ro_control_configure_test(test_diagnostics)
target_link_libraries(test_diagnostics PRIVATE Qt6::Test ro-control-backend)
ro_control_register_test(test_diagnostics)

find_program(RO_CONTROL_DBUS_RUN_SESSION dbus-run-session)
if(RO_CONTROL_DBUS_RUN_SESSION)
    qt_add_executable(test_rostore_navigation test_rostore_navigation.cpp)
    ro_control_configure_test(test_rostore_navigation)
    target_link_libraries(test_rostore_navigation PRIVATE
        Qt6::Test Qt6::DBus Qt6::Concurrent ro-control-backend)
    add_test(NAME test_rostore_navigation COMMAND "${RO_CONTROL_DBUS_RUN_SESSION}"
        -- $<TARGET_FILE:test_rostore_navigation>)
    set(navigation_fixture_data "${CMAKE_CURRENT_BINARY_DIR}/navigation-fixture")
    file(GENERATE
        OUTPUT "${navigation_fixture_data}/dbus-1/services/org.projectro.RoStore.service"
        CONTENT "[D-BUS Service]\nName=org.projectro.RoStore\nExec=\"$<TARGET_FILE:test_rostore_navigation>\" --fixture\n")
    set_tests_properties(test_rostore_navigation PROPERTIES
        ENVIRONMENT "XDG_DATA_HOME=${navigation_fixture_data}"
        TIMEOUT 30)
endif()
