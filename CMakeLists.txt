cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal macOS architectures")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment target")
endif()

project(VoxPaint VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MINGW)
    add_compile_options(-Wa,-mbig-obj)
endif()

# Ensure JUCE's VST3 helper & module info support VoxPaint's fixed legacy VST3 component CID
# across fresh CI clones (Windows MSVC CRLF & macOS Universal LF) as well as local builds.
set(VP_JUCE_MODINFO "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_audio_plugin_client/VST3/juce_VST3ModuleInfo.h")
if(EXISTS "${VP_JUCE_MODINFO}")
    file(READ "${VP_JUCE_MODINFO}" VP_MODINFO_TXT)
    string(FIND "${VP_MODINFO_TXT}" "JUCE_VST3_CUSTOM_COMPONENT_HEX" VP_HAS_CUSTOM_HEX)
    if(VP_HAS_CUSTOM_HEX EQUAL -1)
        string(REPLACE
            "    return VST3Interface::jucePluginId (JucePlugin_ManufacturerCode, JucePlugin_PluginCode, interfaceType);"
            "   #ifdef JUCE_VST3_CUSTOM_COMPONENT_HEX\n    if (interfaceType == VST3Interface::Type::component)\n    {\n        #define JUCE_VST3_HEX_STR2(x) #x\n        #define JUCE_VST3_HEX_STR(x) JUCE_VST3_HEX_STR2(x)\n        return VST3Interface::hexStringToId (JUCE_VST3_HEX_STR (JUCE_VST3_CUSTOM_COMPONENT_HEX));\n        #undef JUCE_VST3_HEX_STR\n        #undef JUCE_VST3_HEX_STR2\n    }\n   #endif\n    return VST3Interface::jucePluginId (JucePlugin_ManufacturerCode, JucePlugin_PluginCode, interfaceType);"
            VP_MODINFO_TXT "${VP_MODINFO_TXT}")
        string(FIND "${VP_MODINFO_TXT}" "JUCE_VST3_CUSTOM_COMPONENT_HEX" VP_PATCHED_HEX)
        if(VP_PATCHED_HEX EQUAL -1)
            message(FATAL_ERROR "Failed to patch getVST3InterfaceId in ${VP_JUCE_MODINFO}")
        endif()
        file(WRITE "${VP_JUCE_MODINFO}" "${VP_MODINFO_TXT}")
    endif()
endif()

add_subdirectory(JUCE)

juce_add_plugin(VoxPaint
    COMPANY_NAME "Team Audio Wave"
    COMPANY_WEBSITE "https://t.me/AudioWavePro"
    COMPANY_EMAIL "audiowave@localhost"
    BUNDLE_ID "com.TeamAudioWave.VoxPaint"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Awav
    PLUGIN_CODE Vxpt
    FORMATS VST3 AU Standalone
    VST3_CATEGORIES "Fx" "Modulation" "Pitch Shift" "Reverb"
    AU_MAIN_TYPE "kAudioUnitType_Effect"
    PRODUCT_NAME "VoxPaint"
)

target_sources(VoxPaint PRIVATE
    src/VoxPaintProcessor.cpp
    src/VoxPaintEditor.cpp
)

if(WIN32)
    set(VP_VST3_COMPONENT_HEX "50584F564941544E594F534849303031")
else()
    set(VP_VST3_COMPONENT_HEX "564F585041494E54594F534849303031")
endif()

target_compile_definitions(VoxPaint PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PER_PREF=0
    DONT_SET_USING_JUCE_NAMESPACE=1
    JUCE_VST3_CUSTOM_COMPONENT_HEX=${VP_VST3_COMPONENT_HEX}
)

target_link_libraries(VoxPaint
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(MINGW)
    set(VP_MINGW_WINLIBS
        winmm wininet ws2_32 version shlwapi advapi32 ole32 oleaut32 uuid
        imm32 comctl32 comdlg32 shell32 gdi32 user32 rpcrt4 d2d1 dwrite
        dxgi d3d11 dcomp dwmapi dbghelp sapi ksguid ksuser opengl32)
    target_link_libraries(VoxPaint PRIVATE ${VP_MINGW_WINLIBS})
    target_link_options(VoxPaint PRIVATE -static -static-libgcc -static-libstdc++)
    foreach(fmt IN ITEMS VST3 Standalone)
        if(TARGET VoxPaint_${fmt})
            target_link_libraries(VoxPaint_${fmt} PRIVATE ${VP_MINGW_WINLIBS})
            target_link_options(VoxPaint_${fmt} PRIVATE -s -static -static-libgcc -static-libstdc++)
        endif()
    endforeach()
endif()

# Headless Self-Test + Screenshot Harness
juce_add_console_app(VoxPaintTest PRODUCT_NAME "VoxPaintTest")

target_sources(VoxPaintTest PRIVATE
    tests/VoxPaintTest.cpp
    src/VoxPaintProcessor.cpp
    src/VoxPaintEditor.cpp
)

target_compile_definitions(VoxPaintTest PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STANDALONE_APPLICATION=1
    JUCE_PLUGINHOST_VST3=1
    $<$<BOOL:${APPLE}>:JUCE_PLUGINHOST_AU=1>
    DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(VoxPaintTest
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

if(MINGW)
    target_link_libraries(VoxPaintTest PRIVATE ${VP_MINGW_WINLIBS})
    target_link_options(VoxPaintTest PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# Cross-Platform Studio Installer GUI (macOS Install VoxPaint.app + Windows test build)
juce_add_binary_data(VoxPaintInstallerAssets SOURCES
    installer_mac/assets/audiowave_orb.png
    installer_mac/assets/bg_0.jpg
    installer_mac/assets/bg_1.jpg
    installer_mac/assets/bg_2.jpg
)

juce_add_gui_app(VoxPaintMacInstaller
    PRODUCT_NAME "Install VoxPaint"
    COMPANY_NAME "Team Audio Wave"
    COMPANY_WEBSITE "https://t.me/AudioWavePro"
    BUNDLE_ID "com.TeamAudioWave.VoxPaintInstaller"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/installer_mac/assets/audiowave_orb.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/installer_mac/assets/audiowave_orb.png"
)

target_sources(VoxPaintMacInstaller PRIVATE
    installer_mac/MacInstallerMain.cpp
)

target_compile_definitions(VoxPaintMacInstaller PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STANDALONE_APPLICATION=1
    DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(VoxPaintMacInstaller
    PRIVATE
        VoxPaintInstallerAssets
        juce::juce_gui_basics
        juce::juce_core
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

if(MINGW)
    target_link_libraries(VoxPaintMacInstaller PRIVATE ${VP_MINGW_WINLIBS})
    target_link_options(VoxPaintMacInstaller PRIVATE -static -static-libgcc -static-libstdc++)
endif()
