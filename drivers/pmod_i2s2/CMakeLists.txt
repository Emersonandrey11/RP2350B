# Digilent Pmod I2S2 (CS4344 DAC + CS5343 ADC) over PIO + DMA. Target: pmod_i2s2
add_library(pmod_i2s2 STATIC
    src/pmod_i2s2.c
)

pico_generate_pio_header(pmod_i2s2 ${CMAKE_CURRENT_LIST_DIR}/src/pmod_i2s2.pio)

target_include_directories(pmod_i2s2 PUBLIC include)

target_link_libraries(pmod_i2s2 PUBLIC
    pico_stdlib
    hardware_pio
    hardware_dma
    hardware_clocks
    hardware_irq
)
