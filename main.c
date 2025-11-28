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
uint8_t g_byVideoBuffer[NUM_ROWS*NUM_COLS];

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
	gpio_pull_up(DAT3_CS);

    gpio_init(SYNC_PIN);
    gpio_set_dir(SYNC_PIN, GPIO_IN);
    gpio_pull_up(SYNC_PIN);
}

///////////////////////////////////////////////////////////////////////////////
void initSPI(void)
{
    spi_init(spi0, 1000 * 1000);
    spi_set_slave(spi0, true);
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(CLK_SCLK, GPIO_FUNC_SPI);
    gpio_set_function(CMD_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(DAT0_MISO, GPIO_FUNC_SPI);
    gpio_set_function(DAT3_CS, GPIO_FUNC_SPI);
}

///////////////////////////////////////////////////////////////////////////////
void ServiceSPI(void)
{
    static bool sync = true;

    uint8_t out_buf[32];
    uint8_t in_buf[32];

    if (sync)
    {
        // wait for SYNC to go high
        while (!gpio_get(SYNC_PIN));

        // wait for SYNC to go low
        while (gpio_get(SYNC_PIN));

        // sync = false;
    }

    if (!spi_is_readable(spi0))
    {
        return;
    }

    in_buf[0] = 0;
    spi_read_blocking(spi0, 0xFF, in_buf, 16);

    if (in_buf[0] != 1)
    {
        return;
    }

    int x = in_buf[1];
    int y = in_buf[2];

    if ((x >= NUM_COLS) || (y >= NUM_ROWS))
    {
        return;
    }

    if (memcmp(g_byVideoBuffer+y*NUM_COLS+x, in_buf+3, 8) == 0)
    {
        return;
    }

    memcpy(g_byVideoBuffer+y*NUM_COLS+x, in_buf+3, 8);

    in_buf[11] = 0;

    setTextSize(1);
    setTextColorBig(text_color, BLACK);

    int font = 0;

    if (font == 1)
    {
        setCursor(x * 6, y * 12);
        writeString80(in_buf+3);
    }
    else
    {
        setCursor(x * 8, y * 15);
        writeStringBig(in_buf+3);
    }
}

///////////////////////////////////////////////////////////////////////////////
int main()
{
    stdio_init_all();

    memset(g_byVideoBuffer, 0, sizeof(g_byVideoBuffer));
    InitGPIO();
    InitVars();
    initVGA();
    initSPI();

    while (true)
    {
        ServiceSPI();
    }
}
