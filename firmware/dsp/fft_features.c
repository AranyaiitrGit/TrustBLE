/******************************************************************************
 * FFT-based vibration features + rule-based fault classification.
 * Self-contained 256-point radix-2 FFT (CMSIS-DSP can replace it later
 * without changing this interface). Rotation reference is 25 Hz (1500 rpm).
 ******************************************************************************/

#include "fft_features.h"
#include "ml_model.h"
#include <stddef.h>
#include <string.h>
#include <math.h>

#define FFT_SIZE        SENSOR_WINDOW_SIZE          /* 256 */
#define ROTATION_HZ     25.0f
#define BIN_HZ          ((float)SENSOR_SAMPLE_RATE_HZ / (float)FFT_SIZE)
#define F1_BIN          6u                          /* 25 Hz -> bin 6.4 */
#define HF_BIN          26u                         /* >= ~102 Hz */

/* With a learned baseline, a window is NORMAL up to baseline * RATIO + MARGIN. */
#define BASELINE_RATIO     2.0f
/* The injected fault (coin motor, ~115-180 Hz) sits where the DC motor has
 * little energy, while the DC motor's own level drifts by up to 1.7x. */
#define FAULT_BAND_LO_BIN  23u /* ~90 Hz */
#define FAULT_BAND_HI_BIN  51u /* ~200 Hz */
#define BAND_RATIO         3.0f
/* The DC motor gives one-off spikes of 2x and more, so the baseline rule judges
 * the median of the last few windows (about 2.5 s), not a single window. */
#define SMOOTH_WINDOWS     9u
#define BASELINE_MARGIN_MG 30.0f

static float s_baseline_mg = 0.0f;
static float s_recent[SMOOTH_WINDOWS];
static float s_recent_band[SMOOTH_WINDOWS];
static float s_band_baseline_mg = 0.0f;
static uint32_t s_recent_count, s_recent_next;

float fft_features_median(const float *values, uint32_t count)
{
    float sorted[FFT_MEDIAN_MAX];
    if (count == 0 || count > FFT_MEDIAN_MAX) {
        return 0.0f;
    }
    for (uint32_t i = 0; i < count; i++) { /* insertion sort */
        uint32_t j = i;
        for (; j > 0 && sorted[j - 1] > values[i]; j--) {
            sorted[j] = sorted[j - 1];
        }
        sorted[j] = values[i];
    }
    return (count & 1u) ? sorted[count / 2] : 0.5f * (sorted[count / 2 - 1] + sorted[count / 2]);
}

bool fft_features_over_baseline(float rms_mg, float band_mg)
{
    s_recent[s_recent_next] = rms_mg;
    s_recent_band[s_recent_next] = band_mg;
    s_recent_next = (s_recent_next + 1u) % SMOOTH_WINDOWS;
    if (s_recent_count < SMOOTH_WINDOWS) {
        s_recent_count++;
    }
    return fft_features_median(s_recent_band, s_recent_count) >
               s_band_baseline_mg * BAND_RATIO + BASELINE_MARGIN_MG ||
           fft_features_median(s_recent, s_recent_count) >
               s_baseline_mg * BASELINE_RATIO + BASELINE_MARGIN_MG;
}

void fft_features_set_baseline(float rms_mg, float band_mg)
{
    s_baseline_mg = rms_mg;
    s_band_baseline_mg = band_mg;
    s_recent_count = 0;
    s_recent_next = 0;
}

typedef struct {
    float re;
    float im;
} cplx_t;

static void fft256(cplx_t *x)
{
    /* Bit-reversal permutation. */
    for (uint32_t i = 1, j = 0; i < FFT_SIZE; i++) {
        uint32_t bit = FFT_SIZE >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            cplx_t tmp = x[i];
            x[i] = x[j];
            x[j] = tmp;
        }
    }

    /* Iterative butterflies. */
    for (uint32_t len = 2; len <= FFT_SIZE; len <<= 1) {
        float ang = -2.0f * 3.14159265358979f / (float)len;
        float wlen_re = cosf(ang);
        float wlen_im = sinf(ang);
        for (uint32_t i = 0; i < FFT_SIZE; i += len) {
            float w_re = 1.0f, w_im = 0.0f;
            for (uint32_t k = 0; k < len / 2; k++) {
                cplx_t u = x[i + k];
                cplx_t v;
                v.re = x[i + k + len / 2].re * w_re - x[i + k + len / 2].im * w_im;
                v.im = x[i + k + len / 2].re * w_im + x[i + k + len / 2].im * w_re;
                x[i + k].re = u.re + v.re;
                x[i + k].im = u.im + v.im;
                x[i + k + len / 2].re = u.re - v.re;
                x[i + k + len / 2].im = u.im - v.im;
                float next_re = w_re * wlen_re - w_im * wlen_im;
                float next_im = w_re * wlen_im + w_im * wlen_re;
                w_re = next_re;
                w_im = next_im;
            }
        }
    }
}

#define ML_SMOOTH 5u /* windows, about 1.3 s */

