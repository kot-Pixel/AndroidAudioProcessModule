/**
 * audio3a.h  –  3A Audio Processing Library
 *
 * Provides echo cancellation (AEC), noise suppression (NS),
 * and high-pass filtering for real-time audio pipelines.
 *
 * Fixed pipeline (always active):
 *   HPF  – removes DC offset and sub-bass interference
 *   NS   – suppresses background noise (level configurable at create time)
 *
 * Dynamic:
 *   AEC  – echo cancellation, toggled via audio3a_set_aec_active()
 *          Enable when speaker playback starts, disable when it stops.
 *
 * Thread-safety:
 *   All functions are thread-safe. Internal locking serialises
 *   concurrent process / set_aec_active calls.
 */

#ifndef AUDIO3A_H
#define AUDIO3A_H

#include <stdint.h>

#if defined(_WIN32)
#  define AUDIO3A_API __declspec(dllexport)
#else
#  define AUDIO3A_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/*  Types                                                              */
/* ------------------------------------------------------------------ */

/** Opaque processing handle. */
typedef void* Audio3aHandle;

/** Noise suppression aggressiveness. */
typedef enum {
    AUDIO3A_NS_LOW       = 0,
    AUDIO3A_NS_MODERATE  = 1,
    AUDIO3A_NS_HIGH      = 2,
    AUDIO3A_NS_VERY_HIGH = 3,
} Audio3aNsLevel;

/** Return codes. */
typedef enum {
    AUDIO3A_OK              =  0,
    AUDIO3A_ERR_INVALID_ARG = -1,
    AUDIO3A_ERR_INTERNAL    = -2,
    AUDIO3A_ERR_FRAME_SIZE  = -3,
} Audio3aStatus;

/**
 * Creation config.
 * Zero-initialise the struct and fill only the fields you need;
 * all zero values fall back to sensible defaults.
 */
typedef struct {
    /** Sample rate in Hz: 8000 / 16000 / 32000 / 48000. Default: 48000. */
    int sample_rate_hz;

    /** Render-to-capture round-trip delay estimate in ms. Default: 100. */
    int stream_delay_ms;

    /** NS aggressiveness. Default (0) → AUDIO3A_NS_VERY_HIGH. */
    Audio3aNsLevel ns_level;

    /** Set to 1 if AEC should be active immediately after create.
     *  Default: 0 (AEC off, enable later via audio3a_set_aec_active). */
    int aec_active_on_start;
} Audio3aConfig;

/** Real-time metrics snapshot. */
typedef struct {
    /** Echo Return Loss Enhancement in dB. 0 when AEC is inactive. */
    double erle_db;
    /** Delay value currently in use (ms). */
    int    delay_ms;
    /** 1 if AEC is currently active, 0 otherwise. */
    int    aec_active;
} Audio3aMetrics;

/* ------------------------------------------------------------------ */
/*  Lifecycle                                                          */
/* ------------------------------------------------------------------ */

/**
 * Create a 3A processor.
 *
 * @param config  Configuration, or NULL for defaults
 *                (48 kHz, 100 ms delay, NS VeryHigh, AEC off).
 * @return        Handle on success, NULL on failure.
 */
AUDIO3A_API Audio3aHandle audio3a_create(const Audio3aConfig* config);

/**
 * Destroy a 3A processor and release all resources.
 * Safe to call with NULL.
 */
AUDIO3A_API void audio3a_destroy(Audio3aHandle handle);

/* ------------------------------------------------------------------ */
/*  Processing                                                         */
/* ------------------------------------------------------------------ */

/**
 * Submit a speaker (render / far-end) frame as AEC reference.
 *
 * Call once per frame written to the speaker, BEFORE processing the
 * corresponding microphone frame. If AEC is inactive this is a no-op.
 *
 * @param far_pcm     Mono int16 PCM, must contain exactly
 *                    sample_rate_hz / 100 samples (one 10 ms frame).
 * @param num_frames  Frame length in samples (sample_rate_hz / 100).
 */
AUDIO3A_API Audio3aStatus audio3a_process_render(Audio3aHandle  handle,
                                                 const int16_t* far_pcm,
                                                 int            num_frames);

/**
 * Process a microphone (capture / near-end) frame through NS and AEC.
 *
 * @param in_pcm      Raw microphone PCM, mono int16.
 * @param out_pcm     Processed output PCM, same format. May alias in_pcm.
 * @param num_frames  Frame length in samples (sample_rate_hz / 100).
 */
AUDIO3A_API Audio3aStatus audio3a_process_capture(Audio3aHandle  handle,
                                                  const int16_t* in_pcm,
                                                  int16_t*       out_pcm,
                                                  int            num_frames);

/* ------------------------------------------------------------------ */
/*  Runtime control                                                    */
/* ------------------------------------------------------------------ */

/**
 * Enable or disable echo cancellation.
 *
 *   Playback starts → audio3a_set_aec_active(h, 1)
 *   Playback stops  → audio3a_set_aec_active(h, 0)
 *
 * NS and HPF are unaffected and continue running regardless.
 * AEC re-converges over ~0.5–1 s after being re-enabled.
 * Calling with the same value as the current state is a no-op.
 *
 * @param active  1 = enable AEC, 0 = disable AEC.
 */
AUDIO3A_API void audio3a_set_aec_active(Audio3aHandle handle, int active);

/**
 * Update the render-to-capture delay estimate at runtime.
 * @param delay_ms  New delay in milliseconds.
 */
AUDIO3A_API void audio3a_set_delay_ms(Audio3aHandle handle, int delay_ms);

/* ------------------------------------------------------------------ */
/*  Diagnostics                                                        */
/* ------------------------------------------------------------------ */

/**
 * Read current processing metrics.
 * @return AUDIO3A_OK on success.
 */
AUDIO3A_API Audio3aStatus audio3a_get_metrics(Audio3aHandle   handle,
                                              Audio3aMetrics* metrics);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO3A_H */
