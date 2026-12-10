cmake_minimum_required(VERSION 3.22)

# No Mac: gera um app universal (Apple Silicon + Intel) compatível com macOS 11+
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Versão mínima do macOS")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

# Windows: runtime do C++ embutido no .exe (não precisa instalar o "Visual C++ Redistributable")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(MixAoVivo VERSION 0.3.12 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# JUCE: usa a cópia local em external/JUCE; se não existir, baixa automaticamente
# ---------------------------------------------------------------------------
set(MAV_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE" CACHE PATH "Pasta do JUCE")
if(EXISTS "${MAV_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${MAV_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.8
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# App
# ---------------------------------------------------------------------------
juce_add_gui_app(MixAoVivo
    PRODUCT_NAME "Mix Ao Vivo"
    COMPANY_NAME "Mix Ao Vivo"
    BUNDLE_ID "com.mixaovivo.app"
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "O Mix Ao Vivo precisa acessar as entradas de áudio da sua interface/mesa para processar os racks de plugins.")

juce_add_binary_data(MixAoVivoData SOURCES Resources/profiles.json)

target_sources(MixAoVivo PRIVATE
    Source/Main.cpp
    Source/Engine/RackEngine.cpp
    Source/Engine/PluginCatalog.cpp
    Source/Engine/AuInfo.cpp
    Source/Common/ScreenGrab.cpp
    Source/Show/Show.cpp
    Source/Profiles/ConsoleProfile.cpp
    Source/Profiles/AutoRouter.cpp
    Source/Remote/ConsoleRemote.cpp
    Source/UI/MainComponent.cpp
    Source/UI/Panels.cpp
    Source/UI/RackStrip.cpp
    Source/UI/OverviewPage.cpp
    Source/UI/RackPage.cpp
    Source/UI/ShowPage.cpp
    Source/UI/PatchPage.cpp
    Source/UI/SetupPage.cpp)

target_include_directories(MixAoVivo PRIVATE Source)

target_compile_definitions(MixAoVivo PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:MixAoVivo,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:MixAoVivo,JUCE_VERSION>"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=0
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_MP3AUDIOFORMAT=0)

if(APPLE)
    target_compile_definitions(MixAoVivo PRIVATE JUCE_PLUGINHOST_AU=1)
    target_sources(MixAoVivo PRIVATE Source/Common/MacHelper.mm)   # ajudantes fora do Dock
    target_sources(MixAoVivo PRIVATE Source/Common/ScreenGrab.mm)  # miniaturas dos plugins
endif()

if(MSVC)
    target_compile_options(MixAoVivo PRIVATE /utf-8)
endif()

# ---------------------------------------------------------------------------
# ASIO (Windows): coloque o ASIO SDK da Steinberg em external/asiosdk
# ---------------------------------------------------------------------------
set(MAV_ASIO_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/asiosdk" CACHE PATH "Pasta do ASIO SDK")
if(WIN32)
    if(EXISTS "${MAV_ASIO_SDK_DIR}/common/iasiodrv.h")
        target_compile_definitions(MixAoVivo PRIVATE JUCE_ASIO=1)
        target_include_directories(MixAoVivo PRIVATE "${MAV_ASIO_SDK_DIR}/common")
        message(STATUS "Mix Ao Vivo: ASIO ATIVADO (${MAV_ASIO_SDK_DIR})")
    else()
        message(WARNING "Mix Ao Vivo: ASIO SDK não encontrado em ${MAV_ASIO_SDK_DIR}. "
                        "O app vai compilar só com WASAPI. Veja o README para ativar o ASIO.")
    endif()
endif()

target_link_libraries(MixAoVivo
    PRIVATE
        MixAoVivoData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_osc
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Instalador do Windows: build\Instalador\MixAoVivo-Setup-<versão>.exe
# (um instalador próprio, sem programas extras: o app vai compactado dentro dele)
# ---------------------------------------------------------------------------
if(WIN32)
    juce_add_gui_app(MixAoVivoSetup
        PRODUCT_NAME "Instalador Mix Ao Vivo"
        COMPANY_NAME "Mix Ao Vivo"
        VERSION ${PROJECT_VERSION}
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png")

    juce_add_binary_data(MixAoVivoSetupData HEADER_NAME SetupData.h NAMESPACE SetupData
        SOURCES Resources/icon.png)

    target_sources(MixAoVivoSetup PRIVATE Installer/Setup.cpp Installer/WinUtil.cpp)
    target_include_directories(MixAoVivoSetup PRIVATE Source)
    target_compile_definitions(MixAoVivoSetup PRIVATE
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:MixAoVivoSetup,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:MixAoVivoSetup,JUCE_VERSION>"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=0)
    target_compile_options(MixAoVivoSetup PRIVATE /utf-8)
    target_link_libraries(MixAoVivoSetup
        PRIVATE MixAoVivoSetupData juce::juce_gui_basics
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    set(MAV_SETUP_OUT "${CMAKE_BINARY_DIR}/Instalador/MixAoVivo-Setup-${PROJECT_VERSION}.exe")
    add_custom_command(OUTPUT "${MAV_SETUP_OUT}"
        COMMAND "$<TARGET_FILE:MixAoVivoSetup>" --pack "--app=$<TARGET_FILE:MixAoVivo>" "--out=${MAV_SETUP_OUT}"
        DEPENDS MixAoVivoSetup MixAoVivo
        COMMENT "Montando o instalador ${MAV_SETUP_OUT}"
        VERBATIM)
    add_custom_target(MixAoVivoInstaller ALL DEPENDS "${MAV_SETUP_OUT}")
endif()
