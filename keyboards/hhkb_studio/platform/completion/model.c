#include "model.h"

#include <math.h>
#include <string.h>

// The largest shape this build can run; the working memory is sized from these.
#ifndef MS_MAX_WIDTH
#    define MS_MAX_WIDTH 24
#endif
#ifndef MS_MAX_LAYERS
#    define MS_MAX_LAYERS 5
#endif
#ifndef MS_MAX_HIDDEN
#    define MS_MAX_HIDDEN 64
#endif

// A table in the packed model: one step (what a unit is worth), then signed bytes.
typedef struct {
    float step;
    const int8_t *numbers;
} table_t;

enum { Q, K, V, O, GATE, UP, DOWN, LINEARS };

typedef struct {
    table_t attention_norm, mlp_norm, linear[LINEARS];
} layer_t;

static uint8_t width, layers, heads, hidden, head_size, length;
static float shrink;                    // one over the root of a head's size: what a look's score is scaled by
static float turn[MS_MAX_WIDTH / 2];    // RoPE: how fast each pair of a head turns per position
static table_t symbols, final_norm;     // `symbols` is also the output layer (tied)
static layer_t stack[MS_MAX_LAYERS];

// What each symbol left for later ones, per layer: its key and value, as 16-bit numbers and a scale.
static int16_t keys[MS_MAX_LAYERS][MS_CONTEXT][MS_MAX_WIDTH];
static int16_t values[MS_MAX_LAYERS][MS_CONTEXT][MS_MAX_WIDTH];
static float key_scale[MS_MAX_LAYERS][MS_CONTEXT], value_scale[MS_MAX_LAYERS][MS_CONTEXT];

static const uint8_t *take(const uint8_t *at, table_t *table, uint32_t count) {
    memcpy(&table->step, at, 4);
    table->numbers = (const int8_t *)(at + 4);
    return at + 4 + count;
}

static void shape(uint8_t i, uint16_t *inputs, uint16_t *outputs) {
    *inputs = i == DOWN ? hidden : width;
    *outputs = i == GATE || i == UP ? hidden : width;
}

bool ms_open(const uint8_t *packed) {
    if (memcmp(packed, "MKS1", 4)) return false;
    width = packed[5], layers = packed[6], heads = packed[7], hidden = packed[8];
    if (packed[4] != MS_SYMBOLS || packed[9] != MS_CONTEXT) return false;
    if (width > MS_MAX_WIDTH || layers > MS_MAX_LAYERS || hidden > MS_MAX_HIDDEN) return false;
    if (!heads || width % heads || (width / heads) % 2) return false;
    float theta;
    memcpy(&theta, packed + 12, 4);
    const uint8_t *at = packed + 16;
    at = take(at, &symbols, (uint32_t)MS_SYMBOLS * width);
    for (uint8_t l = 0; l < layers; l++) {
        at = take(at, &stack[l].attention_norm, width);
        for (uint8_t i = Q; i <= O; i++) at = take(at, &stack[l].linear[i], (uint32_t)width * width);
        at = take(at, &stack[l].mlp_norm, width);
        for (uint8_t i = GATE; i <= DOWN; i++) {
            uint16_t inputs, outputs;
            shape(i, &inputs, &outputs);
            at = take(at, &stack[l].linear[i], (uint32_t)inputs * outputs);
        }
    }
    take(at, &final_norm, width);
    head_size = width / heads;
    shrink = 1 / sqrtf(head_size);
    for (uint8_t j = 0; j < head_size / 2; j++) turn[j] = powf(theta, -2.0f * j / head_size);
    length = 0;
    return true;
}

uint8_t ms_length(void) {
    return length;
}

void ms_truncate(uint8_t keep) {
    if (keep < length) length = keep;
}

// out = x scaled to unit mean square, times the gains (RMSNorm).
static void normalize(const table_t *gain, const float *x, float *out) {
    float squares = 0;
    for (uint8_t i = 0; i < width; i++) squares += x[i] * x[i];
    float scale = 1 / sqrtf(squares / width + 1e-6f);
    for (uint8_t i = 0; i < width; i++) out[i] = x[i] * scale * (gain->step * gain->numbers[i]);
}

// out = weights x x, weights stored a row per output.
static void multiply(const table_t *weights, const float *x, float *out, uint16_t inputs, uint16_t outputs) {
    const int8_t *row = weights->numbers;
    for (uint16_t o = 0; o < outputs; o++, row += inputs) {
        float sum = 0;
        for (uint16_t i = 0; i < inputs; i++) sum += row[i] * x[i];
        out[o] = sum * weights->step;
    }
}

