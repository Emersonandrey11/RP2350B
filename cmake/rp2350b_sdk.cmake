# RP2350B SDK setup. include() this BEFORE pico_sdk_import.cmake / project().
#
# Selects the WeAct RP2350B board header shipped in ../boards and pins the
# Pico SDK version used when the SDK is fetched automatically.

get_filename_component(RP2350B_SDK_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

list(APPEND PICO_BOARD_HEADER_DIRS "${RP2350B_SDK_ROOT}/boards")

if (NOT DEFINED PICO_BOARD)
    set(PICO_BOARD weact_rp2350b)
endif()

# The RP2350 has Arm Cortex-M33 cores and Hazard3 RISC-V cores; default to Arm.
if (NOT DEFINED PICO_PLATFORM)
    set(PICO_PLATFORM rp2350-arm-s)
endif()

# Used only when PICO_SDK_FETCH_FROM_GIT=ON and PICO_SDK_PATH is not set.
if (NOT DEFINED PICO_SDK_FETCH_FROM_GIT_TAG)
    set(PICO_SDK_FETCH_FROM_GIT_TAG 2.3.1)
endif()

# Call after pico_sdk_init() to add the board support library (target: bsp)
# and the module drivers (targets: pmod_i2s2, ...).
macro(rp2350b_sdk_init)
    add_subdirectory("${RP2350B_SDK_ROOT}/bsp" "${CMAKE_BINARY_DIR}/rp2350b_bsp")
    add_subdirectory("${RP2350B_SDK_ROOT}/drivers" "${CMAKE_BINARY_DIR}/rp2350b_drivers")
endmacro()
