/* Derived from llama2.c, https://github.com/karpathy/llama2.c
 *
 * MIT License
 *
 * Copyright (c) 2023 Andrej
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "tiny_llama.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__ARM_FEATURE_DSP) && __ARM_FEATURE_DSP
#include <arm_acle.h>
#endif

#define HEADER_MAGIC   "TLM1"
#define HEADER_SIZE    (40)
// More columns could overflow the sums of int8 * int16 products
#define MAX_COLUMNS    (512)
#define MAX_VOCAB_SIZE (32768)
#define ROW_SCALE_SIZE (sizeof(float))
// Weights read at once: whole sectors go straight from the SD card to the
// window
#define WINDOW_SIZE    (8 * 1024)

typedef uint32_t __attribute__((may_alias)) Word;

struct TinyLlama {
    TinyLlamaConfig config;
    TinyLlamaRead read;
    void* read_context;
    uint32_t context_length;
    uint32_t head_dim;
    uint32_t kv_dim;

    // Weights: the window is preceded by the space for the row it cuts
    uint32_t weights_size;
    uint32_t window_margin;
    uint8_t* window;
    uint32_t window_size;
    bool weights_in_memory;
    uint32_t next_read;
    const uint8_t* available;
    const uint8_t* available_end;
    bool read_failed;

    // In memory for the whole run
    uint8_t* vocab;
    uint32_t* vocab_offsets;
    float* norms;

    // Keys and values of the tokens seen so far, one row per position. Each
    // of the two has its scale, in kv_scales
    int8_t** keys;
    int8_t** values;
    float** kv_scales;

    // Activations
    float* x;
    float* residual;
    float* query;
    float* key;
    float* value;
    float* hidden;
    float* gate;
    float* attention;
    float* scores;
    int16_t* quantized;
    uint8_t* row;
};

/* Model file */

static uint32_t matrix_size(uint32_t rows, uint32_t columns) {
    return rows * (ROW_SCALE_SIZE + columns);
}

static uint32_t kv_dim_of(const TinyLlamaConfig* config) {
    return config->dim / config->heads * config->kv_heads;
}

static uint32_t layer_size(const TinyLlamaConfig* config) {
    const uint32_t dim = config->dim;
    return 2 * matrix_size(dim, dim) + 2 * matrix_size(kv_dim_of(config), dim) +
           2 * matrix_size(config->hidden_dim, dim) + matrix_size(dim, config->hidden_dim);
}

static uint32_t norms_offset(const TinyLlamaConfig* config) {
    return (HEADER_SIZE + config->vocab_bytes + 3) & ~3u;
}

static uint32_t norms_count(const TinyLlamaConfig* config) {
    return (2 * config->layers + 1) * config->dim;
}

bool tiny_llama_read_config(TinyLlamaRead read, void* read_context, TinyLlamaConfig* config) {
    uint8_t header[HEADER_SIZE];
    _Static_assert(sizeof(TinyLlamaConfig) == HEADER_SIZE - 4, "The header is the config");
    if(!read(read_context, 0, header, sizeof(header))) return false;
    if(memcmp(header, HEADER_MAGIC, 4) != 0) return false;
    memcpy(config, header + 4, sizeof(TinyLlamaConfig));

    const TinyLlamaConfig* c = config;
    if(!c->dim || c->dim > MAX_COLUMNS || c->dim % 4) return false;
    if(!c->hidden_dim || c->hidden_dim > MAX_COLUMNS || c->hidden_dim % 4) return false;
    if(!c->heads || c->dim % c->heads || (c->dim / c->heads) % 2) return false;
    if(!c->kv_heads || c->kv_heads > c->heads || c->heads % c->kv_heads) return false;
    if(!c->layers || c->layers > 64 || !c->max_context) return false;
    if(c->vocab_size <= TINY_LLAMA_TOKEN_END || c->vocab_size > MAX_VOCAB_SIZE) return false;
    if(c->vocab_bytes > MAX_VOCAB_SIZE * (5 + 255)) return false;
    return c->weights_offset >= norms_offset(c) + norms_count(c) * sizeof(float);
}

/* Weights */

