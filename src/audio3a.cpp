#include "audio3a.h"

#include <mutex>

#include "modules/audio_processing/include/audio_processing.h"

/* ------------------------------------------------------------------ */
/*  Internal context                                                   */
/* ------------------------------------------------------------------ */

struct Audio3aContext {
    rtc::scoped_refptr<webrtc::AudioProcessing> apm;
    webrtc::StreamConfig stream_cfg;

    const int   sample_rate_hz;
    const int   frame_len;        // sample_rate_hz / 100  (10 ms)
    int         delay_ms;

    const webrtc::AudioProcessing::Config::NoiseSuppression::Level ns_level;

    std::mutex  mtx;
    bool        aec_active;

    Audio3aContext(int sr, int delay,
                   webrtc::AudioProcessing::Config::NoiseSuppression::Level ns,
                   bool aec_on)
        : stream_cfg(sr, 1),
          sample_rate_hz(sr),
          frame_len(sr / 100),
          delay_ms(delay),
          ns_level(ns),
          aec_active(aec_on) {}
};

/* ------------------------------------------------------------------ */
/*  Helpers                                                            */
/* ------------------------------------------------------------------ */

static webrtc::AudioProcessing::Config::NoiseSuppression::Level
toNsLevel(Audio3aNsLevel lvl) {
    using NS = webrtc::AudioProcessing::Config::NoiseSuppression;
    switch (lvl) {
        case AUDIO3A_NS_LOW:       return NS::kLow;
        case AUDIO3A_NS_MODERATE:  return NS::kModerate;
        case AUDIO3A_NS_HIGH:      return NS::kHigh;
        case AUDIO3A_NS_VERY_HIGH: return NS::kVeryHigh;
    }
    return NS::kVeryHigh;
}

static webrtc::AudioProcessing::Config
buildConfig(const Audio3aContext& ctx, bool aec_on) {
    webrtc::AudioProcessing::Config cfg;

    cfg.echo_canceller.enabled                     = aec_on;
    cfg.echo_canceller.enforce_high_pass_filtering = aec_on;

    cfg.high_pass_filter.enabled = true;   // always on

    cfg.noise_suppression.enabled = true;  // always on
    cfg.noise_suppression.level   = ctx.ns_level;
    cfg.noise_suppression.analyze_linear_aec_output_when_available = aec_on;

    cfg.gain_controller2.enabled = false;

    return cfg;
}

/* ------------------------------------------------------------------ */
/*  Lifecycle                                                          */
/* ------------------------------------------------------------------ */

Audio3aHandle audio3a_create(const Audio3aConfig* config) {
    int            sr      = 48000;
    int            delay   = 100;
    Audio3aNsLevel ns_lvl  = AUDIO3A_NS_VERY_HIGH;
    bool           aec_on  = false;

    if (config) {
        if (config->sample_rate_hz  != 0) sr    = config->sample_rate_hz;
        if (config->stream_delay_ms != 0) delay = config->stream_delay_ms;
        ns_lvl = config->ns_level;
        aec_on = (config->aec_active_on_start != 0);
    }

    if (sr != 8000 && sr != 16000 && sr != 32000 && sr != 48000)
        return nullptr;

    auto* ctx = new Audio3aContext(sr, delay, toNsLevel(ns_lvl), aec_on);

    webrtc::AudioProcessingBuilder builder;
    builder.SetConfig(buildConfig(*ctx, aec_on));
    ctx->apm = builder.Create();
    if (!ctx->apm) { delete ctx; return nullptr; }

    return static_cast<Audio3aHandle>(ctx);
}

void audio3a_destroy(Audio3aHandle handle) {
    if (!handle) return;
    delete static_cast<Audio3aContext*>(handle);
}

/* ------------------------------------------------------------------ */
/*  Processing                                                         */
/* ------------------------------------------------------------------ */

