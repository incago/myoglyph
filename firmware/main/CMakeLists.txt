idf_component_register(SRCS "main.cpp" "../components/hardware/band_probe.c" "../components/bluetooth_hid/radio.c"
    INCLUDE_DIRS "../components"
    REQUIRES M5Unified bt nvs_flash esp_timer esp_pm esp_driver_usb_serial_jtag)

# Opt-in test fixture only. The shipping configuration never reads local models.
if(GLASS5IDE_MOCK_CNN)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../.build/fixture")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE GLASS5IDE_MOCK_CNN=1)
    foreach(name model tcn)
        target_add_binary_data(${COMPONENT_LIB} "${CMAKE_CURRENT_LIST_DIR}/../../.build/fixture/${name}.g5m" BINARY)
    endforeach()
endif()

if(GLASS5IDE_PERSONAL_CHECK)
    if(NOT GLASS5IDE_MOCK_CNN OR NOT CMAKE_BINARY_DIR MATCHES "/profile-board$")
        message(FATAL_ERROR "Profile comparison requires a separate profile-board diagnostic build")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE GLASS5IDE_PERSONAL_CHECK=1)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../.build/profile-input")
endif()

# Language assets are opt-in. Diagnostics exercise both language paths.
option(MYOGLYPH_KO "Include Korean font, keyboard exercise and correction data" OFF)
if(MYOGLYPH_KO OR GLASS5IDE_MOCK_CNN)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE MYOGLYPH_KO=1)
else()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE MYOGLYPH_BASE=1)
endif()
