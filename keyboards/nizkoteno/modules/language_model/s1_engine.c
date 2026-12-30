// Derived from makes_sense/firmware/engine/model.c in narasim-teja/halo,
// commit 197ccdf4cb75ca472892194ec503da7a52685701. See HALO-LICENSE.
// Adapted for S1 on RP2040 with integer dot products and cached rotations.
#include "s1_engine.h"

#include <math.h>
#include <string.h>

#ifdef NIZKOTENO_RUSSIAN_S2
enum { MS_MAX_WIDTH = 96, MS_MAX_HIDDEN = 256, MS_ROTATION_PAIRS = 8 };
#else
enum { MS_MAX_WIDTH = 48, MS_MAX_HIDDEN = 128, MS_ROTATION_PAIRS = 6 };
#endif
enum { MS_MAX_LAYERS = 6 };

// A table in the packed model: one step (what a unit is worth), then signed bytes.
typedef struct {
    float step;
    const int8_t *numbers;
} table_t;

enum { Q, K, V, O, GATE, UP, DOWN, LINEARS };

typedef struct {
    table_t attention_norm, mlp_norm, linear[LINEARS];
} layer_t;

static uint8_t width, layers, heads, head_size, length;
static uint16_t hidden;
static float shrink; // one over the root of a head's size: what a look's score is scaled by
static float rope_cos[MS_CONTEXT][MS_ROTATION_PAIRS], rope_sin[MS_CONTEXT][MS_ROTATION_PAIRS];
static table_t symbols, final_norm; // `symbols` is also the output layer (tied)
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
#ifdef NIZKOTENO_RUSSIAN_S2
    if (memcmp(packed, "MKS2", 4) || packed[10] != MS_CONTEXT || packed[11] != 0)
        return false;
    hidden = (uint16_t)packed[8] | ((uint16_t)packed[9] << 8);
#else
    if (memcmp(packed, "MKS1", 4) || packed[9] != MS_CONTEXT)
        return false;
    hidden = packed[8];
#endif
    width = packed[5];
    layers = packed[6];
    heads = packed[7];
    if (packed[4] != MS_SYMBOLS || !width || width > MS_MAX_WIDTH || width % 4 || !layers || layers > MS_MAX_LAYERS ||
        !hidden || hidden > MS_MAX_HIDDEN || hidden % 4)
        return false;
    if (!heads || width % heads || (width / heads) % 2 || width / heads > 2 * MS_ROTATION_PAIRS)
        return false;
    float theta;
    memcpy(&theta, packed + 12, 4);
    const uint8_t *at = packed + 16;
    at = take(at, &symbols, (uint32_t)MS_SYMBOLS * width);
    for (uint8_t l = 0; l < layers; l++) {
        at = take(at, &stack[l].attention_norm, width);
        for (uint8_t i = Q; i <= O; i++)
            at = take(at, &stack[l].linear[i], (uint32_t)width * width);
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
    for (uint8_t j = 0; j < head_size / 2; j++) {
        float turn = powf(theta, -2.0f * j / head_size);
        for (uint8_t pos = 0; pos < MS_CONTEXT; ++pos) {
            rope_cos[pos][j] = cosf(pos * turn);
            rope_sin[pos][j] = sinf(pos * turn);
        }
    }
    length = 0;
    return true;
}

uint8_t ms_length(void) {
    return length;
}

void ms_truncate(uint8_t keep) {
    if (keep < length)
        length = keep;
}

// out = x scaled to unit mean square, times the gains (RMSNorm).
static void normalize(const table_t *gain, const float *x, float *out) {
    float squares = 0;
    for (uint8_t i = 0; i < width; i++)
        squares += x[i] * x[i];
    float scale = 1 / sqrtf(squares / width + 1e-6f);
    for (uint8_t i = 0; i < width; i++)
        out[i] = x[i] * scale * (gain->step * gain->numbers[i]);
}

static float quantize(const float *input, int16_t *output, unsigned count) {
    float maximum = 1e-12f;
    for (unsigned i = 0; i < count; ++i) {
        float magnitude = fabsf(input[i]);
        if (magnitude > maximum)
            maximum = magnitude;
    }
    float gain = 32767.0f / maximum;
    for (unsigned i = 0; i < count; ++i) {
        float value = input[i] * gain;
        output[i] = (int16_t)(value + (value < 0 ? -0.5f : 0.5f));
    }
    return maximum / 32767.0f;
}

