cmake_minimum_required(VERSION 3.20)
project(plasmaspan VERSION 1.8.0 LANGUAGES CXX)

include(GNUInstallDirs)

set(PLASMASPAN_APP_ID "io.github.kstorbakken.plasmaspan")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# necessary for JetBrain Fleet
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS
        Core
        DBus
        Gui
        Network
        Widgets)

qt_standard_project_setup()

find_package(KF6ConfigWidgets REQUIRED)
find_package(KF6Config REQUIRED)

# Compile application code once and share it with both regression executables.
add_library(plasmaspan_core STATIC
        src/mainwindow.cpp
        src/mainwindow.ui
        src/screensitem.cpp
        src/graphicsview.cpp
        src/centeredtextitem.cpp
        src/resizableimageitem.cpp
        src/outputservice.cpp
        src/wallpaperpreview.cpp
        src/batchsplitter.cpp
        src/appsettings.cpp
        src/settingsdialog.cpp
        src/setlibrary.cpp
        src/collections.cpp
        src/onlineprovider.cpp
        src/galleryproviders.cpp
        src/wallhaven.cpp
        src/wallhavenprovider.cpp
        src/clipboardimage.cpp
        src/onlinegallery.cpp
        src/onlinedialog.cpp
        src/setlibrarydialog.cpp
        src/wallpapersetlist.cpp
        src/slideshow.cpp
        src/slideshowdialog.cpp
        src/monitorlayout.cpp
        src/monitorsdialog.cpp
)

target_include_directories(plasmaspan_core PUBLIC src)
target_link_libraries(plasmaspan_core PUBLIC
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Network
        Qt6::Widgets
        KF6::ConfigWidgets
        KF6::ConfigCore
)
qt_add_resources(plasmaspan_core app_icon
        PREFIX "/images"
        BASE assets
        FILES assets/icon.svg
)
qt_add_resources(plasmaspan_core lockscreen_wallpaper
        PREFIX "/lockscreen-wallpaper"
        BASE assets/lockscreen-wallpaper
        FILES
        assets/lockscreen-wallpaper/contents/config/main.xml
        assets/lockscreen-wallpaper/contents/ui/ScreenWallpaper.qml
        assets/lockscreen-wallpaper/contents/ui/main.qml
        assets/lockscreen-wallpaper/metadata.json
)

qt_add_executable(plasmaspan src/main.cpp)
target_link_libraries(plasmaspan PRIVATE plasmaspan_core)

target_compile_definitions(plasmaspan PRIVATE
        PLASMASPAN_APP_ID="${PLASMASPAN_APP_ID}"
        PLASMASPAN_VERSION="${PROJECT_VERSION}")

install(TARGETS plasmaspan RUNTIME DESTINATION bin)

# Install metadata
install(FILES assets/icon.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME ${PLASMASPAN_APP_ID}.svg)

install(FILES assets/metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
    RENAME ${PLASMASPAN_APP_ID}.metainfo.xml)

install(FILES assets/plasmaspan.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
    RENAME ${PLASMASPAN_APP_ID}.desktop)

# Native release packages. Keep this metadata here so local CPack builds and
# release CI produce the same artifacts.
set(CPACK_PACKAGE_NAME "plasmaspan")
set(CPACK_PACKAGE_VENDOR "PlasmaSpan contributors")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "Split and span a wallpaper across multiple screens on KDE Plasma")
set(CPACK_PACKAGE_HOMEPAGE_URL
    "https://github.com/kstorbakken/plasmaspan")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_CONTACT
    "PlasmaSpan contributors <kstorbakken@users.noreply.github.com>")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_FILE_NAME
    "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CMAKE_SYSTEM_PROCESSOR}")

set(CPACK_DEBIAN_PACKAGE_CONFLICTS "wallpaper-splitter")
set(CPACK_DEBIAN_PACKAGE_REPLACES "wallpaper-splitter")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-image-formats-plugins, qt6-svg-plugins | libqt6svg6, qt6-wayland")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

set(CPACK_RPM_PACKAGE_OBSOLETES "wallpaper-splitter")
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-only")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Multimedia")
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
set(CPACK_RPM_PACKAGE_REQUIRES "qt6-qtimageformats, qt6-qtsvg, qt6-qtwayland")
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)

include(CPack)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test Qml Quick)

    foreach(test_name IN ITEMS splitimage slideshow collections)
        qt_add_executable(${test_name}_test tests/${test_name}_test.cpp)
        target_link_libraries(${test_name}_test PRIVATE plasmaspan_core Qt6::Test)
        # Keep the application available for targeted test builds.
        add_dependencies(${test_name}_test plasmaspan)
        add_test(NAME ${test_name}_test COMMAND ${test_name}_test)
        set_tests_properties(${test_name}_test PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-config/${test_name}")
    endforeach()
    target_link_libraries(splitimage_test PRIVATE Qt6::Qml Qt6::Quick)

    # Keep Show Desktop requests isolated from the user's window manager.
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)
        qt_add_executable(desktoppreview_test tests/desktoppreview_test.cpp)
        target_link_libraries(desktoppreview_test PRIVATE plasmaspan_core Qt6::Test)
        add_test(NAME desktoppreview_test COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:desktoppreview_test>)
        set_tests_properties(desktoppreview_test PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen;WALLPAPER_TEST_PRIVATE_BUS=1")
    endif()
endif()
