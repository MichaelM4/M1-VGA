
#ifndef _H_DEFINES_
#define _H_DEFINES_

#pragma GCC optimize ("O0")
// #pragma GCC optimize ("O3")

#include <stdio.h>

typedef signed char        	int8_t;
typedef unsigned char		uint8_t;
typedef short              	int16_t;
typedef unsigned short     	uint16_t;
typedef long               	int32_t;
typedef unsigned long      	uint32_t;
typedef long long          	int64_t;
typedef unsigned long long 	uint64_t;

typedef unsigned char		byte;
typedef unsigned short     	word;
typedef unsigned long      	dword;

#define SizeOfArray(x) (sizeof(x) / sizeof(x[0]))

// set to 1 to enable capture of bus activity logging to sd-card
#define ENABLE_TRACE_LOG 0

#define CLK_SCLK      2
#define CMD_MOSI      3
#define DAT0_MISO     4
#define DAT3_CS       5

#define SYNC_PIN      7

#define LED_PIN       9

#define PS2_CLK       14
#define PS2_DATA      15

///////////////////////////////////////////////////////////////////////////////////////////////////

#define get_gpio_data_byte() (sio_hw->gpio_in >> D0_PIN)
#define get_gpio(gpio)       (sio_hw->gpio_in & (1u << gpio))
#define set_gpio(gpio)        sio_hw->gpio_set = 1u << gpio
#define clr_gpio(gpio)        sio_hw->gpio_clr = 1u << gpio
#define set_bus_as_output()   sio_hw->gpio_oe_set = 0xFF << D0_PIN
#define set_bus_as_input()    sio_hw->gpio_oe_clr = 0xFF << D0_PIN
#define put_byte_on_bus(data) sio_hw->gpio_togl = (sio_hw->gpio_out ^ (data << D0_PIN)) & (0xFF << D0_PIN)

// #define get_gpio_data_byte()  gpio_get_all() >> D0_PIN
// #define get_gpio(gpio)        gpio_get(gpio)
// #define set_gpio(gpio)        gpio_put(gpio, 1)
// #define clr_gpio(gpio)        gpio_put(gpio, 0)
// #define set_bus_as_output()   gpio_set_dir_out_masked(0xFF << D0_PIN)
// #define set_bus_as_input()    gpio_set_dir_in_masked(0xFF << D0_PIN)
// #define put_byte_on_bus(data) gpio_put_masked(0xFF << D0_PIN, data << D0_PIN)

///////////////////////////////////////////////////////////////////////////////////////////////////

// Low Power Timer Overflow Rates in Hz
#define TIMER_OVERFLOW_RATE 2000

///////////////////////////////////////////////////////////////////////////////////////////////////
// generic defines/equates

#ifndef TRUE
	#define FALSE	0
	#define TRUE	1
#endif

#ifndef true
	#define false	0
	#define true	1
#endif

#ifndef MAX_PATH
  #define MAX_PATH 64
#endif

///////////////////////////////////////////////////////////////////////////////////////////////////
// typedefs

typedef struct {
   uint64_t nSectorsTotal;
   uint64_t nSectorsFree;
   uint64_t nSectorSize;

   uint32_t nClustersTotal;
   uint32_t nClustersFree;
   uint32_t nClustersUsed;
   uint32_t nClustersBad;
   uint32_t nClusterSize;
} F_SPACE;

///////////////////////////////////////////////////////////////////////////////////////////////////
// enumerations

///////////////////////////////////////////////////////////////////////////////////////////////////
// global variables

//-----------------------------------------------------------------------------
// counter for real time clock (RTC).

extern volatile uint8_t sd_byCardInialized;

///////////////////////////////////////////////////////////////////////////////////////////////////

void InitVars(void);

///////////////////////////////////////////////////////////////////////////////////////////////////

#endif
