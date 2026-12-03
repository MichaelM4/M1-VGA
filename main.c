#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/gpio.h"

#include "hardware/pio.h"
#include "hardware/irq.h"
#include "hardware/regs/intctrl.h"
#include "hardware/clocks.h"
#include "hardware/structs/systick.h"
#include "hardware/spi.h"

#include "defines.h"
#include "system.h"
#include "vga16_graphics.h"

uint8_t text_color = 15;

#define NUM_ROWS 16
#define NUM_COLS 64

uint8_t g_bySpiBuffer[256];

uint8_t g_byRequestBuffer[256];
volatile int g_nRequestSize;

uint8_t g_byDisplayLine[128];

#include "spi_slave.pio.h"

// Define any arbitrary GPIO pins
#define SPI_PIN_SCK  2   // Clock (Input from Master)
#define SPI_PIN_RX   3   // MOSI (Input from Master)
#define SPI_PIN_TX   4   // MISO (Output to Master)
#define SPI_PIN_CS   6   // Chip Select (Input from Master)

PIO  spi_pio = pio1;
uint spi_pio_sm;
uint spi_pio_offset;

///////////////////////////////////////////////////////////////////////////////
// API documentions is located at
// https://raspberrypi.github.io/pico-sdk-doxygen/
///////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// to get memory usage of the compilied program enter
//
//   size build/Floppy80.elf
//
// in a bash terminal window
//
// Output is
// - text gives you the size of the text segment (or code segment).
// - data gives you the size of the data segment.
// - bss gives you the size of the block started by symbol segment.
// - dec is the size of the text, data and bss size added together in decimal, and hex is the same number in hexadecimal.
///////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// GPIO NET        IN   OUT
//-----------------------------------------------------------------------------
// 0	
// 1    
// 2    CLK_SCLK    *      (Floppy80)
// 3    CMD_MOSI    *      (Floppy80)
//
// 4    DAT0_MISO        * (Floppy80)
// 5    DAT3_CS     *      (Floppy80)
// 6    
// 7    
//
// 8    
// 9    
// 10   
// 11   
//
// 12   
// 13   
// 14   CLK         *      PS/2 CLK
// 15   DATA        *      PS/2 data in
//
// 16   HSYNC            * 47 ohm resistor ---> VGA-Hsync
// 17   VSYNC            * 47 ohm resistor ---> VGA-Vsync
// 18   GREEN2           * VGA Green lo-bit --> 470 ohm resistor --> VGA_Green
// 19   GREEN1           * VGA Green hi_bit --> 330 ohm resistor --> VGA_Green
//
// 20   BLUE             * 330 ohm resistor ---> VGA-Blue 
// 21   RED              * 330 ohm resistor ---> VGA-Red 
// 22   
// 23   
//
// 24   
// 25   
// 26   
// 27   
//
// 28   
// 29	
// 30	
// 31	
//
//-----------------------------------------------------------------------------
void InitGPIO(void)
{
    gpio_init(PS2_CLK);
    gpio_set_dir(PS2_CLK, GPIO_IN);
    gpio_set_pulls(PS2_CLK, true, false);

    gpio_init(PS2_DATA);
    gpio_set_dir(PS2_DATA, GPIO_IN);
    gpio_set_pulls(PS2_DATA, true, false);

	gpio_init(DAT3_CS);
	gpio_set_dir(DAT3_CS, GPIO_IN);
}

///////////////////////////////////////////////////////////////////////////////
void pio_spi_slave_prepare_tx(PIO pio, uint sm, uint8_t tx_byte)
{
    // Left-align byte to MSB (bit 31) for MSB-first shifting
    pio_sm_put(pio, sm, ((uint32_t)tx_byte) << 24);
}

///////////////////////////////////////////////////////////////////////////////
void __not_in_flash_func(ServiceSPI)(void)
{
    uint8_t rx_byte = 0;
    uint8_t eop = false;
    uint8_t sop = true;
    int     rx_index = 0;

    while (1)
    {
        rx_byte = (uint8_t)pio_sm_get_blocking(spi_pio, spi_pio_sm);

        switch (rx_byte)
        {
            case ':':
                sop = true;
                eop = false;
                rx_index = 0;
                g_bySpiBuffer[rx_index] = rx_byte;
                ++rx_index;
                break;

            case '\n':
                break;

            case '\r':
                if (sop)
                {
                    eop = true;
                }

                break;

            default:
                if (rx_index < sizeof(g_bySpiBuffer))
                {
                    g_bySpiBuffer[rx_index] = rx_byte;
                    ++rx_index;
                }

                break;
        }

        if (sop && eop && rx_index) // received a complete frame
        {
            memcpy(g_byRequestBuffer, g_bySpiBuffer, rx_index);
            g_nRequestSize = rx_index;
            sop = false;
            eop = false;
        }
    }
}

///////////////////////////////////////////////////////////////////////////////
uint8_t DecodeHexChar(uint8_t c)
{
    if ((c >= '0') && (c <= '9'))
    {
        return (c - '0');
    }
    
    if ((c >= 'A') && (c <= 'F'))
    {
        return (c - 'A' + 10);
    }

    if ((c >= 'a') && (c <= 'f'))
    {
        return (c - 'a' + 10);
    }

    return 0;
}

