/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements audio rendering.
 *******************************************************************/

#pragma once
#include <algorithm>
#include <vector>
#include "base/rm_types.h"
#include "base/rm_queue.h"
#include "rm_clock.h"

 // Import signalsmith
#ifdef RM_OS_WIN
RM_DISABLE_WARNING_PUSH
RM_DISABLE_WARNING(4305)
RM_DISABLE_WARNING(4244)
#endif

#include "../3rdparty/signalsmith-stretch/signalsmith-stretch.h"
using SignalsmithStretch = ::signalsmith::stretch::SignalsmithStretch<float>;

#ifdef RM_OS_WIN
RM_DISABLE_WARNING_POP
#endif

// Import mini-audio
#ifdef RM_OS_iOS
    // Avoid definition conflicts of AVMediaType in iOS and ffmpeg
    #pragma push_macro("AVMediaType")
    #undef AVMediaType
    #define AVMediaType RM_AVMediaType

    #define MINIAUDIO_IMPLEMENTATION
    #include "../3rdparty/miniaudio/miniaudio.h"

    #undef AVMediaType
    #pragma pop_macro("AVMediaType")
#else
    #define MINIAUDIO_IMPLEMENTATION
    #include "../3rdparty/miniaudio/miniaudio.h"
#endif

NAMESPACE_RIME_BEGIN

inline AVSampleFormat miniaudioToAvAudioFormat(ma_format fmt) {
    switch (fmt) {
        case ma_format_u8:
            return AV_SAMPLE_FMT_U8;
        case ma_format_s16:
            return AV_SAMPLE_FMT_S16;
        case ma_format_s32:
            return AV_SAMPLE_FMT_S32;
        case ma_format_f32:
            return AV_SAMPLE_FMT_FLT;
        default:
            return AV_SAMPLE_FMT_S16;
    }
}

inline ma_format avToMiniaudioFormat(AVSampleFormat av_fmt) {
    switch (av_fmt) {
        case AV_SAMPLE_FMT_U8:
        case AV_SAMPLE_FMT_U8P:
            return ma_format_u8;
        case AV_SAMPLE_FMT_S16:
        case AV_SAMPLE_FMT_S16P:
            return ma_format_s16;
        case AV_SAMPLE_FMT_S32:
        case AV_SAMPLE_FMT_S32P:
            return ma_format_s32;
        case AV_SAMPLE_FMT_FLT:
        case AV_SAMPLE_FMT_FLTP:
        case AV_SAMPLE_FMT_DBL:
        case AV_SAMPLE_FMT_DBLP:
            return ma_format_f32;
        default:
            return ma_format_s16;
    }
}

class RmAudioRenderer : public RmPipeline {
public:
    ~RmAudioRenderer() {
        if (m_running) {
            RM_LOGERROR("[ARenderer] Not closed before destruction\n");
            close();
        }
        RM_LOGINFO("[ARenderer] ~RmAudioRenderer destroyed\n");
    }

    void init(RmAudioBuffer* audio_buffer, RmClock* clock) {
        m_audio_buffer = audio_buffer;
        m_clock = clock;
    }

public:
    bool open(const RmOpenParams& open_params, const RmStreamInfo& stream_info, RmAudioSpec& audio_spec) {
        if (!m_audio_buffer || !m_clock) {
            RM_LOGERROR("[ARenderer] Failed to open, params are invalid\n");
            return false;
        }

        int64_t open_start_time = now_time_ms();

        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = avToMiniaudioFormat(audio_spec.sample_fmt);
        config.playback.channels = audio_spec.channels > 0 ? audio_spec.channels : 2;
        config.sampleRate = audio_spec.sample_rate > 0 ? audio_spec.sample_rate : 44100;
        config.dataCallback = miniaudio_audioCallback;
        config.pUserData = this;

#if defined(RM_OS_iOS) || defined(RM_OS_ANDROID)
        uint32_t period_frames = config.sampleRate * 0.03;
        period_frames = clamp_value(period_frames, 256u, 2048u);
        config.periodSizeInFrames = period_frames;
#endif

        if (ma_device_init(nullptr, &config, &m_device) != MA_SUCCESS) {
            RM_LOGERROR("[ARenderer] Failed to open, audio device initialization failed\n");
            return false;
        }

        if (ma_device_start(&m_device) != MA_SUCCESS) {
            RM_LOGERROR("[ARenderer] Failed to start audio device\n");
            ma_device_uninit(&m_device);
            return false;
        }

        // Success
        reset();

        m_audio_spec = audio_spec;
        m_audio_spec.sample_rate = m_device.sampleRate;
        m_audio_spec.channels = m_device.playback.channels;
        m_audio_spec.sample_fmt = miniaudioToAvAudioFormat(m_device.playback.format);
        audio_spec = m_audio_spec;

        m_stretch.presetDefault(m_audio_spec.channels, float(m_audio_spec.sample_rate));

        m_session_id = open_params.session_id;
        m_active = true;
        m_running = true;
        m_paused = false;
        m_opened = true;
        m_audio_opened = true;
        
        RM_LOGINFO("[ARenderer] Renderer opened, cost = %lld ms"
            ", channels = %d, sample_rate = %d, sample_fmt = %d, backend = %s\n",
            now_time_ms() - open_start_time,
            m_audio_spec.channels, 
            m_audio_spec.sample_rate,
            static_cast<int>(m_audio_spec.sample_fmt), 
            ma_get_backend_name(m_device.pContext->backend));

        return true;
    }

