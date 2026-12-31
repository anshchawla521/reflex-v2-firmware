/*
 * Reflex V2 board probe - N32L403K8Q7 (Cortex-M4F, 64K flash, 16K RAM)
 *
 * Finds how the board is wired. NOT flight firmware.
 *   1. Reads every pin with pull-up, then pull-down.
 *   2. Tries every pin pair as I2C and every pin triple as SPI, looking for the IMU.
 *   3. Then loops forever: measures high-pulse width / edge count on every pin
 *      (finds receiver inputs) and can send servo pulses on one pin you choose.
 * All scanning is open-drain with the internal pull-ups, so a wrong guess never
 * drives a pin high against another output. PA13/PA14 (SWD) are never touched.
 * Results live in `R` at 0x20000000; dump over SWD, decode with tools/decode.py.
 */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))
#define RCC_CTRL     REG(0x40021000)
#define RCC_CFG      REG(0x40021004)
#define RCC_APB2EN   REG(0x40021018)
#define IWDG_KEY     REG(0x40003000)
#define DEMCR        REG(0xE000EDFC)
#define DWT_CTRL     REG(0xE0001000)
#define DWT_CYCCNT   REG(0xE0001004)

typedef struct {
    volatile uint32_t PMODE, POTYPE, SR, PUPD, PID, POD, PBSC, PLOCK, AFL, AFH, PBC, DS;
} gpio_t;
#define PORT(n) ((gpio_t *)(0x40010800u + 0x400u * (n)))   /* A B C D */

#define CYC_US  16u          /* HSI 16 MHz */
#define NPIN    35u
#define P(port, n) (uint8_t)(((port) << 4) | (n))          /* 0x00=PA0, 0x1F=PB15 */
static const uint8_t pins[NPIN] = {
    P(0,0),P(0,1),P(0,2),P(0,3),P(0,4),P(0,5),P(0,6),P(0,7),P(0,8),P(0,9),P(0,10),P(0,11),P(0,12),P(0,15),
    P(1,0),P(1,1),P(1,2),P(1,3),P(1,4),P(1,5),P(1,6),P(1,7),P(1,8),P(1,9),P(1,10),P(1,11),P(1,12),P(1,13),P(1,14),P(1,15),
    P(2,13),P(2,14),P(2,15), P(3,14),P(3,15) };

typedef struct { uint8_t scl, sda, addr, who75, who0F, who00, pad[2]; } i2c_hit_t;
typedef struct { uint8_t cs, sck, mosi, miso, reg, value, pad[2]; } spi_hit_t;
#define MAXHIT 16u
typedef struct {
    uint32_t magic;            /* 0x00 'RFX2' */
    uint32_t stage;            /* 0x04 1=levels 2=I2C 3=SPI 4=live */
    uint32_t cmd_pin;          /* 0x08 write pin code here            */
    uint32_t cmd_us;           /* 0x0C pulse width 900..2100 us       */
    uint32_t cmd_arm;          /* 0x10 write 0xA5A5 to start, 0 stops */
    uint32_t cmd_state;        /* 0x14 0 idle, 1 pulsing, 2 refused   */
    uint32_t n_i2c, n_spi;     /* 0x18 0x1C */
    uint16_t up[4], down[4];   /* 0x20 port levels with pull-up / pull-down */
    i2c_hit_t i2c[MAXHIT];     /* 0x30  */
    spi_hit_t spi[MAXHIT];     /* 0xB0  */
    uint32_t edges[NPIN];      /* 0x130 rising edges since live started */
    uint32_t high_us[NPIN];    /* 0x1BC last high-pulse width */
} report_t;
__attribute__((section(".bss.report"), used)) volatile report_t R;

static void delay_us(uint32_t us) {
    uint32_t t = DWT_CYCCNT;
    while (DWT_CYCCNT - t < us * CYC_US) { }
}
static void dog(void) { IWDG_KEY = 0xAAAA; }   /* harmless if watchdog is off */

