cmake_minimum_required(VERSION 3.22)
project(AuraFarmer VERSION 1.0.0 LANGUAGES C CXX)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE checkout")
if(JUCE_DIR)
    add_subdirectory("${JUCE_DIR}" juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.12 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()
juce_add_plugin(AuraFarmer COMPANY_NAME "polS Software" BUNDLE_ID software.pols.aurafarmer
    PLUGIN_MANUFACTURER_CODE PolS PLUGIN_CODE AuFm PRODUCT_NAME "Aura Farmer"
    FORMATS VST3 VST3_CATEGORIES Fx Reverb)
target_sources(AuraFarmer PRIVATE Plugin.cpp AuraEngine.h)
target_compile_features(AuraFarmer PRIVATE cxx_std_17)
target_compile_definitions(AuraFarmer PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(AuraFarmer PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
