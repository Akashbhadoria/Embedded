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
#define SYSTICK ((struct systick *) 0xe000e010)

#define REG32(a)      (*(volatile uint32_t *) (a))

/* RCC (non-secure) */
#define RCC_BASE      0x46020C00UL
#define RCC_CR        REG32(RCC_BASE + 0x000UL)
#define RCC_CFGR1     REG32(RCC_BASE + 0x01CUL)
#define RCC_PLL1CFGR  REG32(RCC_BASE + 0x028UL)
#define RCC_PLL1DIVR  REG32(RCC_BASE + 0x034UL)
#define RCC_AHB2ENR1  REG32(RCC_BASE + 0x08CUL)
#define RCC_AHB3ENR   REG32(RCC_BASE + 0x094UL)

/* PWR (non-secure) */
#define PWR_BASE      0x46020800UL
#define PWR_VOSR      REG32(PWR_BASE + 0x00CUL)

/* FLASH (non-secure) */
#define FLASH_BASE_NS 0x40022000UL
#define FLASH_ACR     REG32(FLASH_BASE_NS + 0x000UL)   /* TODO: confirm ACR offset */
#define FLASH_LATENCY_160 4UL                          /* TODO: confirm from LPM=0 table */

#define USE_BOOSTER   0   /* Table 132: only if VDD < 2.4 V; check BOOSTEN text */

static volatile uint16_t s_led = LED3_R;
struct gpio {
    volatile uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IDR, ODR, BSRR, LCKR, AFR[2], BRR, HSLVR, SECCFGR;
};
#define GPIO(bank) ((struct gpio *) (0x42020000UL + 0x400UL * (bank)))
enum { GPIO_MODE_INPUT, GPIO_MODE_OUTPUT, GPIO_MODE_AF, GPIO_MODE_ANALOG };

static inline void gpio_set_mode(uint16_t pin, uint8_t mode) {
    struct gpio *gpio = GPIO(PINBANK(pin));
    int n = PINNO(pin);
    gpio->MODER &= ~(3U << (n * 2));
    gpio->MODER |= (mode & 3U) << (n * 2);
}
struct systick { volatile uint32_t CTRL, LOAD, VAL, CALIB; };

bool timer_expired(uint32_t *t, uint32_t prd, uint32_t now) {
    if (now + prd < *t) *t = 0;
    if (*t == 0) *t = now + prd;
    if (*t > now) return false;
    *t = (now - *t) > prd ? now + prd : *t + prd;
    return true;
}
static inline void gpio_write(uint16_t pin, bool val) {
    struct gpio *gpio = GPIO(PINBANK(pin));
    gpio->BSRR = (1U << PINNO(pin)) << (val ? 0 : 16);
}
static inline void led_set(uint16_t pin, bool on) { gpio_write(pin, !on); }
static volatile uint32_t s_ticks;
void SysTick_Handler(void) { s_ticks++; }

static inline void systick_init(uint32_t ticks) {
    if ((ticks - 1) > 0xffffff) return;
    SYSTICK->LOAD = ticks-1;
    SYSTICK->VAL  = 0;
    SYSTICK->CTRL = BIT(0) | BIT(1) | BIT(2);
}

/* ---- new: clock setup ---- */

static bool wait_for(volatile uint32_t *reg, uint32_t mask, uint32_t val) {
    for (uint32_t i = 0; i < 100000UL; i++) {
        if ((*reg & mask) == val) return true;
    }
    return false;
}

static bool clock_init_160mhz(void) {
    /* 1. PWR clock (AHB3ENR resets to 0x80000000, so use |=) */
    RCC_AHB3ENR |= BIT(2);
    (void) RCC_AHB3ENR;

    /* 2. Voltage range 1 (VOS = 11, bits 17:16), wait for VOSRDY (bit 15) */
    PWR_VOSR |= (3UL << 16);
    if (!wait_for(&PWR_VOSR, BIT(15), BIT(15))) return false;

    /* 3. PLL1 input side (PLL off): SRC=01 MSIS, RGE=00, M=/1, MBOOST=/1, REN=1 */
    RCC_PLL1CFGR = (1UL << 0) | (0UL << 2) | (0UL << 8) | (0UL << 12) | BIT(18);

    /* 4. N = 80 (stored 79), R = 2 (stored 1); clear only the N and R fields */
    uint32_t divr = RCC_PLL1DIVR;
    divr &= ~(0x1FFUL | (0x7FUL << 24));
    divr |= (79UL << 0) | (1UL << 24);
    RCC_PLL1DIVR = divr;

    #if USE_BOOSTER
    /* 5. Booster, after PLL1CFGR is written */
    PWR_VOSR |= BIT(18);
    if (!wait_for(&PWR_VOSR, BIT(14), BIT(14))) return false;
    #endif

    /* 6. Flash wait states BEFORE raising the clock */
    FLASH_ACR = (FLASH_ACR & ~0xFUL) | FLASH_LATENCY_160;
    if (!wait_for(&FLASH_ACR, 0xFUL, FLASH_LATENCY_160)) return false;

    /* 7. Start PLL1 (bit 24), wait for PLL1RDY (bit 25) */
    RCC_CR |= BIT(24);
    if (!wait_for(&RCC_CR, BIT(25), BIT(25))) return false;

    /* 8. SYSCLK = PLL1 (SW = 11), wait for SWS (bits 3:2) = 11 */
    RCC_CFGR1 = (RCC_CFGR1 & ~3UL) | 3UL;   /* TODO: confirm SWS encoding */
    if (!wait_for(&RCC_CFGR1, 3UL << 2, 3UL << 2)) return false;

    return true;
}

int main(void) {
    RCC_AHB2ENR1 |= BIT(PINBANK(LED3_R));
    for (uint16_t p = LED3_R; p <= LED3_B; p++) {
        led_set(p, false);
        gpio_set_mode(p, GPIO_MODE_OUTPUT);
    }

    uint32_t freq = clock_init_160mhz() ? 160000000UL : 4000000UL;
    systick_init(freq / 1000);

    uint32_t timer = 0, period = 500;
    for (;;) {
        if (timer_expired(&timer, period, s_ticks)) {
            static bool on;
            uint16_t led = s_led;
            for (uint16_t p = LED3_R; p <= LED3_B; p++)
                led_set(p, on && p == led);
            on = !on;
        }
    }
    return 0;
}

__attribute__((naked, noreturn)) void _reset(void) {
    extern long _sbss, _ebss, _sdata, _edata, _sidata;
    for (long *dst = &_sbss; dst < &_ebss; dst++) *dst = 0;
    for (long *dst = &_sdata, *src = &_sidata; dst < &_edata;) *dst++ = *src++;
    main();
    for (;;) (void) 0;
}
extern void _estack(void);

__attribute__((section(".vectors"))) void (*const tab[16 + 140])(void) = {
    [0] = _estack, [1] = _reset, [15] = SysTick_Handler
};
