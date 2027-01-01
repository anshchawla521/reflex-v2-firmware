# Reflex V2 firmware

Custom fixed-wing flight firmware for the FMS Reflex V2 gyro board
(silkscreen `FK Pro V2.1 20201206`), MCU **Nations N32L403K8Q7**.

## Photos

![Reflex V2 solder side](docs/photos/solder-side.png)

Solder side: the QFN MCU upper right, servo header pad arrays left and right,
and a translucent tape patch over a dense via field in the centre. No chip
markings are legible. The IMU is not on this side — only one IC is present.

## Board connections

Pin numbers below are **MCU package pins** (QFN32 4×4), not header positions.

| MCU pin | Port | Goes to | Notes |
|---|---|---|---|
| 14 | PB0 | UART connector | no UART alternate function on this pin — see below |
| 15 | PB1 | UART connector | `UART4_RX` |
| 26 | PB3 | Output 5 | `TIM2_CH2`; undocumented channel, only 4 outputs are published |
| 23 | PA13 | Output 7, outer pin | SWDIO |
| 24 | PA14 | Output 7, centre pin | SWCLK — replaces the usual 5 V centre pin |

### Output header

| Position | Function |
|---|---|
| 1–4 | servo outputs — MCU pins **not yet identified** |
| 5 | servo output, MCU pin 26 (PB3) |
| 6 | power only, no signal |
| 7 | SWD breakout, not an output |

Output 7 carries `outer = SWDIO`, `centre = SWCLK`, `ground = ground`.

> **Do not plug a servo into output 7.** The centre pin is SWCLK, not 5 V. A
> servo would drive its 5 V rail straight onto the debug clock line.

### Test points

Four test points under the Type-C port. They are copies of the UART
connector, isolated through 470 Ω series resistors (the connector itself is
direct). Purpose unconfirmed.

### Not broken out

**NRST (pin 4) is not broken out.** Connect-under-reset is therefore
unavailable without soldering to the package pin.

### Still unknown

- MCU pins for outputs 1–4
- Which IMU this is (marking `I253I / 600LA1 / 2134`) and which pins it uses
- Whether pin 14 (PB0) is really a UART line, given it has no UART function

## Stock firmware

`swd/dumps/stock1.bin` is a full 64 KB image of the factory firmware, read out
over SWD.

| | |
|---|---|
| size | 65536 bytes |
| sha256 | `5c91438aa92a4408c71d6d0a3802aa305f6c0510d30b99f8e3d7449d539998b5` |
| verified | read twice, byte-identical |

What the live target revealed when halted — servo pin map, clock tree, IMU bus
type, flash protection — is in
[docs/stock-firmware-findings.md](docs/stock-firmware-findings.md).
How to reproduce the read is in [swd/README.md](swd/README.md).

> The image is FMS's proprietary firmware, kept here only as a reference for
> understanding this board's hardware. It is not covered by this repository's
> licence and is not redistributable.

## N32L403K8Q7 pinout — QFN32 4×4

Pin 1 is top-left, numbering counter-clockwise, viewed from the top.
Alternate functions are abridged; LCD, ADC and analog functions are omitted.

| Pin | Name | Key alternate functions | Board use |
|---|---|---|---|
| 1 | VDD | — | |
| 2 | PD14 | OSC_IN | |
| 3 | PD15 | OSC_OUT | |
| 4 | NRST | — | not broken out |
| 5 | VDDA / VREF+ | — | |
| 6 | PA0 | USART2_CTS, LPUART_RX, TIM2_CH1, TIM5_CH1, SPI1_MISO, WKUP1 | |
| 7 | PA1 | USART2_RTS, LPUART_TX, TIM2_CH2, TIM5_CH2 | |
| 8 | PA2 | *(GPIO only)* | |
| 9 | PA3 | USART2_RX, LPUART_RX, TIM5_CH4, I2C2_SCL | |
| 10 | PA4 | USART1_TX, USART2_CK, I2C1_SCL, SPI1_NSS, DAC_OUT | |
| 11 | PA5 | USART1_RX, SPI1_SCK, I2C1_SDA | |
| 12 | PA6 | SPI1_MISO, TIM3_CH1, TIM1_BKIN, LPUART_CTS | |
| 13 | PA7 | SPI1_MOSI, TIM3_CH2, TIM1_CH1N, TIM8_CH1N | |
| 14 | PB0 | TIM1_CH2N, TIM3_CH3, TIM8_CH2N | **UART connector** |
| 15 | PB1 | UART4_RX, LPUART_RTS, TIM1_CH3N, TIM3_CH4 | **UART connector** |
| 16 | VSS | — | |
| 17 | VDD | — | |
| 18 | PA8 | USART1_CK, TIM1_CH1, I2C2_SDA, SPI1_NSS, MCO, WKUP0 | |
| 19 | PA9 | USART1_TX, TIM1_CH2, I2C2_SCL | |
| 20 | PA10 | USART1_RX, TIM1_CH3, I2C2_SDA, SPI1_SCK, SPI2_SCK | |
| 21 | PA11 | **USB_DM**, TIM1_CH4, SPI2_MISO, CAN_RX | USB (Type-C) |
| 22 | PA12 | **USB_DP**, TIM1_ETR, SPI2_MOSI, CAN_TX | USB (Type-C) |
| 23 | PA13 | **SWDIO**-JTMS, SPI2_NSS | **Output 7, outer pin** |
| 24 | PA14 | **SWCLK**-JTCK, USART2_CK, I2C1_SDA | **Output 7, centre pin** |
| 25 | PA15 | JTDI, TIM2_CH1, I2C1_SCL, SPI2_NSS, USART2_CTS | |
| 26 | PB3 | TIM2_CH2, SPI1_SCK, USART2_RTS, JTDO-TRACESWO | **Output 5** |
| 27 | PB4 | USART2_TX, UART5_TX, SPI1_MISO, TIM3_CH1, NJTRST | |
| 28 | PB5 | USART2_RX, UART5_RX, SPI1_MOSI, TIM3_CH2, LPTIM_IN1 | |
| 29 | PB6 | USART1_TX, I2C1_SCL, SPI1_NSS, SPI2_SCK, TIM4_CH1 | |
| 30 | PB7 | USART1_RX, I2C1_SDA, TIM4_CH2, LPTIM_IN2 | |
| 31 | BOOT0 / PD0 | TIM4_CH3, TIM4_CH4, I2C1_SCL/SDA, USART1_TX, CAN | |
| 32 | VSS | — | |
| 33 | VSS | exposed pad | |

Pins with **no** timer channel, so they cannot be servo outputs:
8 (PA2), 10 (PA4), 11 (PA5), 23 (PA13), 24 (PA14).
