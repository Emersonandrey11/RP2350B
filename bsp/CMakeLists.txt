add_library(bsp STATIC
    src/bsp_board.c
)

target_include_directories(bsp PUBLIC include)

target_link_libraries(bsp PUBLIC
    pico_stdlib
    hardware_gpio
)