///////////////////////////////////////////////////////////////////////////////
uint8_t DecodeHexByte(uint8_t* psz)
{
    uint8_t ret = 0;

    ret  = DecodeHexChar(*psz) << 4;
    ++psz;
    ret += DecodeHexChar(*psz);

    return ret;
}

///////////////////////////////////////////////////////////////////////////////
void ProcessDisplayLineRequest(uint8_t* psz)
{
    int x, y, n, i;

    x = DecodeHexByte(psz);
    psz += 2;
    y = DecodeHexByte(psz);
    psz += 2;
    
    if ((x >= NUM_COLS) || (y >= NUM_ROWS))
    {
        return;
    }

    n = DecodeHexByte(psz);
    psz += 2;

    if (n > (sizeof(g_byDisplayLine) - 1))
    {
        n = sizeof(g_byDisplayLine) - 1;
    }

    for (i = 0; i < n; ++i)
    {
        g_byDisplayLine[i] = DecodeHexByte(psz);
        psz += 2;
    }

    g_byDisplayLine[i] = 0;

    setTextSize(1);
    setTextColorBig(text_color, BLACK);

    int font = 1;

    if (font == 1)
    {
        setCursor(x * 6, y * 12);
        writeString80(g_byDisplayLine);
    }
    else
    {
        setCursor(x * 8, y * 15);
        writeStringBig(g_byDisplayLine);
    }
}

///////////////////////////////////////////////////////////////////////////////
void ProcessRequest(uint8_t* psz, int size)
{
    int code;

    if (*psz != ':')
    {
        return;
    }

    ++psz;

    code = DecodeHexByte(psz);
    psz += 2;

    switch (code)
    {
        case 1:
            ProcessDisplayLineRequest(psz);
            break;
    }
}

///////////////////////////////////////////////////////////////////////////////
// Interrupt handler called whenever CS rises (end of frame or early abort)
void cs_rising_isr(uint gpio, uint32_t events)
{
    if (gpio == SPI_PIN_CS && (events & GPIO_IRQ_EDGE_RISE))
    {
        // Guard against noise/ringing: only reset if CS is actually still HIGH
        if (!gpio_get(SPI_PIN_CS))
        {
            return;
        }
        
        // Restart SM to entry_point (mov isr, null clears partial bits),
        // but DO NOT clear the RX FIFO so completed bytes are preserved!
        pio_sm_set_enabled(spi_pio, spi_pio_sm, false);
        pio_sm_restart(spi_pio, spi_pio_sm);
        pio_sm_exec(spi_pio, spi_pio_sm, pio_encode_jmp(spi_pio_offset + spi_slave_arbitrary_offset_entry_point));
        pio_sm_set_enabled(spi_pio, spi_pio_sm, true);
    }
}

///////////////////////////////////////////////////////////////////////////////
void InitSpiPio(void)
{
    // 1. Force a clean hardware reset of PIO1 before configuring anything
    reset_block(RESETS_RESET_PIO1_BITS);
    unreset_block_wait(RESETS_RESET_PIO1_BITS);

    // 2. Configure CS pull-up early and let the line settle before starting PIO
    gpio_init(SPI_PIN_CS);
    gpio_set_dir(SPI_PIN_CS, GPIO_IN);
    gpio_pull_up(SPI_PIN_CS);
    busy_wait_us(100);
    
    // 3. Load and initialize PIO SPI slave (keep SM disabled until IRQ & FIFO are ready)
    spi_pio_sm     = pio_claim_unused_sm(spi_pio, true);
    spi_pio_offset = pio_add_program(spi_pio, &spi_slave_arbitrary_program);
    spi_slave_arbitrary_init(spi_pio, spi_pio_sm, spi_pio_offset, SPI_PIN_RX, SPI_PIN_TX, SPI_PIN_SCK, SPI_PIN_CS);
    pio_sm_set_enabled(spi_pio, spi_pio_sm, false);

    // 4. Clear any stale GPIO IRQ latched during SWD flashing before enabling the interrupt
    gpio_acknowledge_irq(SPI_PIN_CS, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL);
    gpio_set_irq_enabled_with_callback(SPI_PIN_CS, GPIO_IRQ_EDGE_RISE, true, &cs_rising_isr);

    // 5. Reset SM cleanly to entry_point, pre-load TX FIFO, and start
    pio_sm_restart(spi_pio, spi_pio_sm);
    pio_sm_exec(spi_pio, spi_pio_sm, pio_encode_jmp(spi_pio_offset + spi_slave_arbitrary_offset_entry_point));
    pio_sm_set_enabled(spi_pio, spi_pio_sm, true);
}

///////////////////////////////////////////////////////////////////////////////
int main()
{
    stdio_init_all();

    InitGPIO();
    InitVars();
    initVGA();
    InitSpiPio();

    setTextSize(1);
    setTextColorBig(text_color, BLACK);
    setCursor(6, 12);
    writeString80("Waiting for text from the Floppy80");

    multicore_launch_core1(ServiceSPI);

    while (true)
    {
        if (g_nRequestSize)
        {
            ProcessRequest(g_byRequestBuffer, g_nRequestSize);
            g_nRequestSize = 0;
        }
    }
}
