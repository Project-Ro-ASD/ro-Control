find_package(Qt6 REQUIRED COMPONENTS Core Qml Quick QuickControls2)
include(GNUInstallDirs)

add_executable(ro-control-preview main.cpp)
target_link_libraries(ro-control-preview PRIVATE
    Qt6::Core Qt6::Qml Qt6::Quick Qt6::QuickControls2)
qt_add_resources(ro-control-preview preview_ui
    PREFIX /preview
    FILES Preview.qml
)

install(TARGETS ro-control-preview RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES io.github.projectroasd.rocontrol.preview.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