/** Go back to the first weight */
static void weights_rewind(TinyLlama* llama) {
    llama->next_read = 0;
    llama->available = llama->available_end = llama->window;
    if(llama->weights_in_memory) {
        llama->next_read = llama->weights_size;
        llama->available_end += llama->weights_size;
    }
}

/** Get the next rows of the matrix being read, as many as there are at once
 *
 * @return     how many, 0 if the file cannot be read
 */
static uint32_t
    weights_next(TinyLlama* llama, uint32_t row_size, uint32_t max_rows, const uint8_t** rows) {
    uint32_t left = llama->available_end - llama->available;
    if(left < row_size) {
        // The beginning of the row goes right before the rest of it
        uint8_t* start = llama->window - left;
        memmove(start, llama->available, left);

        uint32_t size = llama->weights_size - llama->next_read;
        if(size > llama->window_size) size = llama->window_size;
        if(left + size < row_size || !llama->read(
                                         llama->read_context,
                                         llama->config.weights_offset + llama->next_read,
                                         llama->window,
                                         size)) {
            return 0;
        }
        llama->next_read += size;
        llama->available = start;
        llama->available_end = llama->window + size;
        left += size;
    }

    uint32_t count = left / row_size;
    if(count > max_rows) count = max_rows;
    *rows = llama->available;
    llama->available += count * row_size;
    return count;
}

/* Neural network */

/** Turn a vector to int16, returns the value of 1 */
static float quantize(int16_t* out, const float* in, uint32_t size) {
    float peak = 0.0f;
    for(uint32_t i = 0; i < size; i++) {
        const float magnitude = fabsf(in[i]);
        if(magnitude > peak) peak = magnitude;
    }
    if(!(peak > 0.0f)) {
        memset(out, 0, size * sizeof(int16_t));
        return 0.0f;
    }

    const float ratio = 32767.0f / peak;
    for(uint32_t i = 0; i < size; i++) {
        out[i] = (int16_t)(in[i] * ratio + (in[i] < 0.0f ? -0.5f : 0.5f));
    }
    return peak / 32767.0f;
}

/** Product of a row of weights, stored in the order 0 2 1 3, and a vector */
static inline int32_t row_product(const uint8_t* weights, const int16_t* vector, uint32_t size) {
    int32_t sum = 0;
#if defined(__ARM_FEATURE_DSP) && __ARM_FEATURE_DSP
    const Word* w = (const Word*)weights;
    const Word* v = (const Word*)vector;
    for(uint32_t i = 0; i < size; i += 4) {
        const uint32_t four = *w++;
        sum = __smlad(__sxtb16(four), (int16x2_t)*v++, sum);
        sum = __smlad(__sxtb16(four >> 8 | four << 24), (int16x2_t)*v++, sum);
    }
#else
    const int8_t* w = (const int8_t*)weights;
    for(uint32_t i = 0; i < size; i += 4) {
        sum += w[i] * vector[i] + w[i + 2] * vector[i + 1];
        sum += w[i + 1] * vector[i + 2] + w[i + 3] * vector[i + 3];
    }
#endif
    return sum;
}

/** Multiply the next matrix of the file by the vector in llama->quantized */
static void multiply(TinyLlama* llama, float* out, uint32_t rows, uint32_t columns, float step) {
    const uint32_t row_size = ROW_SCALE_SIZE + columns;
    while(rows && !llama->read_failed) {
        const uint8_t* data = NULL;
        const uint32_t count = weights_next(llama, row_size, rows, &data);
        if(!count) llama->read_failed = true;
        for(uint32_t i = 0; i < count; i++, data += row_size) {
            float scale;
            memcpy(&scale, data, sizeof(scale));
            const int32_t sum = row_product(data + ROW_SCALE_SIZE, llama->quantized, columns);
            *out++ = (float)sum * (scale * step);
        }
        rows -= count;
    }
}

static void rms_norm(float* out, const float* in, const float* gains, uint32_t size) {
    float sum = 0.0f;
    for(uint32_t i = 0; i < size; i++) {
        sum += in[i] * in[i];
    }
    const float ratio = 1.0f / sqrtf(sum / size + 1e-5f);
    for(uint32_t i = 0; i < size; i++) {
        out[i] = gains[i] * (ratio * in[i]);
    }
}

