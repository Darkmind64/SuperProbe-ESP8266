#include "adc_fast.h"

// system_adc_read_fast : fonction NONOS SDK ESP8266, non déclarée dans les
// headers Arduino (user_interface.h).  extern "C" ici pour que le linker
// trouve le symbole C (non manglé) dans la bibliothèque SDK.
// adc_clk_div=8 → horloge ADC ≈ 26 MHz / 8 = 3,25 MHz → ~249 kHz réel.
extern "C" void system_adc_read_fast(uint16_t *adc_addr, uint16_t adc_num,
                                     uint8_t adc_clk_div);

void adc_sample_fast(uint16_t *buf, uint16_t count) {
    system_adc_read_fast(buf, count, 8);
}
