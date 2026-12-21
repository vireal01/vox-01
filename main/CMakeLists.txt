option(VOX_PICO_BENCHMARK "Build the fixed-phrase PicoTTS benchmark" OFF)
if(VOX_PICO_BENCHMARK)
    idf_component_register(
        SRCS "experiments/pico_benchmark.cpp" "audio/speech_synthesizer.cpp" "transport/wav_serial.cpp"
        PRIV_INCLUDE_DIRS "."
        PRIV_REQUIRES esp_driver_uart esp_driver_usb_serial_jtag esp_timer freertos heap log mbedtls picotts vfs
    )
    idf_component_get_property(pico_dir picotts COMPONENT_DIR)
    target_include_directories(${COMPONENT_LIB} SYSTEM PRIVATE "${pico_dir}/pico/lib")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_PICO_BENCHMARK=1)
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=pico_putTextUtf8")
    return()
endif()

option(VOX_VOICE_PRESETS "Build the PicoTTS preset experiment" OFF)

if(VOX_VOICE_PRESETS)
    if(NOT CONFIG_PICOTTS_LANGUAGE_EN_US OR NOT CONFIG_PICOTTS_RESOURCE_MODE_EMBED)
        message(FATAL_ERROR "The preset experiment requires the embedded PicoTTS US English voice")
    endif()
    idf_component_register(
        SRCS "experiments/voice_presets.cpp" "audio/speech_synthesizer.cpp" "transport/wav_serial.cpp"
        PRIV_INCLUDE_DIRS "."
        PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_uart esp_driver_usb_serial_jtag
                      esp_timer freertos heap log mbedtls picotts vfs
    )
    return()
endif()

set(VOX_CMU_BANK "" CACHE FILEPATH "Generated CMU ARCTIC diphone bank")
set(VOX_TTS_TOOLS_DIR "" CACHE PATH "Pinned TinyTTSTools checkout for the voice experiment")
set(VOX_TINYTTS_DIR "" CACHE PATH "Pinned TinyTTS checkout for the voice experiment")
option(VOX_DIPHONE "Build the experimental TinyTTSTools Diphone voice" OFF)
option(VOX_DIPHONE_BENCHMARK "Log a fixed-phrase Diphone benchmark at startup" OFF)
if(VOX_DIPHONE AND NOT VOX_TTS_TOOLS_DIR)
    message(FATAL_ERROR "VOX_DIPHONE requires VOX_TTS_TOOLS_DIR")
endif()
if(VOX_DIPHONE_BENCHMARK AND NOT VOX_DIPHONE)
    message(FATAL_ERROR "VOX_DIPHONE_BENCHMARK requires VOX_DIPHONE")
endif()

set(voice_experiment_sources "")
function(check_voice_checkout path expected)
    execute_process(COMMAND git -C "${path}" rev-parse HEAD
                    RESULT_VARIABLE status OUTPUT_VARIABLE revision
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT status EQUAL 0 OR NOT revision STREQUAL expected)
        message(FATAL_ERROR "Voice experiment checkout must be at ${expected}: ${path}")
    endif()
endfunction()
if(VOX_TTS_TOOLS_DIR)
    if(NOT EXISTS "${VOX_TTS_TOOLS_DIR}/src/TinyTTSTools/Vocoder/PSOLAVocoder.h")
        message(FATAL_ERROR "VOX_TTS_TOOLS_DIR must point to a TinyTTSTools checkout")
    endif()
    check_voice_checkout("${VOX_TTS_TOOLS_DIR}" "99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1")
    set(voice_experiment_sources "audio/experiment_tools.cpp"
        "audio/phoneme_sequence.cpp" "audio/rhythm_scheduler.cpp" "audio/duration_profile.cpp")
endif()

# Keep the OLED/phrase path compact; the experimental profile is close to the
# fixed factory app partition and these translation units now include the
# character viseme renderer and timing metadata.
if(NOT CMAKE_SCRIPT_MODE_FILE)
    set_source_files_properties("main.cpp" "display/menu_screen.cpp" "display/sh1106.cpp"
                                PROPERTIES COMPILE_OPTIONS "-Os")
endif()

if(VOX_TINYTTS_DIR)
    if(NOT EXISTS "${VOX_TINYTTS_DIR}/src/TinyTTS.h")
        message(FATAL_ERROR "VOX_TINYTTS_DIR must point to a TinyTTS checkout")
    endif()
    check_voice_checkout("${VOX_TINYTTS_DIR}" "7ee9c5bd74fc6108fca3e57c6a3acd036c759dc7")
    list(APPEND voice_experiment_sources "audio/experiment_tiny.cpp")
endif()

if(VOX_TTS_TOOLS_DIR AND VOX_TINYTTS_DIR)
    list(APPEND voice_experiment_sources "audio/experiment_engine.cpp")
endif()

if(VOX_TTS_TOOLS_DIR)
    # PSOLA/Formant are CPU-heavy host libraries. Keep their translation unit
    # optimized even when the rest of the firmware uses a debug config.
    set_source_files_properties("audio/experiment_tools.cpp" "audio/phoneme_sequence.cpp"
                                PROPERTIES COMPILE_OPTIONS "-Os;-fexceptions;-Wno-error=comment")
endif()