static void softmax(float* values, uint32_t size) {
    float max = values[0];
    for(uint32_t i = 1; i < size; i++) {
        if(values[i] > max) max = values[i];
    }
    float sum = 0.0f;
    for(uint32_t i = 0; i < size; i++) {
        values[i] = expf(values[i] - max);
        sum += values[i];
    }
    const float ratio = 1.0f / sum;
    for(uint32_t i = 0; i < size; i++) {
        values[i] *= ratio;
    }
}

/** Rotate the pairs of each head by angles that depend on the position */
static void rotate(TinyLlama* llama, uint32_t position) {
    const uint32_t head_dim = llama->head_dim;
    for(uint32_t pair = 0; pair < head_dim; pair += 2) {
        const float angle = position * powf(10000.0f, -(float)pair / head_dim);
        const float c = cosf(angle);
        const float s = sinf(angle);
        for(uint32_t i = pair; i < llama->config.dim; i += head_dim) {
            float* vectors[] = {llama->query + i, llama->key + i};
            for(uint32_t v = 0; v < (i < llama->kv_dim ? 2 : 1); v++) {
                const float a = vectors[v][0];
                const float b = vectors[v][1];
                vectors[v][0] = a * c - b * s;
                vectors[v][1] = a * s + b * c;
            }
        }
    }
}

/** Store a key or a value as int8, returns the value of 1 */
static float kv_store(int8_t* out, const float* in, uint32_t size) {
    float peak = 0.0f;
    for(uint32_t i = 0; i < size; i++) {
        const float magnitude = fabsf(in[i]);
        if(magnitude > peak) peak = magnitude;
    }
    const float ratio = peak > 0.0f ? 127.0f / peak : 0.0f;
    for(uint32_t i = 0; i < size; i++) {
        out[i] = (int8_t)(in[i] * ratio + (in[i] < 0.0f ? -0.5f : 0.5f));
    }
    return peak / 127.0f;
}

/** Mix the values of the tokens so far, by how much the query matches their
 * keys */
static void attend(TinyLlama* llama, uint32_t layer, uint32_t position, float* out) {
    const uint32_t head_dim = llama->head_dim;
    const uint32_t kv_dim = llama->kv_dim;
    const uint32_t queries_per_key = llama->config.heads / llama->config.kv_heads;
    const float* scales = llama->kv_scales[layer];
    const float ratio = 1.0f / sqrtf(head_dim);
    float* attention = llama->attention;

    memset(out, 0, llama->config.dim * sizeof(float));
    for(uint32_t head = 0; head < llama->config.heads; head++, out += head_dim) {
        const float* query = llama->query + head * head_dim;
        const uint32_t kv_offset = head / queries_per_key * head_dim;

        const int8_t* key = llama->keys[layer] + kv_offset;
        for(uint32_t t = 0; t <= position; t++, key += kv_dim) {
            float score = 0.0f;
            for(uint32_t i = 0; i < head_dim; i++) {
                score += query[i] * key[i];
            }
            attention[t] = score * scales[2 * t] * ratio;
        }
        softmax(attention, position + 1);

        const int8_t* value = llama->values[layer] + kv_offset;
        for(uint32_t t = 0; t <= position; t++, value += kv_dim) {
            const float weight = attention[t] * scales[2 * t + 1];
            for(uint32_t i = 0; i < head_dim; i++) {
                out[i] += weight * value[i];
            }
        }
    }
}

static bool embed(TinyLlama* llama, uint32_t token) {
    const uint32_t dim = llama->config.dim;
    const uint32_t row_size = ROW_SCALE_SIZE + dim;
    // The embeddings are the last matrix
    const uint32_t offset = llama->weights_size - (llama->config.vocab_size - token) * row_size;
    const uint8_t* data = llama->row;
    if(llama->weights_in_memory) {
        data = llama->window + offset;
    } else if(!llama->read(
                  llama->read_context,
                  llama->config.weights_offset + offset,
                  llama->row,
                  row_size)) {
        return false;
    }

    float scale;
    memcpy(&scale, data, sizeof(scale));
    const int8_t* row = (const int8_t*)data + ROW_SCALE_SIZE;
    for(uint32_t i = 0; i < dim; i += 4) {
        llama->x[i] = row[i] * scale;
        llama->x[i + 1] = row[i + 2] * scale;
        llama->x[i + 2] = row[i + 1] * scale;
        llama->x[i + 3] = row[i + 3] * scale;
    }
    return true;
}