// INT8 weights x INT16 activations. Up to 256 products fit in int32_t.
static void multiply(const table_t *weights, const float *x, float *out, uint16_t inputs, uint16_t outputs) {
    int16_t activation[MS_MAX_HIDDEN];
    float scale = weights->step * quantize(x, activation, inputs);
    const int8_t *row = weights->numbers;
    for (uint16_t o = 0; o < outputs; ++o, row += inputs) {
        int32_t sum = 0;
        for (uint16_t i = 0; i < inputs; i += 4) {
            sum += (int32_t)row[i] * activation[i] + (int32_t)row[i + 1] * activation[i + 1] +
                   (int32_t)row[i + 2] * activation[i + 2] + (int32_t)row[i + 3] * activation[i + 3];
        }
        out[o] = sum * scale;
    }
}

// Turn each head's pairs (i, i + half) by the angle of `position` (RoPE, as Hugging Face's Llama pairs them).
static void rotate(float *v, uint8_t position) {
    uint8_t half = head_size / 2;
    for (uint8_t h = 0; h < heads; h++) {
        float *head = v + h * head_size;
        for (uint8_t j = 0; j < half; j++) {
            float c = rope_cos[position][j], s = rope_sin[position][j];
            float a = head[j], b = head[j + half];
            head[j] = a * c - b * s;
            head[j + half] = b * c + a * s;
        }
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

    for (uint8_t i = 0; i < width; i++)
        x[i] = symbols.step * symbols.numbers[symbol * width + i];
    for (uint8_t l = 0; l < layers; l++) {
        const layer_t *layer = &stack[l];
        // Look back: each head mixes what earlier symbols left, by how well its query matches their keys.
        normalize(&layer->attention_norm, x, h);
        multiply(&layer->linear[Q], h, q, width, width);
        multiply(&layer->linear[K], h, k, width, width);
        multiply(&layer->linear[V], h, v, width, width);
        rotate(q, at);
        rotate(k, at);
        key_scale[l][at] = quantize(k, keys[l][at], width);
        value_scale[l][at] = quantize(v, values[l][at], width);
        for (uint8_t head = 0; head < heads; head++) {
            uint8_t from = head * head_size;
            float best = -1e30f, total = 0;
            for (uint8_t t = 0; t <= at; t++) {
                float dot = 0;
                for (uint8_t i = 0; i < head_size; i++)
                    dot += q[from + i] * keys[l][t][from + i];
                weights[t] = dot * key_scale[l][t] * shrink;
                if (weights[t] > best)
                    best = weights[t];
            }
            for (uint8_t t = 0; t <= at; t++)
                total += weights[t] = expf(weights[t] - best);
#ifdef MS_SCOPE
            ms_scope_looked(l, head, weights, (uint8_t)(at + 1));
#endif
            float inverse = 1.0f / total;
            for (uint8_t t = 0; t <= at; ++t)
                weights[t] *= value_scale[l][t] * inverse;
            for (uint8_t i = 0; i < head_size; ++i) {
                float sum = 0;
                for (uint8_t t = 0; t <= at; ++t)
                    sum += weights[t] * values[l][t][from + i];
                mixed[from + i] = sum;
            }
        }
        multiply(&layer->linear[O], mixed, part, width, width);
        for (uint8_t i = 0; i < width; i++)
            x[i] += part[i];
        // Think: gate and widen, bend (SiLU), narrow.
        normalize(&layer->mlp_norm, x, h);
        multiply(&layer->linear[GATE], h, gate, width, hidden);
        multiply(&layer->linear[UP], h, up, width, hidden);
        for (uint16_t i = 0; i < hidden; i++)
            gate[i] = silu(gate[i]) * up[i];
        multiply(&layer->linear[DOWN], gate, part, hidden, width);
        for (uint8_t i = 0; i < width; i++)
            x[i] += part[i];
    }
    // Score every symbol against the final state, then turn the scores into log-probabilities.
    normalize(&final_norm, x, h);
    multiply(&symbols, h, next, width, MS_SYMBOLS);
    float best = -1e30f, total = 0;
    for (uint8_t s = 0; s < MS_SYMBOLS; s++) {
        if (next[s] > best)
            best = next[s];
    }
    for (uint8_t s = 0; s < MS_SYMBOLS; s++)
        total += expf(next[s] - best);
    float shift = best + logf(total);
    for (uint8_t s = 0; s < MS_SYMBOLS; s++)
        next[s] -= shift;
}
