/**
 * @file tiny_llama.h
 * Inference of small language models of the Llama architecture.
 *
 * The weights are either streamed from the model file, once per token, or kept
 * in memory when they are small enough. scripts/tiny_llama.py writes that file
 * and describes its format. The library only depends on the C library.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Token every text starts with. The model also gives it at the end of one */
#define TINY_LLAMA_TOKEN_BEGIN (1)
#define TINY_LLAMA_TOKEN_END   (2)

typedef struct TinyLlama TinyLlama;

/** Read a part of the model file
 *
 * @return     true if all of it was read
 */
typedef bool (*TinyLlamaRead)(void* context, uint32_t offset, void* data, size_t size);

typedef struct {
    uint32_t dim;
    uint32_t hidden_dim;
    uint32_t layers;
    uint32_t heads;
    uint32_t kv_heads;
    uint32_t vocab_size;
    uint32_t max_context;
    uint32_t vocab_bytes;
    uint32_t weights_offset;
} TinyLlamaConfig;

/** Read the header of a model file
 *
 * @return     false if it cannot be read or is not one of a supported model
 */
bool tiny_llama_read_config(TinyLlamaRead read, void* read_context, TinyLlamaConfig* config);

/** Heap needed to run a model on texts of context_length tokens */
size_t tiny_llama_memory_size(
    const TinyLlamaConfig* config,
    uint32_t context_length,
    bool weights_in_memory);

/** Prepare a model
 *
 * @param      read            called by the functions that say so, until
 *                             tiny_llama_free
 * @param      context_length  longest text, in tokens, at most max_context
 * @param      weights_in_memory  read the weights now, instead of for each
 * token
 *
 * @return     NULL if the file cannot be read
 */
TinyLlama* tiny_llama_alloc(
    TinyLlamaRead read,
    void* read_context,
    const TinyLlamaConfig* config,
    uint32_t context_length,
    bool weights_in_memory);

void tiny_llama_free(TinyLlama* llama);

/** Run the model on one token, reading all the weights not kept in memory
 *
 * @param      position  place of the token in the text. The tokens before it
 *                       must have been given in order
 *
 * @return     a score for each token of the vocabulary to be the next one,
 *             valid until the next call, or NULL if the file cannot be read
 */
float* tiny_llama_forward(TinyLlama* llama, uint32_t token, uint32_t position);

/** Pick the next token among the likeliest ones
 *
 * @param      scores       from tiny_llama_forward, overwritten
 * @param      temperature  0 for the likeliest token, 1 to follow the model
 * @param      top_p        total probability of the tokens to choose from
 * @param      random       in [0, 1)
 */
uint32_t tiny_llama_sample(
    const TinyLlama* llama,
    float* scores,
    float temperature,
    float top_p,
    float random);

/** Turn a text to tokens, without the one that begins texts
 *
 * Characters the model has no token for are left out.
 *
 * @param[out] tokens  as many as there are bytes in the text at most
 *
 * @return     how many tokens there are
 */
uint32_t tiny_llama_encode(const TinyLlama* llama, const char* text, uint32_t* tokens);

/** Get the text of a token
 *
 * @param      previous  token before it: the first word of a text loses its
 *                       leading space
 * @param[out] length    size of the text, which is not null-terminated
 */
const char*
    tiny_llama_decode(const TinyLlama* llama, uint32_t previous, uint32_t token, size_t* length);

#ifdef __cplusplus
}
#endif