float* tiny_llama_forward(TinyLlama* llama, uint32_t token, uint32_t position) {
    const uint32_t dim = llama->config.dim;
    const uint32_t hidden_dim = llama->config.hidden_dim;
    const uint32_t kv_dim = llama->kv_dim;
    const float* gains = llama->norms;
    float* x = llama->x;
    float* residual = llama->residual;

    if(token >= llama->config.vocab_size || position >= llama->context_length) return NULL;
    if(!embed(llama, token)) return NULL;
    llama->read_failed = false;
    weights_rewind(llama);

    for(uint32_t layer = 0; layer < llama->config.layers; layer++) {
        rms_norm(residual, x, gains, dim);
        gains += dim;
        float step = quantize(llama->quantized, residual, dim);
        multiply(llama, llama->query, dim, dim, step);
        multiply(llama, llama->key, kv_dim, dim, step);
        multiply(llama, llama->value, kv_dim, dim, step);
        if(llama->read_failed) return NULL;

        rotate(llama, position);
        float* scales = llama->kv_scales[layer] + 2 * position;
        scales[0] = kv_store(llama->keys[layer] + position * kv_dim, llama->key, kv_dim);
        scales[1] = kv_store(llama->values[layer] + position * kv_dim, llama->value, kv_dim);
        attend(llama, layer, position, residual);
        step = quantize(llama->quantized, residual, dim);
        multiply(llama, residual, dim, dim, step);
        for(uint32_t i = 0; i < dim; i++) {
            x[i] += residual[i];
        }

        rms_norm(residual, x, gains, dim);
        gains += dim;
        step = quantize(llama->quantized, residual, dim);
        multiply(llama, llama->hidden, hidden_dim, dim, step);
        multiply(llama, llama->gate, hidden_dim, dim, step);
        if(llama->read_failed) return NULL;
        for(uint32_t i = 0; i < hidden_dim; i++) {
            const float h = llama->hidden[i];
            llama->hidden[i] = h / (1.0f + expf(-h)) * llama->gate[i];
        }
        step = quantize(llama->quantized, llama->hidden, hidden_dim);
        multiply(llama, residual, dim, hidden_dim, step);
        for(uint32_t i = 0; i < dim; i++) {
            x[i] += residual[i];
        }
    }

    rms_norm(x, x, gains, dim);
    const float step = quantize(llama->quantized, x, dim);
    multiply(llama, llama->scores, llama->config.vocab_size, dim, step);
    return llama->read_failed ? NULL : llama->scores;
}

/* Tokens */

static uint32_t likeliest(const float* scores, uint32_t size) {
    uint32_t best = 0;
    for(uint32_t i = 1; i < size; i++) {
        if(scores[i] > scores[best]) best = i;
    }
    return best;
}

uint32_t tiny_llama_sample(
    const TinyLlama* llama,
    float* scores,
    float temperature,
    float top_p,
    float random) {
    const uint32_t size = llama->config.vocab_size;
    if(!(temperature > 0.0f)) return likeliest(scores, size);

    for(uint32_t i = 0; i < size; i++) {
        scores[i] /= temperature;
    }
    softmax(scores, size);

    // Go through the tokens from the likeliest one, until their
    // probabilities add up to the random share of top_p
    float left = random * top_p;
    uint32_t token = likeliest(scores, size);
    while(left >= scores[token]) {
        left -= scores[token];
        scores[token] = -1.0f;
        const uint32_t next = likeliest(scores, size);
        if(!(scores[next] > 0.0f)) break;
        token = next;
    }
    return token;
}

/** Find the token for the text of two others put together
 *
 * @return     0, which is not the token of a text, if there is none
 */
static uint32_t find_token(
    const TinyLlama* llama,
    const uint8_t* left,
    uint32_t left_length,
    const uint8_t* right,
    uint32_t right_length) {
    // From the end: the tokens that stand for a byte come first, and are
    // only for the characters that do not have their own
    for(uint32_t token = llama->config.vocab_size - 1; token > TINY_LLAMA_TOKEN_END; token--) {
        const uint8_t* entry = llama->vocab + llama->vocab_offsets[token];
        if(entry[4] == left_length + right_length && memcmp(entry + 5, left, left_length) == 0 &&
           memcmp(entry + 5 + left_length, right, right_length) == 0) {
            return token;
        }
    }
    return 0;
}