Audio3aStatus audio3a_process_render(Audio3aHandle  handle,
                                     const int16_t* far_pcm,
                                     int            num_frames) {
    if (!handle || !far_pcm) return AUDIO3A_ERR_INVALID_ARG;

    auto* ctx = static_cast<Audio3aContext*>(handle);

    std::lock_guard<std::mutex> lk(ctx->mtx);

    if (!ctx->aec_active) return AUDIO3A_OK;  // no-op when AEC is off
    if (num_frames != ctx->frame_len) return AUDIO3A_ERR_FRAME_SIZE;

    float far_f[480];
    for (int i = 0; i < num_frames; ++i)
        far_f[i] = far_pcm[i] / 32767.0f;

    float        out_buf[480];
    const float* in_ptr[1]  = {far_f};
    float*       out_ptr[1] = {out_buf};

    const int rc = ctx->apm->ProcessReverseStream(
        in_ptr, ctx->stream_cfg, ctx->stream_cfg, out_ptr);

    return (rc == 0) ? AUDIO3A_OK : AUDIO3A_ERR_INTERNAL;
}

Audio3aStatus audio3a_process_capture(Audio3aHandle  handle,
                                      const int16_t* in_pcm,
                                      int16_t*       out_pcm,
                                      int            num_frames) {
    if (!handle || !in_pcm || !out_pcm) return AUDIO3A_ERR_INVALID_ARG;

    auto* ctx = static_cast<Audio3aContext*>(handle);
    if (num_frames != ctx->frame_len) return AUDIO3A_ERR_FRAME_SIZE;

    float near_f[480];
    float out_f[480];

    for (int i = 0; i < num_frames; ++i)
        near_f[i] = in_pcm[i] / 32767.0f;

    float* in_ptr[1]  = {near_f};
    float* out_ptr[1] = {out_f};

    {
        std::lock_guard<std::mutex> lk(ctx->mtx);
        ctx->apm->set_stream_delay_ms(ctx->delay_ms);
        const int rc = ctx->apm->ProcessStream(
            in_ptr, ctx->stream_cfg, ctx->stream_cfg, out_ptr);
        if (rc != 0) return AUDIO3A_ERR_INTERNAL;
    }

    for (int i = 0; i < num_frames; ++i) {
        float s = out_f[i] * 32767.0f;
        if (s >  32767.0f) s =  32767.0f;
        if (s < -32768.0f) s = -32768.0f;
        out_pcm[i] = static_cast<int16_t>(s);
    }

    return AUDIO3A_OK;
}

/* ------------------------------------------------------------------ */
/*  Runtime control                                                    */
/* ------------------------------------------------------------------ */

void audio3a_set_aec_active(Audio3aHandle handle, int active) {
    if (!handle) return;
    auto* ctx = static_cast<Audio3aContext*>(handle);

    const bool want = (active != 0);
    std::lock_guard<std::mutex> lk(ctx->mtx);
    if (ctx->aec_active == want) return;  // no-op

    ctx->aec_active = want;
    ctx->apm->ApplyConfig(buildConfig(*ctx, want));
}

void audio3a_set_delay_ms(Audio3aHandle handle, int delay_ms) {
    if (!handle) return;
    auto* ctx = static_cast<Audio3aContext*>(handle);
    std::lock_guard<std::mutex> lk(ctx->mtx);
    ctx->delay_ms = delay_ms;
}

/* ------------------------------------------------------------------ */
/*  Diagnostics                                                        */
/* ------------------------------------------------------------------ */

Audio3aStatus audio3a_get_metrics(Audio3aHandle   handle,
                                  Audio3aMetrics* metrics) {
    if (!handle || !metrics) return AUDIO3A_ERR_INVALID_ARG;
    auto* ctx = static_cast<Audio3aContext*>(handle);

    std::lock_guard<std::mutex> lk(ctx->mtx);
    const auto stats = ctx->apm->GetStatistics();
    metrics->erle_db   = (stats.echo_return_loss_enhancement.has_value() && ctx->aec_active)
                         ? stats.echo_return_loss_enhancement.value() : 0.0;
    metrics->delay_ms  = ctx->delay_ms;
    metrics->aec_active = ctx->aec_active ? 1 : 0;

    return AUDIO3A_OK;
}
