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
         "audio/speech_synthesizer.cpp" "audio/dac_playback.cpp" "audio/phrase_bank.cpp" "transport/wav_serial.cpp" ${llm_sources}
    PRIV_INCLUDE_DIRS "."
    EMBED_FILES ${llm_assets}
    PRIV_REQUIRES esp_adc esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_hw_support esp_psram
                  esp_system esp_timer spi_flash heap freertos log esp_driver_uart mbedtls picotts vfs
)

if(VOX_LLM_ASSETS)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${llm_assets})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VOX_TINYSTORIES=1)
    set_source_files_properties("text/tinystories.cpp" PROPERTIES COMPILE_OPTIONS "-O3")
endif()