    void close() {
        if (!isActive()) {
            return;
        }

        int64_t start_time = now_time_ms();
        m_running = false;
        m_paused = false;

        if (m_audio_opened) {
            m_audio_opened = false;
            ma_device_uninit(&m_device);
        }

        m_stretch.reset();
        reset();
        RM_LOGINFO("[ARenderer] Renderer closed, cost = %lld ms\n", now_time_ms() - start_time);
    }

    void pause(bool paused) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[ARenderer] Pause renderer, old = %d, new = %d\n", m_paused.load(), paused);
        m_paused = paused;
    }

    void suspend(bool suspended) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[ARenderer] Suspend renderer, old = %d, new = %d\n", m_suspended.load(), suspended);
        m_suspended = suspended;
    }

    void setVolume(int32_t val) {
        m_volume = val;
    }

    int32_t getVolume() const {
        return m_volume.load();
    }

private:
    static void miniaudio_audioCallback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount) {
        RM_UNUSED(pInput);
        RmAudioRenderer* renderer = static_cast<RmAudioRenderer*>(pDevice->pUserData);
        if (renderer == nullptr) {
            return;
        }

        int64_t last_callback_time = renderer->m_last_callback_time;
        renderer->m_last_callback_time = now_time_ms();

        AVSampleFormat sample_fmt = renderer->m_audio_spec.sample_fmt;
        int channels = renderer->m_audio_spec.channels;
        int bytes_per_sample = av_get_bytes_per_sample(sample_fmt);
        int output_byte_size = static_cast<int>(frameCount * channels * bytes_per_sample);

        memset(pOutput, 0, output_byte_size);
        if (!renderer->m_running || renderer->m_suspended || renderer->m_paused || !renderer->m_audio_buffer) {
            return;
        }
        
        int32_t speed = renderer->m_clock->getSpeed();
        bool apply_speed = (speed < RM_SPEED_1X - 100 || speed > RM_SPEED_1X + 100);
        float volume_scale = static_cast<float>(renderer->m_volume.load()) / 100.0f;
        volume_scale = clamp_value(volume_scale, 0.0f, 1.0f);
        
        if(apply_speed) {
            int64_t start_time = now_time_ms();
            int64_t target_pts = AV_NOPTS_VALUE;
            size_t readed_size = 0;
            size_t remaining_size = 0;
            int req_read_frames = static_cast<int>(frameCount * speed_scale_i2d(speed));
            int req_byte_size = req_read_frames * channels * bytes_per_sample;

            if (renderer->m_audio_pcm_buffer.size() < static_cast<size_t>(req_byte_size)) {
                renderer->m_audio_pcm_buffer.resize(req_byte_size);
            }

            // Read data from buffer
            bool success = renderer->m_audio_buffer->read(renderer->m_audio_pcm_buffer.data(), req_byte_size, target_pts,
                readed_size, remaining_size, 0);
            
            if (!success || readed_size <= 0) {
                return; // Failed
            }
            
            int actual_read_frames = static_cast<int>(readed_size / (channels * bytes_per_sample));

            // Prepare input buffer
            if (renderer->m_input_channel_buffers.size() != static_cast<size_t>(channels)) {
                renderer->m_input_channel_buffers.resize(channels);
            }
            for (int c = 0; c < channels; ++c) {
                if (renderer->m_input_channel_buffers[c].size() < static_cast<size_t>(actual_read_frames)) {
                    renderer->m_input_channel_buffers[c].resize(actual_read_frames);
                }
            }

            if (renderer->m_input_pointers.size() != static_cast<size_t>(channels)) {
                renderer->m_input_pointers.resize(channels);
            }
            for (int c = 0; c < channels; ++c) {
                renderer->m_input_pointers[c] = renderer->m_input_channel_buffers[c].data();
            }

            // Convert samples to non-interleaved floats: [L][R][L][R][L][R] -> [L][L][L][R][R][R]
            if (sample_fmt == AV_SAMPLE_FMT_S16 || sample_fmt == AV_SAMPLE_FMT_S16P) {
                int16_t* pcm16 = reinterpret_cast<int16_t*>(renderer->m_audio_pcm_buffer.data());
                for (int f = 0; f < actual_read_frames; ++f) {
                    for (int c = 0; c < channels; ++c) {
                        int16_t sample = pcm16[f * channels + c];
                        renderer->m_input_channel_buffers[c][f] = static_cast<float>(sample) / 32768.0f;
                    }
                }
            } else if (sample_fmt == AV_SAMPLE_FMT_FLT || sample_fmt == AV_SAMPLE_FMT_FLTP) {
                float* pcm_float = reinterpret_cast<float*>(renderer->m_audio_pcm_buffer.data());
                for (int f = 0; f < actual_read_frames; ++f) {
                    for (int c = 0; c < channels; ++c) {
                        renderer->m_input_channel_buffers[c][f] = pcm_float[f * channels + c];
                    }
                }
            }

            // Prepare output buffer (non-interleaved float**)
            if (renderer->m_output_channel_buffers.size() != static_cast<size_t>(channels)) {
                renderer->m_output_channel_buffers.resize(channels);
            }
            for (int c = 0; c < channels; ++c) {
                if (renderer->m_output_channel_buffers[c].size() < static_cast<size_t>(frameCount)) {
                    renderer->m_output_channel_buffers[c].resize(frameCount);
                }
            }

            if (renderer->m_output_pointers.size() != static_cast<size_t>(channels)) {
                renderer->m_output_pointers.resize(channels);
            }
            for (int c = 0; c < channels; ++c) {
                renderer->m_output_pointers[c] = renderer->m_output_channel_buffers[c].data();
            }

            // Stretch the input frames to the target number of output frames.
            renderer->m_stretch.process(renderer->m_input_pointers.data(), actual_read_frames, 
                renderer->m_output_pointers.data(), frameCount);

            // Convert samples to interleaved data: [L][L][L][R][R][R] -> [L][R][L][R][L][R] 
            // and then write the data into output buffer
            if (sample_fmt == AV_SAMPLE_FMT_S16 || sample_fmt == AV_SAMPLE_FMT_S16P) {
                int16_t* out16 = static_cast<int16_t*>(pOutput);
                for (size_t f = 0; f < frameCount; ++f) {
                    for (int c = 0; c < channels; ++c) {
                        float val = renderer->m_output_channel_buffers[c][f];

                        val *= volume_scale;
                        val = clamp_value(val, -1.0f, 1.0f);
                        out16[f * channels + c] = static_cast<int16_t>(val * 32767.0f);
                    }
                }
            } else if (sample_fmt == AV_SAMPLE_FMT_FLT || sample_fmt == AV_SAMPLE_FMT_FLTP) {
                float* out_float = static_cast<float*>(pOutput);
                for (size_t f = 0; f < frameCount; ++f) {
                    for (int c = 0; c < channels; ++c) {
                        float val = renderer->m_output_channel_buffers[c][f];
                        val *= volume_scale;
                        out_float[f * channels + c] = clamp_value(val, -1.0f, 1.0f);
                    }
                }
            }

            // Update sync clock
            if (target_pts != AV_NOPTS_VALUE && renderer->m_clock->isSyncAudioMaster()) {
                renderer->m_clock->setSyncClock(target_pts);
            }

//#define RM_ENABLE_AUDIO_CALLBACK_LOG
#ifdef RM_ENABLE_AUDIO_CALLBACK_LOG
            // Important NOTE:
            // If cb_cost > cb_interval persists, that means the sound being played may have noises.
            RM_LOGINFO("[ARenderer] AudioCallback, cb_interval = %lld ms, cb_cost = %lld ms"
                ", req_frames = %u,  read_frames = %u, output_frames = %u"
                ", req_byte = %d, readed_byte = %d, remaining_byte = %d, output_byte = %d\n",
                now_time_ms() - last_callback_time, now_time_ms() - start_time,
                req_read_frames, actual_read_frames, frameCount, 
                req_byte_size, readed_size, remaining_size, output_byte_size);
#endif
            
        } else { // 1.0x
            int64_t target_pts = AV_NOPTS_VALUE;
            size_t readed_size = 0;
            size_t remaining_size = 0;
            
            // Read data from buffer
            bool success = renderer->m_audio_buffer->read(static_cast<uint8_t*>(pOutput), output_byte_size, target_pts,
                    readed_size, remaining_size, 0);
            if (!success || readed_size <= 0) {
                return; // Failed
            }
            
            if (readed_size < static_cast<size_t>(output_byte_size)) {
                memset(static_cast<uint8_t*>(pOutput) + readed_size, 0, output_byte_size - readed_size);
            }
            
            // Apply volume
            if (volume_scale < 0.999f) {
                size_t total_samples = frameCount * channels;

                if (sample_fmt == AV_SAMPLE_FMT_S16 || sample_fmt == AV_SAMPLE_FMT_S16P) {
                    int16_t* out16 = static_cast<int16_t*>(pOutput);
                    for (size_t i = 0; i < total_samples; ++i) {
                        out16[i] = static_cast<int16_t>(out16[i] * volume_scale);
                    }
                } else if (sample_fmt == AV_SAMPLE_FMT_FLT || sample_fmt == AV_SAMPLE_FMT_FLTP) {
                    float* out_float = static_cast<float*>(pOutput);
                    for (size_t i = 0; i < total_samples; ++i) {
                        out_float[i] = clamp_value(out_float[i] * volume_scale, -1.0f, 1.0f);
                    }
                }
            }
            
            // Update sync clock
            if (target_pts != AV_NOPTS_VALUE && renderer->m_clock->isSyncAudioMaster()) {
                renderer->m_clock->setSyncClock(target_pts);
            }
        }
    }

    // Use this function if speed feature have been moved to the audio decoder.
    static void miniaudio_audioCallbackSimple(ma_device* pDevice, void* pOutput, 
        const void* pInput, ma_uint32 frameCount) {
        RM_UNUSED(pInput);
        RmAudioRenderer* renderer = static_cast<RmAudioRenderer*>(pDevice->pUserData);
        if (renderer == nullptr) {
            return;
        }

        int64_t bytes_per_sample = av_get_bytes_per_sample(renderer->m_audio_spec.sample_fmt);
        int output_byte_size = static_cast<int>(frameCount * renderer->m_audio_spec.channels * bytes_per_sample);
        
        memset(pOutput, 0, output_byte_size);
        if (!renderer->m_running || renderer->m_paused || !renderer->m_audio_buffer) {
            return;
        }

        int64_t target_pts = AV_NOPTS_VALUE;
        size_t readed_size = 0;
        size_t remaining_size = 0;

        // Read the data
        bool success = renderer->m_audio_buffer->read(static_cast<uint8_t*>(pOutput), output_byte_size, target_pts,
            readed_size, remaining_size, 0);

        // Update sync clock
        if (success 
            && readed_size > 0 
            && target_pts != AV_NOPTS_VALUE 
            && renderer->m_clock->isSyncAudioMaster()) {
            renderer->m_clock->setSyncClock(target_pts);
        }
    }

    void reset() {
        resetBaseParams();
        m_audio_opened = false;
        m_audio_spec = RmAudioSpec();

        m_last_callback_time = 0;
        m_audio_pcm_buffer.resize(0);
        m_input_pointers.resize(0);
        m_input_channel_buffers.resize(0);
        m_output_pointers.resize(0);
        m_output_channel_buffers.resize(0);
    }

private:
    ma_device m_device;
    std::atomic<bool> m_audio_opened{ false };
    std::atomic<int32_t> m_volume{ 100 };
    std::atomic<int64_t> m_last_callback_time{ 0 };

    RmAudioSpec m_audio_spec;
    RmAudioBuffer* m_audio_buffer = nullptr;
    RmClock* m_clock = nullptr;

    // Speed
    SignalsmithStretch m_stretch;
    std::vector<uint8_t> m_audio_pcm_buffer;
    std::vector<float*> m_input_pointers;
    std::vector<std::vector<float>> m_input_channel_buffers;
    std::vector<float*> m_output_pointers;
    std::vector<std::vector<float>> m_output_channel_buffers;
};

NAMESPACE_RIME_END
