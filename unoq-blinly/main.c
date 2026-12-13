#include <stdint.h>
#include <stdbool.h>

#define BIT(x) (1UL << (x))
#define PIN(bank, num) ((((bank) - 'A') << 8) | (num))
#define PINNO(pin) (pin & 255)
#define PINBANK(pin) (pin >> 8)
#define LED3_R PIN('H', 10)
#define LED3_G PIN('H', 11)
#define LED3_B PIN('H', 12)
#define RCC_BASE     0x46020C00UL
#define RCC_AHB2ENR1 (*(volatile uint32_t *) (RCC_BASE + 0x08CUL))
struct gpio {
    volatile uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IDR, ODR, BSRR, LCKR, AFR[2], BRR, HSLVR, SECCFGR;
};
#define GPIO(bank) ((struct gpio *) (0x42020000UL + 0x400UL * (bank)))
enum { GPIO_MODE_INPUT, GPIO_MODE_OUTPUT, GPIO_MODE_AF, GPIO_MODE_ANALOG };
static inline void gpio_set_mode(uint16_t pin, uint8_t mode) {
    struct gpio *gpio = GPIO(PINBANK(pin));  // GPIO bank
    int n = PINNO(pin);                      // Pin number
    gpio->MODER &= ~(3U << (n * 2));         // Clear existing setting
    gpio->MODER |= (mode & 3U) << (n * 2);   // Set new mode
}

static inline void gpio_write(uint16_t pin, bool val) {
    struct gpio *gpio = GPIO(PINBANK(pin));
    gpio->BSRR = (1U << PINNO(pin)) << (val ? 0 : 16);
}


static inline void led_set(uint16_t pin, bool on) { gpio_write(pin, !on); }

static inline void spin(volatile uint32_t count) { while (count--) (void) 0; }

int main(void) {
    uint16_t led = LED3_R;
    RCC_AHB2ENR1 |= BIT(PINBANK(led));      // 1. clock on first
    led_set(led, false);                    // 2. ODR=1 -> LED off
    gpio_set_mode(led, GPIO_MODE_OUTPUT);   // 3. now drive the pin
    for (;;) {
        led_set(led, true);
        spin(200000);
        led_set(led, false);
        spin(200000);
    }
    return 0;
}

// Startup code
__attribute__((naked, noreturn)) void _reset(void) {          //naked=don't generate prologue/epilogue  //noreturn=it will never exit
    // memset .bss to zero, and copy .data section to RAM region
    extern long _sbss, _ebss, _sdata, _edata, _sidata;          //linker symbols declared in the .ld file
    for (long *dst = &_sbss; dst < &_ebss; dst++) *dst = 0;
    for (long *dst = &_sdata, *src = &_sidata; dst < &_edata;) *dst++ = *src++;

    main();             // Call main()
    for (;;) (void) 0;  // Infinite loop in the case if main() returns
}
extern void _estack(void);  // Defined in link.ld
__attribute__((section(".vectors"))) void (*const tab[16 + 140])(void) = {
    _estack, _reset
};