if(VOX_DIPHONE)
    list(APPEND voice_experiment_sources "audio/experiment_diphone.cpp")
    set_source_files_properties("audio/experiment_diphone.cpp"
                                PROPERTIES COMPILE_OPTIONS "-Os;-fexceptions;-Wno-error=comment")
    # Keep the pin clean and compile the same decoder patch as Voice Lab.
    set(diphone_patch "${CMAKE_CURRENT_LIST_DIR}/audio/diphone-adpcm-cache.patch")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${diphone_patch}")
    set(vox_tools_src "${CMAKE_CURRENT_BINARY_DIR}/tinyttstools-src")
    file(COPY "${VOX_TTS_TOOLS_DIR}/src/" DESTINATION "${vox_tools_src}")
    configure_file("${VOX_TTS_TOOLS_DIR}/src/TinyTTSTools/SoundDictionary/AudioFormatDecoder.h"
                   "${vox_tools_src}/TinyTTSTools/SoundDictionary/AudioFormatDecoder.h" COPYONLY)
    find_program(VOX_PATCH_EXECUTABLE patch REQUIRED)
    execute_process(COMMAND "${VOX_PATCH_EXECUTABLE}" -s -p1
                    WORKING_DIRECTORY "${vox_tools_src}" INPUT_FILE "${diphone_patch}"
                    RESULT_VARIABLE patch_status)
    if(NOT patch_status EQUAL 0)
        message(FATAL_ERROR "Failed to apply Diphone ADPCM cache patch")
    endif()
else()
    set(vox_tools_src "${VOX_TTS_TOOLS_DIR}/src")
endif()

set(cmu_assets "")
if(VOX_CMU_BANK)
    if(NOT VOX_TTS_TOOLS_DIR OR NOT EXISTS "${VOX_CMU_BANK}")
        message(FATAL_ERROR "CMU requires VOX_TTS_TOOLS_DIR and an existing VOX_CMU_BANK")
    endif()
    get_filename_component(cmu_bank_name "${VOX_CMU_BANK}" NAME)
    if(NOT cmu_bank_name STREQUAL "slt.bin")
        message(FATAL_ERROR "CMU bank must be named slt.bin")
    endif()
    list(APPEND voice_experiment_sources "audio/cmu_diphone.cpp")
    set_source_files_properties("audio/cmu_diphone.cpp" PROPERTIES COMPILE_OPTIONS "-fexceptions;-Wno-error=comment")
    set(cmu_assets "${VOX_CMU_BANK}")
endif()

idf_component_register(
    SRCS "main.cpp" "controls/pot_diagnostics.cpp" "display/menu_screen.cpp" "display/oled_text.cpp" "display/sh1106.cpp" "text/text_generator.cpp" "text/procedural.cpp"
         "audio/speech_synthesizer.cpp" "audio/dac_playback.cpp" "audio/phrase_bank.cpp" "transport/wav_serial.cpp" ${voice_experiment_sources}
    PRIV_INCLUDE_DIRS "."
    EMBED_FILES ${cmu_assets}
    PRIV_REQUIRES esp_adc esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_hw_support esp_psram
                  esp_system esp_timer spi_flash heap freertos log esp_driver_uart esp_driver_usb_serial_jtag mbedtls picotts vfs
)

# Keep the firmware processors at the same MIT-licensed pin as Voice Lab.
include(FetchContent)
set(daisy_revision "2c72eaf9eac5fc0dca1919d65d606da907832618")
FetchContent_Declare(vox_daisysp
    GIT_REPOSITORY https://github.com/daisyAudio/DaisySP.git
    GIT_TAG "${daisy_revision}"
    GIT_SUBMODULES ""
    SOURCE_SUBDIR Source)
FetchContent_MakeAvailable(vox_daisysp)
check_voice_checkout("${vox_daisysp_SOURCE_DIR}" "${daisy_revision}")
set(daisy_source "${vox_daisysp_SOURCE_DIR}/Source")
target_sources(${COMPONENT_LIB} PRIVATE "audio/panel_fx.cpp"
    "${daisy_source}/Effects/flanger.cpp" "${daisy_source}/Effects/chorus.cpp")
target_include_directories(${COMPONENT_LIB} SYSTEM PRIVATE
    "${daisy_source}" "${daisy_source}/Utility")

set(pack_root "${CMAKE_CURRENT_LIST_DIR}/..")
set(pack_compiler "${pack_root}/scripts/build_phrase_packs.py")
set(pack_directory "${pack_root}/assets/text")
set(pack_header "${CMAKE_CURRENT_BINARY_DIR}/procedural_packs.hpp")
set(pack_inputs "")
foreach(pack cyberpunk ai glitch space)
    list(APPEND pack_inputs "${pack_directory}/${pack}.json")
endforeach()
idf_build_get_property(python PYTHON)
add_custom_command(
    OUTPUT "${pack_header}"
    COMMAND "${python}" "${pack_compiler}" --input-dir "${pack_directory}" --output "${pack_header}"
    DEPENDS "${pack_compiler}" ${pack_inputs}
    VERBATIM
)
target_sources(${COMPONENT_LIB} PRIVATE "${pack_header}")
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

if(VOX_TTS_TOOLS_DIR)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${vox_tools_src}")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_TTS_TOOLS=1)
endif()

if(VOX_DIPHONE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_DIPHONE=1)
endif()
if(VOX_DIPHONE_BENCHMARK)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_DIPHONE_BENCHMARK=1)
endif()

if(VOX_TINYTTS_DIR)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${VOX_TINYTTS_DIR}/src")
endif()

if(VOX_CMU_BANK)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_CMU=1)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${VOX_CMU_BANK}")
endif()
