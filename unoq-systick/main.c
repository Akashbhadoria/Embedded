#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define BIT(x) (1UL << (x))
#define PIN(bank, num) ((((bank) - 'A') << 8) | (num))
#define PINNO(pin) (pin & 255)
#define PINBANK(pin) (pin >> 8)
#define LED3_R PIN('H', 10)
#define LED3_G PIN('H', 11)
#define LED3_B PIN('H', 12)
#define RCC_BASE     0x46020C00UL
#define RCC_AHB2ENR1 (*(volatile uint32_t *) (RCC_BASE + 0x08CUL))
#define FREQ 4000000UL
#define SYSTICK ((struct systick *) 0xe000e010)

static volatile uint16_t s_led = LED3_R;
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
struct systick {
    volatile uint32_t CTRL, LOAD, VAL, CALIB;
};


bool timer_expired(uint32_t *t, uint32_t prd, uint32_t now) {
    if (now + prd < *t) *t = 0;                    // Time wrapped? Reset timer
    if (*t == 0) *t = now + prd;                   // Firt poll? Set expiration
    if (*t > now) return false;                    // Not expired yet, return
    *t = (now - *t) > prd ? now + prd : *t + prd;  // Next expiration time
    return true;                                   // Expired, return true
}

static inline void gpio_write(uint16_t pin, bool val) {
    struct gpio *gpio = GPIO(PINBANK(pin));
    gpio->BSRR = (1U << PINNO(pin)) << (val ? 0 : 16);
}


static inline void led_set(uint16_t pin, bool on) { gpio_write(pin, !on); }

static inline void spin(volatile uint32_t count) { while (count--) (void) 0; }
static volatile uint32_t s_ticks;
void SysTick_Handler(void) { s_ticks++; }

static inline void systick_init(uint32_t ticks) {
    if ((ticks - 1) > 0xffffff) return;   // LOAD is 24 bits wide
    SYSTICK->LOAD = ticks-1;
    SYSTICK->VAL  = 0;
    SYSTICK->CTRL = BIT(0) | BIT(1) | BIT(2);
}
int main(void) {
    RCC_AHB2ENR1 |= BIT(PINBANK(LED3_R));      // 1. clock on first

    uint16_t led1 = LED3_R;
    led_set(led1, false);                    // ODR=1 first: LED off
    gpio_set_mode(led1, GPIO_MODE_OUTPUT);   // then make it an GPIO_MODE_OUTPUT

    uint16_t led2 = LED3_G;
    led_set(led2, false);                    // ODR=1 first: LED off
    gpio_set_mode(led2, GPIO_MODE_OUTPUT);   // then make it an GPIO_MODE_OUTPUT

    uint16_t led3 = LED3_B;
    led_set(led3, false);                    // ODR=1 first: LED off
    gpio_set_mode(led3, GPIO_MODE_OUTPUT);   // then make it an GPIO_MODE_OUTPUT


    systick_init(FREQ / 1000);         // Tick every 1 ms
    uint32_t timer = 0, period = 500;      // Declare timer and 500ms period
    for (;;) {
        if (timer_expired(&timer, period, s_ticks)) {
            static bool on;
            uint16_t led = s_led;                  // read the global once
            for (uint16_t p = LED3_R; p <= LED3_B; p++){
                led_set(p, on && p == led);        // only the chosen pin can be on
                on = !on;
            }

        }
        // Here we could perform other activities!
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
extern void _estack(void);


__attribute__((section(".vectors"))) void (*const tab[16 + 140])(void) = {
    [0] = _estack, [1] = _reset, [15] = SysTick_Handler
};


