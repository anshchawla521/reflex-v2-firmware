# Stock firmware: what the live target told us

Captured 2027-01-01 by halting the running stock firmware over SWD and reading
peripheral registers. The core was halted at `PC=0x08001CF6`, `SP=0x200021F0`,
well past the reset vector, so these are the **configured** values, not reset
defaults.

## The dump

| | |
|---|---|
| size | 65536 bytes (full 64 KB) |
| sha256 | `5c91438aa92a4408c71d6d0a3802aa305f6c0510d30b99f8e3d7449d539998b5` |
| read twice | byte-identical |
| initial SP | `0x200022F8` |
| reset vector | `0x080001E9` |
| code extent | ~63500 bytes, 96.9% of flash |

Exception vectors are all distinct (`0x08000EAB`, `0x08000D49`, `0x08000EA9`,
`0x080002A3`, `0x08001C93`), i.e. real handlers, not a shared default.

## Why attaching was intermittent

`DBGMCU_CR` @ `0xE0042004` = **`0x00000000`**, so `DBG_SLEEP`, `DBG_STOP` and
`DBG_STANDBY` are all clear. The firmware sleeps between iterations, and with
those bits clear the debug clock is gated while asleep, so the DAP only answers
during the brief awake window — one success in 874 attempts. Once halted it
stays awake and the link is rock solid.

The debug port is **not** disabled by firmware: `AFIO_MAPR` = 0 (`SWJ_CFG`
= full SWJ), and PA13/PA14 are in AF0.

`DBGMCU_IDCODE` @ `0xE0042000` = `0x12324012`.

## Servo outputs — solved

`GPIOB_PMODE` = `0xFFFF557A`. PB3–PB7 are all mode `01`, plain push-pull GPIO
outputs, each with a pull-up, all latched low at the moment of capture.

| MCU pin | Port | Role |
|---|---|---|
| 26 | PB3 | output 5 (the undocumented one) |
| 27 | PB4 | output 1–4 |
| 28 | PB5 | output 1–4 |
| 29 | PB6 | output 1–4 |
| 30 | PB7 | output 1–4 |

They are **not** on timer alternate functions. Combined with the clock
enables below, the servo pulses are generated in software, not by timer PWM.

## Peripheral clocks

| Register | Value | Meaning |
|---|---|---|
| `RCC_AHBEN` `0x40021014` | `0x00000014` | |
| `RCC_APB2EN` `0x40021018` | `0x0002003D` | AFIO + GPIOA/B/C/D, bit17. **No** TIM1, SPI1 or USART1 |
| `RCC_APB1EN` `0x4002101C` | `0x10000101` | TIM2, bit8, PWR. **No** SPI2, I2C1/2, USB, UART4/5 |

No SPI and no I2C peripheral is clocked at all, so **the IMU is on a
bit-banged bus**. USB is unclocked and PA11/PA12 sit in analog mode, which is
why the board stops enumerating in this state.

## Clock tree

`RCC_CTRL` = `0x03007643` — HSI on, **HSE off**, PLL on and locked.
`RCC_CFG` = `0x0014250F` — PLL is the system clock.
PD14/PD15 (pins 2/3, OSC_IN/OSC_OUT) are in analog mode: **no crystal fitted**,
the board runs entirely off the internal HSI with the PLL.

## GPIOA

`PMODE` = `0xABF40003`, `PUPD` = `0x64055554`, `PID` = `0x0000C1FE`.

- PA0 analog
- **PA1–PA8 inputs, all with pull-ups, all reading high** — the idle state of
  an open-drain bit-banged bus. Prime IMU candidates.
- PA9 output, driving low
- PA10–PA12 analog (PA11/PA12 are USB, disabled)
- PA13 AF0 pull-up = SWDIO, PA14 AF0 pull-down = SWCLK. This matches the
  2.7 V / 0 V measured at the header.
- PA15 AF2

## UART connector

PB0 and PB1 are both in alternate function mode with **AF6**. PB1 carries a
pull-up, which is the idle state of a UART RX line. Resolving AF6 to a
specific peripheral needs the N32L40x reference manual, which we do not have.

## Flash protection

| Register | Value |
|---|---|
| `FLASH_ACR` | `0x000000B1` |
| `FLASH_CR` | `0x00000080` — locked |
| `FLASH_OBR` | `0x03FFFFFC` — read protection not set |
| `FLASH_WRPR` | `0xFFFFFFF8` — low three blocks write-protected |

Read protection is clearly inactive, which is consistent with the dump
succeeding. The three clear `WRPR` bits mark the bottom of flash as write
protected; block size needs the reference manual to convert to an address.

## Still unknown

- Which of PA1–PA8 carry the IMU bus, and which IMU it is
- Which AF6 peripheral is on PB0/PB1
- Mapping of PB4–PB7 to output numbers 1–4 in order