static uint32_t find_pair(const TinyLlama* llama, const uint32_t* pair) {
    const uint8_t* left = llama->vocab + llama->vocab_offsets[pair[0]];
    const uint8_t* right = llama->vocab + llama->vocab_offsets[pair[1]];
    return find_token(llama, left + 5, left[4], right + 5, right[4]);
}

static float token_score(const TinyLlama* llama, uint32_t token) {
    float score;
    memcpy(&score, llama->vocab + llama->vocab_offsets[token], sizeof(score));
    return score;
}

uint32_t tiny_llama_encode(const TinyLlama* llama, const char* text, uint32_t* tokens) {
    uint32_t count = 0;
    for(const uint8_t* c = (const uint8_t*)text; *c; c++) {
        const uint32_t token = find_token(llama, c, 1, c, 0);
        if(token) tokens[count++] = token;
    }

    // Merge the pairs with the best score until there are none
    while(true) {
        uint32_t best = 0;
        for(uint32_t i = 0; i + 1 < count; i++) {
            const uint32_t token = find_pair(llama, &tokens[i]);
            if(token && (!best || token_score(llama, token) > token_score(llama, best))) {
                best = token;
            }
        }
        if(!best) return count;

        uint32_t merged = 0;
        for(uint32_t i = 0; i < count; i++) {
            if(i + 1 < count && find_pair(llama, &tokens[i]) == best) {
                tokens[merged++] = best;
                i++;
            } else {
                tokens[merged++] = tokens[i];
            }
        }
        count = merged;
    }
}

