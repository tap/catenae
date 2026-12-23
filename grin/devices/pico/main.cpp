// Copyright 2026 Timothy Place
// USB CDC only. No text output on the wire.
#include "device.h"
#include "pico/cyw43_arch.h"
#include "pico/stdio_usb.h"
#include "pico/stdlib.h"

int main() {
    if (!stdio_init_all() || cyw43_arch_init() != 0) {
        return 1;
    }
    static grin_board::device board{};
    bool                      light = false;
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, false);
    for (;;) {
        if (!stdio_usb_connected()) {
            board.disconnect();
            sleep_ms(2);
        }
        else {
            const int c = getchar_timeout_us(1000U);
            if (c >= 0) {
                const auto output = board.receive(static_cast<grin::byte>(c));
                for (std::size_t i = 0; i < output.size; ++i) {
                    if (!stdio_usb_connected() || putchar_raw(output.data[i]) < 0) {
                        board.disconnect();
                        break;
                    }
                }
                if (output.size) {
                    stdio_flush();
                }
            }
        }
        if (board.led_on() != light) {
            light = board.led_on();
            cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, light);
        }
    }
}
