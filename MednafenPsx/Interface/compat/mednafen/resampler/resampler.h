#pragma once
//The sound is always given to the application at the console's own rate (44.1 kHz): no resampler is ever created

typedef struct SpeexResamplerState_ SpeexResamplerState;
typedef int16_t spx_int16_t;
typedef uint32_t spx_uint32_t;

static inline SpeexResamplerState* speex_resampler_init(uint32_t, uint32_t, uint32_t, int, int*)
{ return nullptr; }
static inline void speex_resampler_destroy(SpeexResamplerState*)
{
}
static inline int speex_resampler_process_interleaved_int(SpeexResamplerState*, const int16_t*, uint32_t*, int16_t*, uint32_t*)
{ return 0; }