static int32_t hex_digit(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

const char*
    tiny_llama_decode(const TinyLlama* llama, uint32_t previous, uint32_t token, size_t* length) {
    *length = 0;
    if(token <= TINY_LLAMA_TOKEN_END || token >= llama->config.vocab_size) return "";

    const uint8_t* entry = llama->vocab + llama->vocab_offsets[token];
    const char* text = (const char*)entry + 5;
    *length = entry[4];
    if(previous == TINY_LLAMA_TOKEN_BEGIN && *length && text[0] == ' ') {
        text++;
        (*length)--;
    }
    return text;
}

/* Memory */

static uint32_t weights_size(const TinyLlamaConfig* config) {
    return config->layers * layer_size(config) + matrix_size(config->vocab_size, config->dim);
}

size_t tiny_llama_memory_size(
    const TinyLlamaConfig* config,
    uint32_t context_length,
    bool weights_in_memory) {
    const uint32_t kv_dim = kv_dim_of(config);
    const uint32_t largest = config->dim > config->hidden_dim ? config->dim : config->hidden_dim;
    size_t size = sizeof(TinyLlama);
    size += ROW_SCALE_SIZE + largest;
    size += weights_in_memory ? weights_size(config) : WINDOW_SIZE;
    size += config->vocab_bytes + config->vocab_size * sizeof(uint32_t);
    size += norms_count(config) * sizeof(float);
    size += config->layers * (3 * sizeof(void*));
    size += config->layers * context_length * (2 * kv_dim + 2 * sizeof(float));
    size += (3 * config->dim + 2 * kv_dim + 2 * config->hidden_dim) * sizeof(float);
    size += (context_length + config->vocab_size) * sizeof(float);
    size += largest * sizeof(int16_t) + ROW_SCALE_SIZE + config->dim;
    return size;
}

static bool load_vocab(TinyLlama* llama) {
    const TinyLlamaConfig* config = &llama->config;
    if(!llama->read(llama->read_context, HEADER_SIZE, llama->vocab, config->vocab_bytes)) {
        return false;
    }

    uint32_t offset = 0;
    for(uint32_t token = 0; token < config->vocab_size; token++) {
        if(offset + 5 > config->vocab_bytes) return false;
        llama->vocab_offsets[token] = offset;
        uint8_t* entry = llama->vocab + offset;
        offset += 5 + entry[4];
        if(offset > config->vocab_bytes) return false;

        // The tokens "<0x..>" stand for a byte
        const char* text = (const char*)entry + 5;
        if(entry[4] == 6 && memcmp(text, "<0x", 3) == 0 && text[5] == '>') {
            const int32_t high = hex_digit(text[3]);
            const int32_t low = hex_digit(text[4]);
            if(high >= 0 && low >= 0) {
                entry[4] = 1;
                entry[5] = high * 16 + low;
            }
        }
    }
    return true;
}

TinyLlama* tiny_llama_alloc(
    TinyLlamaRead read,
    void* read_context,
    const TinyLlamaConfig* config,
    uint32_t context_length,
    bool weights_in_memory) {
    if(!context_length || context_length > config->max_context) return NULL;

    TinyLlama* llama = calloc(1, sizeof(TinyLlama));
    llama->config = *config;
    llama->read = read;
    llama->read_context = read_context;
    llama->context_length = context_length;
    llama->head_dim = config->dim / config->heads;
    llama->kv_dim = kv_dim_of(config);
    llama->weights_size = weights_size(config);
    llama->weights_in_memory = weights_in_memory;
    llama->window_size = weights_in_memory ? llama->weights_size : WINDOW_SIZE;

    const uint32_t dim = config->dim;
    const uint32_t hidden_dim = config->hidden_dim;
    const uint32_t largest = dim > hidden_dim ? dim : hidden_dim;
    llama->window_margin = ROW_SCALE_SIZE + largest;
    llama->window =
        (uint8_t*)malloc(llama->window_margin + llama->window_size) + llama->window_margin;
    llama->vocab = malloc(config->vocab_bytes);
    llama->vocab_offsets = malloc(config->vocab_size * sizeof(uint32_t));
    llama->norms = malloc(norms_count(config) * sizeof(float));

    // One block per layer: the heap may not have one large enough for them
    // all
    llama->keys = malloc(config->layers * sizeof(void*));
    llama->values = malloc(config->layers * sizeof(void*));
    llama->kv_scales = malloc(config->layers * sizeof(void*));
    for(uint32_t layer = 0; layer < config->layers; layer++) {
        llama->keys[layer] = malloc(context_length * llama->kv_dim);
        llama->values[layer] = malloc(context_length * llama->kv_dim);
        llama->kv_scales[layer] = malloc(context_length * 2 * sizeof(float));
    }

    llama->x = malloc(dim * sizeof(float));
    llama->residual = malloc(dim * sizeof(float));
    llama->query = malloc(dim * sizeof(float));
    llama->key = malloc(llama->kv_dim * sizeof(float));
    llama->value = malloc(llama->kv_dim * sizeof(float));
    llama->hidden = malloc(hidden_dim * sizeof(float));
    llama->gate = malloc(hidden_dim * sizeof(float));
    llama->attention = malloc(context_length * sizeof(float));
    llama->scores = malloc(config->vocab_size * sizeof(float));
    llama->quantized = malloc(largest * sizeof(int16_t));
    llama->row = malloc(ROW_SCALE_SIZE + dim);

    const uint32_t norms_size = norms_count(config) * sizeof(float);
    if(!load_vocab(llama) || !read(read_context, norms_offset(config), llama->norms, norms_size) ||
       (weights_in_memory &&
        !read(read_context, config->weights_offset, llama->window, llama->weights_size))) {
        tiny_llama_free(llama);
        return NULL;
    }
    return llama;
}

void tiny_llama_free(TinyLlama* llama) {
    for(uint32_t layer = 0; layer < llama->config.layers; layer++) {
        free(llama->keys[layer]);
        free(llama->values[layer]);
        free(llama->kv_scales[layer]);
    }
    free(llama->keys);
    free(llama->values);
    free(llama->kv_scales);
    free(llama->window - llama->window_margin);
    free(llama->vocab);
    free(llama->vocab_offsets);
    free(llama->norms);
    free(llama->x);
    free(llama->residual);
    free(llama->query);
    free(llama->key);
    free(llama->value);
    free(llama->hidden);
    free(llama->gate);
    free(llama->attention);
    free(llama->scores);
    free(llama->quantized);
    free(llama->row);
    free(llama);
}
