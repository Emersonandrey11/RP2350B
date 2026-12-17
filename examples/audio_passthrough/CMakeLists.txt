add_executable(audio_passthrough main.c)

target_link_libraries(audio_passthrough PRIVATE bsp pmod_i2s2 pico_stdlib)

# Level meter over USB CDC serial.
pico_enable_stdio_usb(audio_passthrough 1)
pico_enable_stdio_uart(audio_passthrough 0)

pico_add_extra_outputs(audio_passthrough)