static void field(volatile uint32_t *r, uint32_t n, uint32_t v) {
    *r = (*r & ~(3u << (2 * n))) | (v << (2 * n));
}
static void pull(uint8_t p, uint32_t v) { field(&PORT(p >> 4)->PUPD, p & 15u, v); }
static void set(uint8_t p, int high) {
    uint32_t b = 1u << (p & 15u);
    if (high) PORT(p >> 4)->PBSC = b; else PORT(p >> 4)->PBC = b;
}
static int get(uint8_t p) { return (PORT(p >> 4)->PID >> (p & 15u)) & 1u; }
static void input(uint8_t p) { field(&PORT(p >> 4)->PMODE, p & 15u, 0); }
static void od(uint8_t p) {                 /* open-drain, released */
    set(p, 1);
    PORT(p >> 4)->POTYPE |= 1u << (p & 15u);
    field(&PORT(p >> 4)->PMODE, p & 15u, 1);
}
static void pp_low(uint8_t p) {
    set(p, 0);
    PORT(p >> 4)->POTYPE &= ~(1u << (p & 15u));
    field(&PORT(p >> 4)->PMODE, p & 15u, 1);
}

/* ---------- I2C ---------- */
#define H 4u
static uint8_t SCL, SDA;
static void i2c_start(void) { set(SDA,1); set(SCL,1); delay_us(H); set(SDA,0); delay_us(H); set(SCL,0); delay_us(H); }
static void i2c_stop(void)  { set(SDA,0); delay_us(H); set(SCL,1); delay_us(H); set(SDA,1); delay_us(H); }
static int i2c_tx(uint8_t b) {              /* returns 1 on ACK */
    for (int i = 7; i >= 0; i--) { set(SDA,(b >> i) & 1); delay_us(H); set(SCL,1); delay_us(H); set(SCL,0); }
    set(SDA,1); delay_us(H); set(SCL,1); delay_us(H);
    int ack = !get(SDA) && get(SCL);
    set(SCL,0); delay_us(H);
    return ack;
}
static uint8_t i2c_rx_nack(void) {
    uint8_t v = 0;
    set(SDA,1);
    for (int i = 0; i < 8; i++) { delay_us(H); set(SCL,1); delay_us(H); v = (uint8_t)((v << 1) | get(SDA)); set(SCL,0); }
    delay_us(H); set(SCL,1); delay_us(H); set(SCL,0); delay_us(H);
    return v;
}
static int i2c_ping(uint8_t a) { i2c_start(); int k = i2c_tx((uint8_t)(a << 1)); i2c_stop(); return k; }
static uint8_t i2c_read(uint8_t a, uint8_t reg) {
    i2c_start(); i2c_tx((uint8_t)(a << 1)); i2c_tx(reg);
    i2c_start(); i2c_tx((uint8_t)(a << 1 | 1)); uint8_t v = i2c_rx_nack(); i2c_stop();
    return v;
}
static void scan_i2c(const uint8_t *c, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) for (uint32_t j = 0; j < n; j++) {
        if (i == j) continue;
        dog();
        SCL = c[i]; SDA = c[j]; od(SCL); od(SDA); delay_us(H);
        uint8_t found[4]; uint32_t nf = 0;
        for (uint8_t a = 0x08; a < 0x78 && nf < 4; a++)
            if (i2c_ping(a) && get(SDA) && i2c_ping(a)) found[nf++] = a;
        if (nf < 4)                          /* 4+ "devices" = shorted/odd pair */
            for (uint32_t k = 0; k < nf && R.n_i2c < MAXHIT; k++) {
                volatile i2c_hit_t *h = &R.i2c[R.n_i2c];
                h->scl = SCL; h->sda = SDA; h->addr = found[k];
                h->who75 = i2c_read(found[k], 0x75);
                h->who0F = i2c_read(found[k], 0x0F);
                h->who00 = i2c_read(found[k], 0x00);
                R.n_i2c++;
            }
        input(SCL); input(SDA);
    }
}

