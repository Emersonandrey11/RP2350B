add_executable(blink main.c)

target_link_libraries(blink PRIVATE bsp pico_stdlib)

# printf over USB CDC (shows up as a serial port), not over UART.
pico_enable_stdio_usb(blink 1)
pico_enable_stdio_uart(blink 0)

# Produce .uf2, .bin, .hex and .dis next to the .elf
pico_add_extra_outputs(blink)