/* TinyML: score from the summed power spectrum, median of the last few windows. */
static float ml_score(const float *power)
{
    static float recent[ML_SMOOTH];
    static uint32_t count, next;
    /* 2 / (FFT_SIZE * sum(hann^2)), so a band value is its RMS in mg. */
    const float scale = 2.0f / ((float)FFT_SIZE * 95.625f);
    float score = ML_BIAS;

    for (uint32_t k = 0; k < ML_BANDS; k++) {
        float sum = 0.0f;
        for (uint32_t b = 0; b < FFT_SIZE / 2; b++) {
            float hz = (float)b * BIN_HZ;
            if (hz >= ML_LO_HZ[k] && hz < ML_HI_HZ[k]) {
                sum += power[b];
            }
        }
        float x = logf(sqrtf(sum * scale) + 1.0f);
        score += ML_W[k] * (x - ML_MEAN[k]) / ML_STD[k];
    }
    recent[next] = score;
    next = (next + 1u) % ML_SMOOTH;
    if (count < ML_SMOOTH) {
        count++;
    }
    return fft_features_median(recent, count);
}

static uint8_t confidence_from_ratio(float ratio)
{
    int conf = 50 + (int)(ratio * 45.0f);
    if (conf > 98) {
        conf = 98;
    }
    if (conf < 50) {
        conf = 50;
    }
    return (uint8_t)conf;
}

void fft_features_compute(const sensor_sample_t *samples, fft_features_t *features)
{
    memset(features, 0, sizeof(*features));

    float mean[3] = {0.0f, 0.0f, 0.0f};
    for (uint32_t i = 0; i < FFT_SIZE; i++) {
        mean[0] += (float)samples[i].x_mg;
        mean[1] += (float)samples[i].y_mg;
        mean[2] += (float)samples[i].z_mg;
    }
    for (int a = 0; a < 3; a++) {
        mean[a] /= (float)FFT_SIZE;
    }

    float sumsq[3] = {0.0f, 0.0f, 0.0f};
    float peak_vec = 0.0f;
    for (uint32_t i = 0; i < FFT_SIZE; i++) {
        float d[3] = {(float)samples[i].x_mg - mean[0],
                      (float)samples[i].y_mg - mean[1],
                      (float)samples[i].z_mg - mean[2]};
        for (int a = 0; a < 3; a++) {
            sumsq[a] += d[a] * d[a];
        }
        float mag = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (mag > peak_vec) {
            peak_vec = mag;
        }
    }

    features->rms_x_mg = sqrtf(sumsq[0] / FFT_SIZE);
    features->rms_y_mg = sqrtf(sumsq[1] / FFT_SIZE);
    features->rms_z_mg = sqrtf(sumsq[2] / FFT_SIZE);
    features->rms_resultant_mg = sqrtf(features->rms_x_mg * features->rms_x_mg +
                                       features->rms_y_mg * features->rms_y_mg +
                                       features->rms_z_mg * features->rms_z_mg);
    features->crest_factor = (features->rms_resultant_mg > 0.0f)
                                 ? peak_vec / features->rms_resultant_mg
                                 : 0.0f;

    /* Summed power spectrum over the three axes (DC excluded later). */
    float power[FFT_SIZE / 2];
    memset(power, 0, sizeof(power));
    cplx_t buf[FFT_SIZE];
    for (int a = 0; a < 3; a++) {
        for (uint32_t i = 0; i < FFT_SIZE; i++) {
            float hann = 0.5f * (1.0f - cosf(2.0f * 3.14159265358979f *
                                             (float)i / (float)(FFT_SIZE - 1)));
            float v = (a == 0 ? (float)samples[i].x_mg :
                       a == 1 ? (float)samples[i].y_mg :
                                (float)samples[i].z_mg) - mean[a];
            buf[i].re = v * hann;
            buf[i].im = 0.0f;
        }
        fft256(buf);
        for (uint32_t b = 0; b < FFT_SIZE / 2; b++) {
            power[b] += buf[b].re * buf[b].re + buf[b].im * buf[b].im;
        }
    }

    float total = 0.0f, p1 = 0.0f, p2 = 0.0f, phf = 0.0f, pband = 0.0f;
    uint32_t peak_bin = 1;
    for (uint32_t b = 1; b < FFT_SIZE / 2; b++) {
        total += power[b];
        if (power[b] > power[peak_bin]) {
            peak_bin = b;
        }
        if (b >= F1_BIN - 1 && b <= F1_BIN + 2) {
            p1 += power[b];
        }
        if (b >= 2 * F1_BIN - 1 && b <= 2 * F1_BIN + 3) {
            p2 += power[b];
        }
        if (b >= FAULT_BAND_LO_BIN && b <= FAULT_BAND_HI_BIN) {
            pband += power[b];
        }
        if (b >= HF_BIN) {
            phf += power[b];
        }
    }

    features->dominant_freq_hz = (float)peak_bin * BIN_HZ;
    if (total > 0.0f) {
        features->energy_1x_ratio = p1 / total;
        features->energy_2x_ratio = p2 / total;
        features->energy_hf_ratio = phf / total;
        features->band_rms_mg = features->rms_resultant_mg * sqrtf(pband / total);
    }

    /* TinyML classifier. Fed every window so its history has no gaps. */
    float score = ml_score(power);

    if (features->rms_resultant_mg < 50.0f || score <= 0.0f) {
        features->fault_class = CLASS_NORMAL; /* below 50 mg nothing is running */
    } else {
        features->fault_class = CLASS_BEARING; /* code used for "anomaly" */
    }
    float prob = 1.0f / (1.0f + expf(-fabsf(score)));
    features->confidence_pct = (uint8_t)(prob * 98.0f);
}
