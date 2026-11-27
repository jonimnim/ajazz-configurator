cmake_minimum_required(VERSION 3.16)
project(AjazzConfigurator VERSION 0.1.0 LANGUAGES CXX)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)

set(CMAKE_AUTORCC ON)

add_executable(ajazz-configurator WIN32
    packaging/ajazz-configurator.qrc
    src/main.cpp
    src/main_window.cpp
    src/widgets/color_wheel.cpp
    src/widgets/key_tester.cpp
    src/widgets/macro_editor.cpp
    src/widgets/screen_editor.cpp
    src/widgets/preferences.cpp
    src/models/mk87/keyboard.cpp
    src/core/device_model.cpp
    src/core/single_instance.cpp
    src/core/autostart.cpp
    src/models/mk87/layout.cpp
    src/models/mk87/lighting_preview.cpp
    src/models/mk87/actions.cpp
    src/models/mk87/display.cpp
    src/models/mk87/demo_transport.cpp
)
target_compile_features(ajazz-configurator PRIVATE cxx_std_17)
target_include_directories(ajazz-configurator PRIVATE src)
target_link_libraries(ajazz-configurator PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network)
if(WIN32)
    enable_language(RC)
    target_include_directories(ajazz-configurator PRIVATE packaging)
    target_sources(ajazz-configurator PRIVATE src/platform/windows/hid.cpp packaging/ajazz-configurator.rc)
    target_link_libraries(ajazz-configurator PRIVATE setupapi hid)
    if(MSVC)
        target_compile_options(ajazz-configurator PRIVATE /utf-8 /W4)
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(ajazz-configurator PRIVATE src/platform/linux/hid.cpp)
    target_compile_options(ajazz-configurator PRIVATE -Wall -Wextra -Wpedantic)
else()
    message(FATAL_ERROR "Supported systems: Linux and Windows")
endif()

install(TARGETS ajazz-configurator RUNTIME DESTINATION bin)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(FILES packaging/ajazz-configurator.desktop DESTINATION share/applications)
    install(FILES packaging/icons/ajazz-configurator.png DESTINATION share/icons/hicolor/32x32/apps)
endif()

enable_testing()
add_test(NAME ajazz_configurator_core COMMAND ajazz-configurator --self-test)
add_test(NAME ajazz_configurator_receiver COMMAND ajazz-configurator --self-test-receiver)
