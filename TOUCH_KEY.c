

/*============================================================================
 * BS66F360C  TOUCH DIAGNOSTIC   (KEY1 = PB4, LED = PA6 active HIGH)
 *
 *  Step 1 : 3 slow blinks            -> MCU, clock and LED are OK
 *  Step 2 : error code (repeating)   -> 2 blinks = scan timeout
 *                                       3 blinks = C/F counter overflow
 *                                       4 blinks = count = 0 (key OSC not running)
 *  Step 3 : 1 long blink (1s)        -> calibration done, ready
 *  Step 4 : LED ON while touching    -> touch detected (very sensitive ~0.8%)
 *  Step 5 : after release, LED blinks N times -> N = max change in percent
 *===========================================================================*/
#include "BS66F360C.h"
#include "unbonded_init.h"

#define TK_TIMEBASE_FSYS     1      /* 1 = time slot clock fSYS/4, 0 = reference OSC */
#define TK_FREQ_SEL          0x01   /* 00=1MHz 01=3MHz 10=7MHz 11=11MHz              */
#define TK_TIMESLOT_PRELOAD  0x00
#define TK_REF_CAP           0x200  /* only for TK_TIMEBASE_FSYS=0 (0x000..0x3FF)    */
#define TK_SCANS_PER_SAMPLE  4

#define TKC0_TKRCOV   0x40
#define TKC0_TKST     0x20
#define TKC0_TKCFOV   0x10
#define TKC0_TKMOD    0x02
#define TKC0_STOP     (TKC0_TKMOD)
#define TKC0_START    (TKC0_TKMOD | TKC0_TKST)

#define TKC1_VALUE    (0x10 | 0x0C | TK_FREQ_SEL)
#define TKM0C0_VALUE  0x10
#if TK_TIMEBASE_FSYS
  #define TKM0C1_VALUE  0x91        /* M0TSS=1 | M0KOEN=1 | M0K1EN=1            */
#else
  #define TKM0C1_VALUE  0x31        /* M0TSS=0 | M0ROEN=1 | M0KOEN=1 | M0K1EN=1 */
#endif
#define TKM0C2_VALUE  0xE4

#define ERR_NONE      0
#define ERR_TIMEOUT   1             /* -> 2 blinks */
#define ERR_OVERFLOW  2             /* -> 3 blinks */
#define ERR_ZERO      3             /* -> 4 blinks */

#define TOUCH_SENSITIVITY_SHIFT  5
#define TOUCH_MIN_THRESHOLD      4

volatile unsigned int  g_raw;
volatile unsigned int  g_base;
volatile unsigned int  g_delta;
volatile unsigned char g_err;
volatile unsigned char g_pct;
volatile unsigned char LED_State = 0;

/*------------------------------ helpers ------------------------------------*/
static void delay_ms(unsigned int ms)          /* approximate @ 16MHz */
{
    volatile unsigned int j;
    while (ms--)
    {
        GCC_CLRWDT();
        for (j = 0; j < 300; j++)
        {
        }
    }
}

static void blink(unsigned char n, unsigned int on_ms, unsigned int off_ms)
{
    while (n--)
    {
        _pa6 = 1;
        delay_ms(on_ms);
        _pa6 = 0;
        delay_ms(off_ms);
    }
}

static void error_loop(void)
{
    while (1)
    {
        blink(g_err + 1, 150, 200);
        delay_ms(1500);
    }
}

/*------------------------------ init ---------------------------------------*/
static void sys_clock_init(void)
{
    _wdtc  = 0x57;
    _hircc = 0x09;
    while ((_hircc & 0x02) == 0)
    {
        GCC_CLRWDT();
    }
    _scc   = 0x00;
}

static void gpio_init(void)
{
    _pa6   = 0;
    _pac6  = 0;
    _papu &= 0xBF;
    _pawu &= 0xBF;
    _sledc = (_sledc & 0xFC) | 0x03;

    _pbpu &= 0xEF;
    _pbs1  = (_pbs1 & 0xFC) | 0x02;
}

static void touch_init(void)
{
    _intc0   &= 0xB7;
    _tkc0     = TKC0_STOP;
    _tkc1     = TKC1_VALUE;
    _tktmr    = TK_TIMESLOT_PRELOAD;
    _tkm0c0   = TKM0C0_VALUE;
    _tkm0c2   = TKM0C2_VALUE;
    _tkm0rol  = (unsigned char)(TK_REF_CAP & 0xFF);
    _tkm0roh  = (unsigned char)((TK_REF_CAP >> 8) & 0x03);
    _tkm0c1   = TKM0C1_VALUE;
}

