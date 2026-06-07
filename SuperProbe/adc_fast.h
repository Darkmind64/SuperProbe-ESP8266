#pragma once
#include <stdint.h>

// Acquisition rapide ADC via system_adc_read_fast() du NONOS SDK ESP8266.
// adc_clk_div=8 → ~249 kHz ; 2048 échantillons en ~8 ms.
// Résolution FFT : 248 600 / 2048 ≈ 121 Hz/bin — Nyquist ≈ 124 kHz.
// Valeurs 10 bits (0-1023) dans les bits [9:0] de chaque uint16_t.
// Déclaré dans adc_fast.cpp (extern "C" non supporté dans les .ino Arduino).
void adc_sample_fast(uint16_t *buf, uint16_t count);
