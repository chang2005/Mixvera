cmake_minimum_required(VERSION 3.28)

project(Mixvera
    VERSION 0.9.1
    DESCRIPTION "Mixvera professional live production switcher"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

option(MIXVERA_BUILD_UI "Build the Qt Widgets frontend" ON)
option(MIXVERA_BUILD_TESTS "Build unit tests" ON)
option(MIXVERA_ENABLE_WEBSOCKET "Build the WebSocket control surface" ON)

add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)

add_library(mixvera_core STATIC
    src/mixvera/core/event_bus.cpp
    src/mixvera/core/service_container.cpp
    src/mixvera/core/json_document.cpp
    src/mixvera/core/application.cpp
    src/mixvera/core/domain_types.cpp
    src/mixvera/core/project.cpp
    src/mixvera/services/switcher_service.cpp
    src/mixvera/services/input_service.cpp
    src/mixvera/services/transition_service.cpp
    src/mixvera/services/audio_service.cpp
    src/mixvera/services/output_service.cpp
    src/mixvera/services/replay_service.cpp
    src/mixvera/services/device_service.cpp
    src/mixvera/control/control_server.cpp
)
target_include_directories(mixvera_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<INSTALL_INTERFACE:include>
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

add_library(mixvera_engine STATIC
    src/mixvera/engine/media_engine.cpp
)
target_compile_definitions(mixvera_engine PUBLIC MIXVERA_STUB_ENGINE=1)
target_include_directories(mixvera_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(mixvera_engine PUBLIC mixvera_core)

if(MIXVERA_BUILD_UI)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Multimedia ZlibPrivate
        SerialPort Qml Network)
    add_library(mixvera_ui STATIC
        src/mixvera/ui/main_window.cpp
        src/mixvera/ui/app_settings.cpp
        src/mixvera/ui/alert_overlay.cpp
        src/mixvera/ui/multicorder_dialog.cpp
        src/mixvera/ui/script_runner.cpp
        src/mixvera/ui/tally_service.cpp
        src/mixvera/ui/web_controller.cpp
        src/mixvera/ui/stage_view.cpp
        src/mixvera/ui/transition_bar.cpp
        src/mixvera/ui/scene_panel.cpp
        src/mixvera/ui/input_panel.cpp
        src/mixvera/ui/mixer_panel.cpp
        src/mixvera/ui/audio_dsp_panel.cpp
        src/mixvera/ui/multiview_window.cpp
        src/mixvera/ui/overlay_settings_dialog.cpp
        src/mixvera/ui/program_output_window.cpp
        src/mixvera/ui/status_bar.cpp
        src/mixvera/ui/theme.cpp
        src/mixvera/ui/add_input_dialog.cpp
        src/mixvera/ui/playlist_dialog.cpp
        src/mixvera/ui/recording_info_dialog.cpp
        src/mixvera/ui/settings_dialog.cpp
        src/mixvera/ui/stream_targets_dialog.cpp
        src/mixvera/ui/title_element_dialog.cpp
        src/mixvera/ui/media/source_providers.cpp
        src/mixvera/ui/media/live_providers.cpp
        src/mixvera/ui/media/ndi_runtime.cpp
        src/mixvera/ui/media/replay_buffer.cpp
        src/mixvera/ui/media/audio_monitor.cpp
        src/mixvera/ui/media/title_package.cpp
        src/mixvera/ui/media/title_effects.cpp
        src/mixvera/ui/media/qr_encoder.cpp
        src/mixvera/ui/media/chroma_key.cpp
        src/mixvera/ui/media/chroma_region.cpp
        src/mixvera/ui/media/input_effects.cpp
        src/mixvera/ui/media/compositor.cpp
        src/mixvera/ui/media/recorder.cpp
        src/mixvera/ui/media/encoder_probe.cpp
        src/mixvera/ui/media/stream_output.cpp
        src/mixvera/ui/media/stinger_transition.cpp
        src/mixvera/ui/media/visca_client.cpp
        src/mixvera/ui/media/telestrator.cpp
        src/mixvera/ui/media/data_binding.cpp
        src/mixvera/services/ptz_service.cpp
        src/mixvera/services/data_source_service.cpp
        src/mixvera/ui/ptz_dialog.cpp
        src/mixvera/ui/data_source_dialog.cpp
        src/mixvera/ui/media/audio_meter.cpp
        src/mixvera/ui/media/audio_dsp.cpp
        src/mixvera/ui/media/audio_engine.cpp
        src/mixvera/ui/media/media_audio.cpp
        src/mixvera/ui/platform/win_capture.cpp
    )
    target_link_libraries(mixvera_ui PUBLIC
        mixvera_core Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia Qt6::ZlibPrivate
        Qt6::SerialPort Qt6::Qml Qt6::Network)
    if(WIN32)
        target_link_libraries(mixvera_ui PRIVATE user32)
    endif()

    add_executable(Mixvera
        apps/mixvera/main.cpp
        resources/resources.qrc
        translations/translations.qrc
    )
    target_link_libraries(Mixvera PRIVATE mixvera_ui mixvera_engine Qt6::Widgets)
    target_compile_definitions(Mixvera PRIVATE MIXVERA_VERSION="${PROJECT_VERSION}")
    if(MINGW)
        # Link the MinGW runtime into the executable. The portable package then
        # does not depend on libgcc_s_seh-1.dll, libstdc++-6.dll and
        # libwinpthread-1.dll sitting beside it, which is the most common cause
        # of a "code execution cannot proceed" error on a clean machine.
        target_link_options(Mixvera PRIVATE -static-libgcc -static-libstdc++)
    endif()
endif()

if(MIXVERA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

install(DIRECTORY src/mixvera/ DESTINATION include/mixvera FILES_MATCHING PATTERN "*.hpp")