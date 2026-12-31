#ifndef FFT_FEATURES_H_
#define FFT_FEATURES_H_

#include <stdbool.h>
#include <stdint.h>
#include "sensor_interface.h"

/* Machine-state classes produced by the (rule-based, pre-TinyML) classifier.
 * Codes are the payload status byte values. */
typedef enum {
    CLASS_NORMAL = 0,
    CLASS_IMBALANCE = 1,
    CLASS_MISALIGNMENT = 2,
    CLASS_BEARING = 3,
    CLASS_SENSOR_FAULT = 4, /* set by main.c: no trustworthy sensor data */
} fault_class_t;

typedef struct {
    float rms_x_mg;
    float rms_y_mg;
    float rms_z_mg;
    float rms_resultant_mg;
    float crest_factor;
    float dominant_freq_hz;
    float energy_1x_ratio; /* fraction of power near 1x rotation freq */
    float energy_2x_ratio; /* fraction of power near 2x rotation freq */
    float band_rms_mg;     /* RMS between ~90 and ~200 Hz */
    float energy_hf_ratio; /* fraction of power above ~100 Hz */
    fault_class_t fault_class;
    uint8_t confidence_pct;
} fft_features_t;

/* Mean removal, Hann window, 256-point FFT per axis, summed power spectrum,
 * time/frequency features and rule-based classification. Window must hold
 * SENSOR_WINDOW_SIZE samples. */
void fft_features_compute(const sensor_sample_t *samples, fft_features_t *features);

/* Teach the classifier what this machine sounds like when healthy: pass the RMS
 * measured with the DC motor running and no fault injected. 0 forgets it. */
void fft_features_set_baseline(float rms_mg, float band_mg);

#define FFT_MEDIAN_MAX 32u
float fft_features_median(const float *values, uint32_t count);
/* Feed one window's total and fault-band RMS; true when either recent median is
 * above its alarm level. */
bool fft_features_over_baseline(float rms_mg, float band_mg);

#endif /* FFT_FEATURES_H_ */