// Turn each head's pairs (i, i + half) by the angle of `position` (RoPE, as Hugging Face's Llama pairs them).
static void rotate(float *v, uint8_t position) {
    uint8_t half = head_size / 2;
    for (uint8_t h = 0; h < heads; h++) {
        float *head = v + h * head_size;
        for (uint8_t j = 0; j < half; j++) {
            float angle = position * turn[j], c = cosf(angle), s = sinf(angle);
            float a = head[j], b = head[j + half];
            head[j] = a * c - b * s;
            head[j + half] = b * c + a * s;
        }
    }
}

// Keep `v` as 16-bit numbers and the scale they are in.
static void keep(const float *v, int16_t *out, float *scale) {
    float largest = 1e-12f;
    for (uint8_t i = 0; i < width; i++) {
        float size = fabsf(v[i]);
        if (size > largest) largest = size;
    }
    *scale = largest / 32767.0f;
    for (uint8_t i = 0; i < width; i++) {
        float n = v[i] / *scale;
        out[i] = (int16_t)(n + (n < 0 ? -0.5f : 0.5f));
    }
}

static float silu(float x) {
    return x / (1 + expf(-x));
}

void ms_step(uint8_t symbol, float next[MS_SYMBOLS]) {
    // Static, not on the stack: the keyboard's main stack is small.
    static float x[MS_MAX_WIDTH], h[MS_MAX_WIDTH], q[MS_MAX_WIDTH], k[MS_MAX_WIDTH], v[MS_MAX_WIDTH];
    static float mixed[MS_MAX_WIDTH], part[MS_MAX_WIDTH], gate[MS_MAX_HIDDEN], up[MS_MAX_HIDDEN];
    static float weights[MS_CONTEXT];
    uint8_t at = length++;

    for (uint8_t i = 0; i < width; i++) x[i] = symbols.step * symbols.numbers[symbol * width + i];
    for (uint8_t l = 0; l < layers; l++) {
        const layer_t *layer = &stack[l];
        // Look back: each head mixes what earlier symbols left, by how well its query matches their keys.
        normalize(&layer->attention_norm, x, h);
        multiply(&layer->linear[Q], h, q, width, width);
        multiply(&layer->linear[K], h, k, width, width);
        multiply(&layer->linear[V], h, v, width, width);
        rotate(q, at);
        rotate(k, at);
        keep(k, keys[l][at], &key_scale[l][at]);
        keep(v, values[l][at], &value_scale[l][at]);
        for (uint8_t head = 0; head < heads; head++) {
            uint8_t from = head * head_size;
            float best = -1e30f, total = 0;
            for (uint8_t t = 0; t <= at; t++) {
                float dot = 0;
                for (uint8_t i = 0; i < head_size; i++) dot += q[from + i] * keys[l][t][from + i];
                weights[t] = dot * key_scale[l][t] * shrink;
                if (weights[t] > best) best = weights[t];
            }
            for (uint8_t t = 0; t <= at; t++) total += weights[t] = expf(weights[t] - best);
#ifdef MS_SCOPE
            ms_scope_looked(l, head, weights, (uint8_t)(at + 1));
#endif
            for (uint8_t i = 0; i < head_size; i++) {
                float sum = 0;
                for (uint8_t t = 0; t <= at; t++) sum += weights[t] * values[l][t][from + i] * value_scale[l][t];
                mixed[from + i] = sum / total;
            }
        }
        multiply(&layer->linear[O], mixed, part, width, width);
        for (uint8_t i = 0; i < width; i++) x[i] += part[i];
        // Think: gate and widen, bend (SiLU), narrow.
        normalize(&layer->mlp_norm, x, h);
        multiply(&layer->linear[GATE], h, gate, width, hidden);
        multiply(&layer->linear[UP], h, up, width, hidden);
        for (uint8_t i = 0; i < hidden; i++) gate[i] = silu(gate[i]) * up[i];
        multiply(&layer->linear[DOWN], gate, part, hidden, width);
        for (uint8_t i = 0; i < width; i++) x[i] += part[i];
    }
    // Score every symbol against the final state, then turn the scores into log-probabilities.
    normalize(&final_norm, x, h);
    multiply(&symbols, h, next, width, MS_SYMBOLS);
    float best = -1e30f, total = 0;
    for (uint8_t s = 0; s < MS_SYMBOLS; s++) {
        if (next[s] > best) best = next[s];
    }
    for (uint8_t s = 0; s < MS_SYMBOLS; s++) total += expf(next[s] - best);
    float shift = best + logf(total);
    for (uint8_t s = 0; s < MS_SYMBOLS; s++) next[s] -= shift;
}