/* ---------- SPI mode 3, all other pins sampled at once as MISO ---------- */
static uint16_t smp[8][4];
static void spi_xfer(uint8_t cs, uint8_t sck, uint8_t mosi, uint8_t reg, int assert_cs) {
    set(sck,1); set(mosi,1);
    if (assert_cs) set(cs,0);
    delay_us(H);
    uint8_t cmd = reg | 0x80u;
    for (int i = 0; i < 16; i++) {
        set(sck,0); set(mosi, i < 8 ? (cmd >> (7 - i)) & 1 : 1); delay_us(H);
        set(sck,1); delay_us(H);
        if (i >= 8) for (uint32_t p = 0; p < 4; p++) smp[i - 8][p] = (uint16_t)PORT(p)->PID;
    }
    set(cs,1); delay_us(H);
}
static uint8_t smp_byte(uint8_t p) {
    uint8_t v = 0;
    for (int i = 0; i < 8; i++) v = (uint8_t)((v << 1) | ((smp[i][p >> 4] >> (p & 15u)) & 1u));
    return v;
}
static void scan_spi(const uint8_t *c, uint32_t n) {
    static const uint8_t regs[3] = { 0x75, 0x0F, 0x00 };   /* InvenSense, ST, Bosch/QST */
    for (uint32_t i = 0; i < n; i++) for (uint32_t j = 0; j < n; j++) {
        if (i == j) continue;
        for (uint32_t k = 0; k < n; k++) {
            if (k == i || k == j) continue;
            uint8_t cs = c[i], sck = c[j], mosi = c[k];
            dog();
            od(cs); od(sck); od(mosi);
            for (uint32_t r = 0; r < 3; r++) {
                spi_xfer(cs, sck, mosi, regs[r], 1);
                uint16_t diff[4] = {0};                    /* pins that toggled */
                for (int s = 1; s < 8; s++) for (int p = 0; p < 4; p++) diff[p] |= smp[s][p] ^ smp[0][p];
                diff[0] &= 0x9FFF;                         /* ignore SWD */
                diff[cs >> 4]   &= (uint16_t)~(1u << (cs & 15u));
                diff[sck >> 4]  &= (uint16_t)~(1u << (sck & 15u));
                diff[mosi >> 4] &= (uint16_t)~(1u << (mosi & 15u));
                if (!(diff[0] | diff[1] | diff[2] | diff[3])) continue;
                for (uint32_t m = 0; m < NPIN; m++) {
                    uint8_t q = pins[m];
                    if (!((diff[q >> 4] >> (q & 15u)) & 1u) || R.n_spi >= MAXHIT) continue;
                    spi_xfer(cs, sck, mosi, regs[r], 1); uint8_t a = smp_byte(q);
                    spi_xfer(cs, sck, mosi, regs[r], 1); uint8_t b = smp_byte(q);
                    spi_xfer(cs, sck, mosi, regs[r], 0); uint8_t idle = smp_byte(q);
                    if (a != b || a == 0x00 || a == 0xFF || idle == a) continue;
                    volatile spi_hit_t *h = &R.spi[R.n_spi];
                    h->cs = cs; h->sck = sck; h->mosi = mosi; h->miso = q; h->reg = regs[r]; h->value = a;
                    R.n_spi++;
                }
            }
            input(cs); input(sck); input(mosi);
        }
    }
}

