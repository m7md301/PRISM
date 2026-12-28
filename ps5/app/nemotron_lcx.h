// The llama.cpp API as PRISM sees it: every defined symbol of the embedded
// llama.cpp archives is renamed with an lcx_ prefix before the link (the
// archives carry their own ggml, and PRISM already has one from sdcpp; see
// tools/nemotron-stage0/llama-embed/README.md). Include this before llama.h,
// then call the API by its usual names.
#pragma once

#define llama_log_set                      lcx_llama_log_set
#define ggml_backend_cpu_buffer_type       lcx_ggml_backend_cpu_buffer_type
#define llama_backend_init                 lcx_llama_backend_init
#define llama_backend_free                 lcx_llama_backend_free
#define llama_model_default_params         lcx_llama_model_default_params
#define llama_model_load_from_file         lcx_llama_model_load_from_file
#define llama_model_free                   lcx_llama_model_free
#define llama_model_get_vocab              lcx_llama_model_get_vocab
#define llama_tokenize                     lcx_llama_tokenize
#define llama_context_default_params       lcx_llama_context_default_params
#define llama_init_from_model              lcx_llama_init_from_model
#define llama_free                         lcx_llama_free
#define llama_n_ctx                        lcx_llama_n_ctx
#define llama_batch_init                   lcx_llama_batch_init
#define llama_batch_free                   lcx_llama_batch_free
#define llama_decode                       lcx_llama_decode
#define llama_sampler_chain_default_params lcx_llama_sampler_chain_default_params
#define llama_sampler_chain_init           lcx_llama_sampler_chain_init
#define llama_sampler_chain_add            lcx_llama_sampler_chain_add
#define llama_sampler_init_top_k           lcx_llama_sampler_init_top_k
#define llama_sampler_init_top_p           lcx_llama_sampler_init_top_p
#define llama_sampler_init_temp            lcx_llama_sampler_init_temp
#define llama_sampler_init_dist            lcx_llama_sampler_init_dist
#define llama_sampler_sample               lcx_llama_sampler_sample
#define llama_sampler_free                 lcx_llama_sampler_free

#include "llama.h"