/*------------------------------ touch scan ---------------------------------*/
static unsigned int tk_scan_once(void)
{
    unsigned int count;
    unsigned int timeout = 0;

    _tkc0   = TKC0_STOP;
    _tkm0c1 = TKM0C1_VALUE;
    _tkc0   = TKC0_START;

    while ((_tkc0 & TKC0_TKRCOV) == 0)
    {
        GCC_CLRWDT();
        if (++timeout == 0xFFFF)
        {
            _tkc0 = TKC0_STOP;
            g_err = ERR_TIMEOUT;
            return 0;
        }
    }

    count = _tkm016dh;
    count = (count << 8) | _tkm016dl;

    if (_tkc0 & TKC0_TKCFOV)
    {
        _tkc0 = TKC0_STOP;
        g_err = ERR_OVERFLOW;
        return 0;
    }

    _tkc0   = TKC0_STOP;
    _intc0 &= 0xBF;

    if (count == 0)
    {
        g_err = ERR_ZERO;
    }
    return count;
}

static unsigned int tk_read_sample(void)
{
    unsigned long sum = 0;
    unsigned int  s;
    unsigned char i;

    for (i = 0; i < TK_SCANS_PER_SAMPLE; i++)
    {
        s = tk_scan_once();
        if (s == 0)
        {
            return 0;
        }
        sum += s;
    }
    return (unsigned int)(sum / TK_SCANS_PER_SAMPLE);
}

/*------------------------------ main ---------------------------------------*/
void main(void)
{
    unsigned long tmp;
    unsigned int  th_on;
    unsigned int  th_off;
    unsigned int  max_delta = 0;
    unsigned char touching  = 0;
    unsigned char rel_cnt   = 0;
    unsigned char drift     = 0;
    unsigned char n;
    unsigned char i;

    sys_clock_init();
    gpio_init();
    touch_init();
    g_err = ERR_NONE;
    g_pct = 0;

    /* Step 1 : LED test */
    blink(3, 300, 300);
    delay_ms(1000);

    /* Step 2 : scan test + settle */
    for (i = 0; i < 16; i++)
    {
        if (tk_read_sample() == 0)
        {
            error_loop();
        }
    }

    /* Step 3 : calibration */
    tmp = 0;
    for (i = 0; i < 8; i++)
    {
        g_raw = tk_read_sample();
        if (g_raw == 0)
        {
            error_loop();
        }
        tmp += g_raw;
    }
    g_base = (unsigned int)(tmp >> 3);

    _pa6 = 1;
    delay_ms(1000);
    _pa6 = 0;

    /* Step 4 / 5 */
	    while (1)
	    {
	        GCC_CLRWDT();
	
	        g_raw = tk_read_sample();
	
	        if (g_raw == 0)
	        {
	            error_loop();
	        }
	
	        g_delta = (g_raw < g_base) ? (g_base - g_raw) : 0;
	
	        th_on = g_base >> TOUCH_SENSITIVITY_SHIFT;       // Touch threshold ~0.8%
	
	        if (th_on < TOUCH_MIN_THRESHOLD)
	        {
	            th_on = TOUCH_MIN_THRESHOLD;
	        }
	
	        th_off = th_on >> 1;
	
	        /* Touch detected */
	        if (g_delta >= th_on)
	        {
	            if (touching == 0)
	            {
	                touching = 1;
	
	                /* Toggle LED */
	                LED_State = !LED_State;
	
	                if (LED_State)
	                    _pa6 = 1;
	                else
	                    _pa6 = 0;
	            }
	
	            rel_cnt = 0;
	        }
	
	        /* Touch released */
	        else
	        {
	            if (touching)
	            {
	                if (g_delta < th_off)
	                {
	                    if (++rel_cnt >= 5)
	                    {
	                        touching = 0;
	                        rel_cnt = 0;
	                    }
	                }
	                else
	                {
	                    rel_cnt = 0;
	                }
	            }
	
	            /* Baseline tracking */
	            else
	            {
	                if (g_raw > g_base)
	                {
	                    g_base += ((g_raw - g_base) >> 3) + 1;
	                    drift = 0;
	                }
	                else if (g_delta != 0)
	                {
	                    if (++drift >= 8)
	                    {
	                        drift = 0;
	                        g_base--;
	                    }
	                }
	            }
	        }
	    }
}