/* ---------- live pulse monitor + servo pulse ---------- */
static uint32_t rise_t[NPIN];
static uint16_t prev[4];
static void monitor(void) {
    uint16_t now[4]; uint32_t t = DWT_CYCCNT;
    for (uint32_t p = 0; p < 4; p++) now[p] = (uint16_t)PORT(p)->PID;
    if (((now[0]^prev[0]) & 0x9FFF) | (now[1]^prev[1]) | (now[2]^prev[2]) | (now[3]^prev[3])) {
        for (uint32_t i = 0; i < NPIN; i++) {
            uint32_t pt = pins[i] >> 4, b = pins[i] & 15u;
            uint32_t n = (now[pt] >> b) & 1u, o = (prev[pt] >> b) & 1u;
            if (n && !o) { rise_t[i] = t; R.edges[i]++; }
            if (!n && o) R.high_us[i] = (t - rise_t[i]) / CYC_US;
        }
    }
    for (int p = 0; p < 4; p++) prev[p] = now[p];
}
static void live(void) {
    uint32_t active = 0xFF, frame = DWT_CYCCNT, high = 0;
    for (uint32_t p = 0; p < 4; p++) prev[p] = (uint16_t)PORT(p)->PID;
    for (;;) {
        dog(); monitor();
        uint32_t want = (R.cmd_arm == 0xA5A5u) ? R.cmd_pin : 0xFFu, us = R.cmd_us;
        if (want != active) {
            if (active != 0xFF) { input((uint8_t)active); pull((uint8_t)active, 1); high = 0; }
            active = 0xFF; R.cmd_state = 0;
            if (want != 0xFF) {
                uint32_t ok = 0;
                for (uint32_t i = 0; i < NPIN; i++) if (pins[i] == want) ok = 1;
                /* only drive pins nothing else is holding (followed both pulls) */
                uint32_t pt = (want >> 4) & 3u, b = want & 15u;
                ok = ok && ((R.up[pt] >> b) & 1u) && !((R.down[pt] >> b) & 1u);
                if (ok) { pp_low((uint8_t)want); active = want; R.cmd_state = 1; frame = DWT_CYCCNT; }
                else { R.cmd_state = 2; R.cmd_arm = 0; continue; }
            }
        }
        if (active == 0xFF) continue;
        if (us < 900 || us > 2100) us = 1500;
        uint32_t el = DWT_CYCCNT - frame;
        if (!high && el >= 20000u * CYC_US) { frame += 20000u * CYC_US; set((uint8_t)active, 1); high = 1; }
        else if (high && el >= us * CYC_US) { set((uint8_t)active, 0); high = 0; }
    }
}

static void run(void) {
    volatile uint32_t *w = (volatile uint32_t *)&R;
    for (uint32_t i = 0; i < sizeof R / 4; i++) w[i] = 0;
    RCC_CTRL |= 1u; while (!(RCC_CTRL & 2u)) { }            /* HSI on */
    RCC_CFG = (RCC_CFG & ~3u) | 1u; while ((RCC_CFG & 0xCu) != 4u) { }
    RCC_APB2EN |= 0x3Du; (void)RCC_APB2EN;                  /* AFIO + GPIOA..D */
    DEMCR |= 1u << 24; DWT_CYCCNT = 0; DWT_CTRL |= 1u;
    R.magic = 0x32584652u; R.stage = 1;

    for (uint32_t i = 0; i < NPIN; i++) { input(pins[i]); pull(pins[i], 2); }
    delay_us(2000); for (uint32_t p = 0; p < 4; p++) R.down[p] = (uint16_t)PORT(p)->PID;
    for (uint32_t i = 0; i < NPIN; i++) pull(pins[i], 1);
    delay_us(2000); for (uint32_t p = 0; p < 4; p++) R.up[p] = (uint16_t)PORT(p)->PID;

    uint8_t c[NPIN]; uint32_t n = 0;                        /* skip pins held low */
    for (uint32_t i = 0; i < NPIN; i++) if (get(pins[i])) c[n++] = pins[i];
    R.stage = 2; scan_i2c(c, n);
    R.stage = 3; scan_spi(c, n);
    R.stage = 4; live();
}

/* ---------- startup ---------- */
extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
void Reset_Handler(void) {
    volatile uint32_t *s = &_sidata, *d = &_sdata;
    while (d < &_edata) *d++ = *s++;
    for (d = &_sbss; d < &_ebss; d++) *d = 0;
    run();
    for (;;) { }
}
void Default_Handler(void) { for (;;) { } }
__attribute__((section(".isr_vector"), used)) void *const vectors[16] = {
    &_estack, (void *)Reset_Handler, (void *)Default_Handler, (void *)Default_Handler,
    (void *)Default_Handler, (void *)Default_Handler, (void *)Default_Handler, 0,0,0,0,
    (void *)Default_Handler, (void *)Default_Handler, 0, (void *)Default_Handler, (void *)Default_Handler };
