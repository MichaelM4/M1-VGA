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

#define NUM_SPI_BUFFERS 4
#define SPI_BUFFER_SIZE 256

uint8_t g_bySpiBuffer[NUM_SPI_BUFFERS][SPI_BUFFER_SIZE];
int g_nActiveSpiBuffer = 0;

uint8_t g_byRequestBuffer[SPI_BUFFER_SIZE+1];
volatile int g_nRequestIndex = -1;

uint8_t g_byBinaryBuffer[SPI_BUFFER_SIZE/2];

#include "spi_slave.pio.h"

volatile uint    g_rx_byte_count = 0;
volatile uint    g_errors = 0;
volatile uint8_t g_status = 0;

#define MAX_COLS 132
#define MAX_ROWS 24

uint8_t g_byDisplayBuffer[MAX_ROWS][MAX_COLS];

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
// 9    LED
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
    gpio_set_pulls(DAT3_CS, true, false);

    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
 	gpio_put(LED_PIN, 0);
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
        while (!spi_slave_read_byte(&rx_byte));

        if (g_nRequestIndex != g_nActiveSpiBuffer)
        {
            ++g_rx_byte_count;

            switch (rx_byte)
            {
                case ':':
                    sop = true;
                    eop = false;
                    rx_index = 0;
                    g_bySpiBuffer[g_nActiveSpiBuffer][rx_index] = rx_byte;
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
                    if (rx_index < (sizeof(g_bySpiBuffer[0])-1))
                    {
                        g_bySpiBuffer[g_nActiveSpiBuffer][rx_index] = rx_byte;
                        ++rx_index;
                    }

                    break;
            }
        }
        else
        {
            sop = false;
            eop = false;
            rx_index = 0;
        }
    
        if (sop && eop && rx_index) // received a complete frame
        {
            // double buffer rx data and process in forground and not here
            // memcpy(g_byRequestBuffer, g_bySpiBuffer, rx_index);
            g_bySpiBuffer[g_nActiveSpiBuffer][rx_index] = 0;
            g_nRequestIndex = g_nActiveSpiBuffer;
            sop = false;
            eop = false;
            rx_index = 0;

            ++g_nActiveSpiBuffer;

            if (g_nActiveSpiBuffer >= NUM_SPI_BUFFERS)
            {
                g_nActiveSpiBuffer = 0;
            }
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
void ProcessDisplayLineRequest(uint8_t* pby, int decode_size)
{
    uint x, y, n;

    if (decode_size < 4)
    {
        return;
    }

    x = *pby;
    ++pby;
    y = *pby;
    ++pby;
    
    if ((x >= NUM_COLS) || (y >= NUM_ROWS))
    {
        return;
    }

    n = *pby;
    ++pby;

    if ((n >= (decode_size-3)) || (n >= sizeof(g_byDisplayBuffer[0])))
    {
        return;
    }

    *(pby+n) = 0;

    if (memcmp(g_byDisplayBuffer[y], pby, n) == 0) // then the text has not changed
    {
        return;
    }
    
    if ((n < sizeof(g_byDisplayBuffer[0])) && (y < MAX_ROWS))
    {
        memcpy(g_byDisplayBuffer[y], pby, n);
    }

    setTextSize(1);
    setTextColorBig(text_color, BLACK);
    setCursor(x * 6, y * 12);
    writeString80(pby);
}

///////////////////////////////////////////////////////////////////////////////
void ProcessStatusRequest(uint8_t* pby)
{
    g_status = *pby;

    if (*pby & 0x01)
    {
 	    gpio_put(LED_PIN, 1);
    }
    else
    {
     	gpio_put(LED_PIN, 0);
    }
}

///////////////////////////////////////////////////////////////////////////////
int DecodeRequest(uint8_t* pszSrc, uint8_t* pbyDest, int nDestSize)
{
    uint8_t cs = 0;
    uint8_t by;
    int     nDecodeSize = 0;
    int     nSrcLen = strlen(pszSrc);

    nSrcLen -= 2; // don't include the checksum

    while ((nSrcLen > 0) && (nDestSize > 0))
    {
        by = DecodeHexByte(pszSrc);
        pszSrc += 2;

        cs += by;
        ++nDecodeSize;

        *pbyDest = by;
        ++pbyDest;

        nSrcLen -= 2;
        --nDestSize;
    }

    // less than 0 -> odd number of characters which is an error
    // greater than 0 -> not enough room in destination buffer
    if (nSrcLen != 0)
    {
        return -1;
    }

    // verify check sum
    cs = ~cs + 1; // final cs calculation
    by = DecodeHexByte(pszSrc); // decode cs

    if (cs != by) // then checksums do not match
    {
        return -1;
    }

    // null terminate in case it is a string
    *pbyDest = 0;

    return nDecodeSize;
}

///////////////////////////////////////////////////////////////////////////////
void ProcessRequest(uint8_t* psz)
{
    if (*psz != ':')
    {
        return;
    }

    ++psz;

    int size = DecodeRequest(psz, g_byBinaryBuffer, sizeof(g_byBinaryBuffer));

    if (size < 0)
    {
        int len = strlen(psz);
        uint8_t c = *(psz+64);

        fillRect(0, 30*12, 639, 32*12, BLACK);

        *(psz+64) = 0;
        setCursor(6, 30*12);
        writeString80(psz);

        if (len > 64)
        {
            *(psz+64)  = c;
            setCursor(6, 31*12);
            writeString80(psz+64);
        }

        ++g_errors;
        return;
    }

    g_rx_byte_count = 0;

    switch (g_byBinaryBuffer[0])
    {
        case 1:
            ProcessDisplayLineRequest(g_byBinaryBuffer+1, size);
            break;

        case 2:
            ProcessStatusRequest(g_byBinaryBuffer+1);
            break;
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
    busy_wait_us(1000);
    
    // 3. Load and initialize PIO SPI slave (keep SM disabled until IRQ & FIFO are ready)
    spi_slave_init(pio1);
}

///////////////////////////////////////////////////////////////////////////////
void ShowStats(void)
{
    static uint    prev_rx_count = 0;
    static uint    prev_errors = 0; 
    static uint8_t prev_status = 0;
    char buf[128];

    if ((g_rx_byte_count - prev_rx_count) > 10000)
    {
        sprintf(buf, "RX bytes: %-8u", g_rx_byte_count);
        prev_rx_count = g_rx_byte_count;

        setCursor(6, 26*12);
        writeString80(buf);
    }
    
    if (g_errors != prev_errors)
    {
        sprintf(buf, "Decode errors: %-8u", g_errors);
        prev_errors = g_errors;

        setCursor(6, 27*12);
        writeString80(buf);
    }

    if (prev_status != g_status)
    {
        sprintf(buf, "Status: 0x%02X", g_status);
        setCursor(6, 28*12);
        writeString80(buf);
        prev_status = g_status;
    }
}

///////////////////////////////////////////////////////////////////////////////
void restart_pio_sm(PIO pio, uint sm, uint offset)
{
    // 1. Pause the state machine
    pio_sm_set_enabled(pio, sm, false);

    // 2. Clear the TX and RX FIFOs
    pio_sm_clear_fifos(pio, sm);

    // 3. Reset internal SM state (shift counters, clock divider, etc.)
    pio_sm_restart(pio, sm);

    // 4. Force the Program Counter (PC) back to the start of the program
    pio_sm_exec(pio, sm, pio_encode_jmp(offset));

    // 5. Re-enable the state machine
    pio_sm_set_enabled(pio, sm, true);
}

///////////////////////////////////////////////////////////////////////////////
// g_rx_byte_count increments for each byte received from the pio spi state  machine
// it is reset to 0 on each successfully decoded request.
// if ig gets too big (say over 100000) we will assume that there is a problem
// with the transfers and reset the pio spi state machine
void monitor_system(void)
{
    if (g_rx_byte_count < 100000)
    {
        return;
    }

    // if here assume we are not synchronized to each byte transfer
    uint32_t sm_mask = (1u << spi_slave_rx_sm) | (1u << spi_slave_tx_sm);

    // 1. Pause both state machines simultaneously
    pio_set_sm_mask_enabled(spi_slave_pio, sm_mask, false);

    // 2. Immediately force TX (GPIO 4) back to tri-state (input) so it doesn't hold the bus
    pio_sm_set_consecutive_pindirs(spi_slave_pio, spi_slave_tx_sm, SPI_PIN_TX, 1, false);

    // 3. Clear stale data from both TX and RX FIFOs
    pio_sm_clear_fifos(spi_slave_pio, spi_slave_rx_sm);
    pio_sm_clear_fifos(spi_slave_pio, spi_slave_tx_sm);

    // 4. Reset internal shift counters, OSR/ISR, and clock dividers
    pio_sm_restart(spi_slave_pio, spi_slave_rx_sm);
    pio_sm_restart(spi_slave_pio, spi_slave_tx_sm);

    // 5. Point both Program Counters back to the start of their respective programs
    pio_sm_exec(spi_slave_pio, spi_slave_rx_sm, pio_encode_jmp(spi_slave_rx_offset));
    pio_sm_exec(spi_slave_pio, spi_slave_tx_sm, pio_encode_jmp(spi_slave_tx_offset));

    // 6. Restart both state machines on the exact same clock cycle
    pio_enable_sm_mask_in_sync(spi_slave_pio, sm_mask);

    g_rx_byte_count = 0;
}

///////////////////////////////////////////////////////////////////////////////
int main()
{
    stdio_init_all();

   	memset(g_byDisplayBuffer, 0, sizeof(g_byDisplayBuffer));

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
        if (g_nRequestIndex >= 0)
        {
            int index = g_nRequestIndex;
            g_nRequestIndex = -1;
            strcpy_s(g_byRequestBuffer, sizeof(g_byRequestBuffer)-1, g_bySpiBuffer[index]);
            g_byRequestBuffer[sizeof(g_byRequestBuffer)-1] = 0;
            ProcessRequest(g_byRequestBuffer);
            memset(g_byRequestBuffer, 0, sizeof(g_byRequestBuffer));
        }

        ShowStats();
        monitor_system();
    }
}
