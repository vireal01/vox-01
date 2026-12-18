option(VOX_VOICE_PRESETS "Build the PicoTTS preset experiment" OFF)

if(VOX_VOICE_PRESETS)
    if(VOX_LLM_ASSETS)
        message(FATAL_ERROR "The PicoTTS preset experiment bypasses TinyStories")
    endif()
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

set(llm_sources "")
set(llm_assets "")
set(VOX_LLM_ASSETS "" CACHE PATH "Directory with the pinned TinyStories checkpoint and tokenizer")
if(VOX_LLM_ASSETS)
    function(check_llm_asset name expected_hash)
        set(asset "${VOX_LLM_ASSETS}/${name}")
        if(NOT EXISTS "${asset}")
            message(FATAL_ERROR "TinyStories asset missing: ${asset}. See README.md.")
        endif()
        file(SHA256 "${asset}" actual_hash)
        if(NOT actual_hash STREQUAL expected_hash)
            message(FATAL_ERROR "Unexpected SHA-256 for ${asset}. See README.md.")
        endif()
    endfunction()
    check_llm_asset(stories260K.bin b0a507e7ad0f626624f17112325e66691f9076d622e1d3274d103d00299f2696)
    check_llm_asset(tok512.bin 037cb335abb25d1fa9e8ecae30ed2a3a8ace9302862ebcdc05d51a6bbb10c312)
    set(llm_sources "text/tinystories.cpp")
    set(llm_assets "${VOX_LLM_ASSETS}/stories260K.bin" "${VOX_LLM_ASSETS}/tok512.bin")
endif()

idf_component_register(
    SRCS "main.cpp" "controls/pot_diagnostics.cpp" "display/menu_screen.cpp" "display/oled_text.cpp" "display/sh1106.cpp" "text/text_generator.cpp"
         "audio/speech_synthesizer.cpp" "audio/dac_playback.cpp" "audio/phrase_bank.cpp" "transport/wav_serial.cpp" ${llm_sources} ${voice_experiment_sources}
    PRIV_INCLUDE_DIRS "."
    EMBED_FILES ${llm_assets} ${cmu_assets}
    PRIV_REQUIRES esp_adc esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_hw_support esp_psram
                  esp_system esp_timer spi_flash heap freertos log esp_driver_uart esp_driver_usb_serial_jtag mbedtls picotts vfs
)

if(VOX_TTS_TOOLS_DIR)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${VOX_TTS_TOOLS_DIR}/src")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_TTS_TOOLS=1)
endif()

if(VOX_TINYTTS_DIR)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${VOX_TINYTTS_DIR}/src")
endif()

if(VOX_CMU_BANK)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_CMU=1)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${VOX_CMU_BANK}")
endif()

if(VOX_LLM_ASSETS)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${llm_assets})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_TINYSTORIES=1)
    set_source_files_properties("text/tinystories.cpp" PROPERTIES COMPILE_OPTIONS "-O3")
endif()
