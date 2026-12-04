/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements audio decoding and passes the decoded
  frames to the renderer.
 *******************************************************************/

#pragma once
#include "base/rm_types.h"
#include "base/rm_queue.h"
#include "base/rm_utils_av.h"

NAMESPACE_RIME_BEGIN

class RmAudioDecoder : public RmPipeline {

public:
    RmAudioDecoder() {
        m_resample_buffer.resize(1024 * 512);
    };

    ~RmAudioDecoder() {
        if (m_running) {
            RM_LOGERROR("[ADecoder] Not closed before destruction\n");
            close();
        }
        RM_LOGINFO("[ADecoder] ~RmAudioDecoder destroyed\n");
    }

    void init(RmPacketQueue* audio_q, RmAudioBuffer* audio_buffer) {
        m_audio_pkt_queue = audio_q;
        m_audio_buffer = audio_buffer;
    }

    void setSeekDoneCallback(RmDecoderSeekDoneCallback cb) {
        m_seek_done_cb = std::move(cb);
    }

public:
    static AVCodecContext* createAudioCodec(AVCodecParameters* codec_params, const RmOpenOptions& opts) {
        if (!codec_params) {
            RM_LOGERROR("[ADecoder] Stream is invalid\n");
            return nullptr;
        }

        const AVCodec* codec = avcodec_find_decoder(codec_params->codec_id);
        if (!codec) {
            RM_LOGERROR("[ADecoder] avcodec_find_decoder error, id = %d\n", static_cast<int>(codec_params->codec_id));
            return nullptr;
        }

        AVCodecContext* codec_ctx = avcodec_alloc_context3(codec);
        if (!codec_ctx) {
            RM_LOGERROR("[ADecoder] avcodec_alloc_context3 error\n");
            return nullptr;
        }

        int ret = avcodec_parameters_to_context(codec_ctx, codec_params);
        if (ret < 0) {
            RM_LOGERROR("[ADecoder] avcodec_parameters_to_context error, ret = %d\n", ret);
            avcodec_free_context(&codec_ctx);
            return nullptr;
        }

        AVDictionary* open_opts = nullptr;
        for (const auto& it : opts.ff_open_audio_opts) {
            av_dict_set(&open_opts, it.first.c_str(), it.second.c_str(), 0);
        }

        ret = avcodec_open2(codec_ctx, codec, &open_opts);
        if (ret != 0) {
            RM_LOGERROR("[ADecoder] avcodec_open2 error, ret = %d\n", ret);
            avcodec_free_context(&codec_ctx);
            av_dict_free(&open_opts);
            return nullptr;
        }
        av_dict_free(&open_opts);

        // Success
        return codec_ctx;
    }

public:
    bool open(const RmOpenParams& open_params, const RmStreamInfo& stream_info, 
        const RmAudioSpec& out_audio_spec, AVCodecParameters* codec_params) {
        if (codec_params == nullptr
            || out_audio_spec.channels <= 0
            || out_audio_spec.sample_rate <= 0
            || m_audio_pkt_queue == nullptr
            || m_audio_buffer == nullptr
            || !m_seek_done_cb) {
            RM_LOGERROR("[ADecoder] Failed to open, params are invalid\n");
            return false;
        }
        if (m_thread.joinable()) {
            RM_LOGERROR("[ADecoder] Failed to open: work thread <%s> is running\n",
                thread_id_str(m_thread.get_id()).c_str());
            return false;
        }

        int64_t open_start_time = now_time_ms();
        AVCodecContext* codec_ctx = RmAudioDecoder::createAudioCodec(codec_params, open_params.opts);
        if (codec_ctx == nullptr) {
            RM_LOGERROR("[ADecoder] Failed to open, create codec error\n");
            return false;
        }

        SwrContext* swr_ctx = initSwrContext(codec_ctx, out_audio_spec);
        if (swr_ctx == nullptr) {
            RM_LOGERROR("[ADecoder] Failed to open, init SwrContext error\n");
            if (codec_ctx) {
                avcodec_free_context(&codec_ctx);
            }
            return false;
        }

        // Success
        reset();

        m_out_audio_spec = out_audio_spec;
        m_codec_ctx = codec_ctx;
        m_swr_ctx = swr_ctx;

        m_active = true;
        m_running = true;
        m_paused = false;
        m_opened = true;

        // Start the decoding thread
        m_thread = std::thread(&RmAudioDecoder::audioDecodeLoop, this, stream_info);
        RM_LOGINFO("[ADecoder] Decoder opened, thread = %s, cost = %lld ms\n",
            thread_id_str(m_thread.get_id()).c_str(), now_time_ms() - open_start_time);

        return true;
    }

    void close() {
        if (!isActive()) {
            return;
        }

        int64_t start_time = now_time_ms();
        m_running = false;
        wakeup();

        if (m_thread.joinable()) {
            m_thread.join();
        }
        m_thread = std::thread();

        reset();
        RM_LOGINFO("[ADecoder] ADecoder closed, cost = %lld ms\n", now_time_ms() - start_time);
    };

    void pause(bool paused) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[ADecoder] Pause decoder, old = %d, new = %d\n", m_paused.load(), paused);
        m_paused = paused;
        wakeup();
    }

    void suspend(bool suspended) {
        if (!isActive()) {
            return;
        }

        RM_LOGINFO("[ADecoder] Suspend decoder, old = %d, new = %d\n", m_suspended.load(), suspended);
        m_suspended = suspended;
        wakeup();
    }

    bool isSeeking() {
        return m_seeking.load();
    }

    void wakeup() {
        if (!isActive()) {
            return;
        }

        m_audio_pkt_queue->wakeup_pop_wait();
        m_audio_buffer->wakeup_write_wait();
    }

private:
    void audioDecodeLoop(RmStreamInfo stream_info) {
        RM_LOGINFO("[ADecoder] Enter loop\n");

        AVFrame* audio_frame = av_frame_alloc();
        int64_t last_catchup_frame_pts = 0;

        while (m_running) {
            if (m_suspended.load()) {
                wait_for(RM_SUSPEND_SLEEP_TIME);
                continue; // Suspended
            }

            // Peek packet
            AVPacket* peek_pkt = nullptr;
            bool has_ptk = m_audio_pkt_queue->peek(&peek_pkt);
            bool is_restricted = true;

            if (has_ptk && peek_pkt != nullptr) {
                RmBufferType pkt_type = getPacketType(peek_pkt);
                if (pkt_type == RM_BUFFERTYPE_SEEK
                    || pkt_type == RM_BUFFERTYPE_EOF) {
                    is_restricted = false;
                }
            }

            if (is_restricted) {
                // If buffer is full, no read to read more
                size_t seeking_capacity = static_cast<size_t>(m_audio_buffer->capacity() * 1.20f);
                size_t max_allowed_size = m_seeking.load() ? seeking_capacity : m_audio_buffer->capacity();
                if (m_audio_buffer->size() >= max_allowed_size) {
                    wait_for(10);
                    continue;
                }

                // Pause
                bool can_paused = true;
                if (m_seeking) {
                    can_paused = false;
                }

                if (m_paused && can_paused) {
                    wait_for(RM_PAUSE_SLEEP_TIME);
                    continue;
                }
            }

            // Read packet from queue
            AVPacket* pkt = m_audio_pkt_queue->pop(RM_AUDIO_DECODING_POP_TIMEOUT);
            if (!pkt) {
                continue;
            }

            // Handle seek packet
            RmBufferType pkt_type = getPacketType(pkt);
            if (pkt_type == RM_BUFFERTYPE_SEEK) {
                RM_LOGINFO("[ADecoder] Receive seek packet, pos = %.2f s\n", us2sec(pkt->pts));
                m_audio_buffer->clear();
                avcodec_flush_buffers(m_codec_ctx);

                m_seek_target_pos = pkt->pts;
                m_seeking = true;
                m_audio_pkt_queue->release(pkt);
                continue;
            }

            // Defines recv_frame_handler
            RmFunctor<int(AVRational)> recv_frame_handler(this, audio_frame, &last_catchup_frame_pts,
                [](void** userdata, AVRational time_base) {
                RmAudioDecoder* decoder = (RmAudioDecoder*)userdata[0];
                AVFrame* audio_frame = (AVFrame*)userdata[1];
                int64_t& last_catchup_frame_pts = *((int64_t*)userdata[2]);

                int recv_ret = avcodec_receive_frame(decoder->m_codec_ctx, audio_frame);
                if (recv_ret != 0) {
                    return recv_ret;
                }
                // recv_ret == 0

                audio_frame->time_base = time_base;
                int64_t pts = getFramePts(audio_frame);
                if (pts == AV_NOPTS_VALUE) {
                    RM_LOGERROR("[ADecoder] Cannot get frame pts\n");
                    pts = 0;
                }

                // Handle the seek catch-up
                if (decoder->m_seeking.load()) {
                    // If the frame's PTS has not yet reached the seek target, drop it; otherwise stop catching up.
                    last_catchup_frame_pts = pts;
                    if (pts < decoder->m_seek_target_pos
                        && (decoder->m_seek_target_pos - pts > 0)) {
                        av_frame_unref(audio_frame);
                        return 0; // Drop the frame
                    } else {
                        RM_LOGINFO("[ADecoder] Seek catch-up completed. target = %.2f s, frame_pts = %.2f s\n",
                            us2sec(decoder->m_seek_target_pos), us2sec(pts));
                        decoder->m_seeking.store(false);
                        decoder->m_seek_done_cb(RM_MEDIATYPE_AUDIO, decoder->m_seek_target_pos, true);
                    }
                }

                // Process data in audio frame and write into buffer
                decoder->resample(audio_frame, pts);
                av_frame_unref(audio_frame);

                return 0;
            });

            // Handle EOF packet
            if (pkt_type == RM_BUFFERTYPE_EOF) {
                RM_LOGINFO("[ADecoder] Receive EOF packet\n");

                // Drains remaining frames in the decoder
                int drain_send_ret = avcodec_send_packet(m_codec_ctx, nullptr);
                int drain_frame_count = 0;

                if (drain_send_ret == 0 || drain_send_ret == AVERROR_EOF) {
                    while (m_running) {
                        int recv_ret = recv_frame_handler(stream_info.audio.time_base);
                        if (recv_ret != 0) {
                            if (recv_ret != AVERROR_EOF && recv_ret != AVERROR(EAGAIN)) {
                                RM_LOGERROR("[ADecoder] Drains avcodec_receive_frame error, ret = %d (%s)\n",
                                    recv_ret, avError(recv_ret).c_str());
                            }
                            break;
                        } else {
                            drain_frame_count++;
                        }
                    } // while

                    RM_LOGINFO("[ADecoder] Drains %d remaining frames in the decoder at EOF\n", drain_frame_count);
                }

                // Check seeking state
                if (m_seeking.load()) {
                    int64_t seek_pos = m_seek_target_pos;
                    RM_LOGERROR("[ADecoder] Restore seeking state at EOF. seek_pos = %.2f s, last_catchup_pts = %.2f s\n",
                        us2sec(seek_pos), us2sec(last_catchup_frame_pts));

                    m_seeking = false;
                    m_seek_target_pos = 0;
                    m_seek_done_cb(RM_MEDIATYPE_AUDIO, seek_pos, false);
                }
                
                // Release the packet
                m_audio_pkt_queue->release(pkt);
                continue;
            }

            // Receive normal packet
            AVRational time_base = pkt->time_base;
            if (!isTimebaseValid(time_base)) {
                time_base = stream_info.audio.time_base;
            }

            // Send the compressed packet to the decoder
            int send_ret = avcodec_send_packet(m_codec_ctx, pkt);
            
            // Drain frames to retry to send the packet when EAGAIN
            if (send_ret == AVERROR(EAGAIN)) {
                RM_LOGERROR("[ADecoder] avcodec_send_packet returned EAGAIN, draining frames to retry...\n");
                int retry_drain_count = 0;
                int max_retry_count = RM_SEND_PACKET_EAGAIN_MAX_RETRY_COUNT;
                bool success = false;

                while (retry_drain_count < max_retry_count && m_running) {
                    retry_drain_count++;

                    // Receive frame
                    int recv_ret = recv_frame_handler(time_base);
                    if (recv_ret != 0) {
                        if (isReceiveFrameFatalError(recv_ret)) {
                            RM_LOGERROR("[ADecoder] Fatal error while draining frames, ret = %d (%s)\n",
                                recv_ret, avError(recv_ret).c_str());
                            break;
                        } else {
                            RM_LOGWARN("[ADecoder] Non-fatal error while draining frames, ret = %d (%s)\n",
                                recv_ret, avError(recv_ret).c_str());
                            wait_for(2);
                        }
                    }

                    // Send packet
                    int again_send_ret = avcodec_send_packet(m_codec_ctx, pkt);
                    if (again_send_ret == 0) {
                        success = true;
                        break;
                    }
                    if (isSendPacketFatalError(again_send_ret)) {
                        RM_LOGINFO("[ADecoder] avcodec_send_packet fatal error while handling EAGAIN, ret = %d (%s)\n",
                            again_send_ret, avError(again_send_ret).c_str());
                        break;
                    }
                } // while

                if (!success) {
                    RM_LOGERROR("[ADecoder] Failed to send packet after draining, drop the packet\n");
                    m_audio_pkt_queue->release(pkt);
                    continue;
                } else {
                    send_ret = 0;
                }
            } // EAGAIN

            // Handle the avcodec_send_packet result
            if (send_ret == 0) { // Ok, receive all PCM frames
                while (m_running) {
                    int recv_ret = recv_frame_handler(time_base);
                    if (recv_ret != 0) {
                        if (recv_ret != AVERROR(EAGAIN) && recv_ret != AVERROR_EOF) {
                            RM_LOGERROR("[ADecoder] avcodec_receive_frame error, ret = %d (%s)\n", recv_ret, avError(recv_ret).c_str());
                        }
                        break;
                    }
                }
            } else if (isSendPacketFatalError(send_ret)) { // Fatal error, async close the pipeline
                RM_LOGINFO("[ADecoder] avcodec_send_packet fatal error, ret = %d (%s)\n", send_ret, avError(send_ret).c_str());
                m_close_pipeline_cb(m_session_id, RmCloseError{ RM_CLOSE_REASON_AUDIO_DECODE_ERROR, send_ret });
                break; // Quit loop
            } else if (send_ret == AVERROR_EOF) { // EOF
                RM_LOGINFO("[ADecoder] avcodec_send_packet: AVERROR_EOF\n");
                wait_for(10);
            } else { // Delay and retry
                RM_LOGINFO("[ADecoder] avcodec_send_packet error, ret = %d (%s)\n", send_ret, avError(send_ret).c_str());
                wait_for(10);
            } // avcodec_send_packet

            // Free packet
            m_audio_pkt_queue->release(pkt);
        }

        // Quit loop
        av_frame_free(&audio_frame);
        RM_LOGINFO("[ADecoder] Quit loop\n");
    }

    void reset() {
        resetBaseParams();
        m_out_audio_spec = RmAudioSpec();
        m_seeking = false;
        m_seek_target_pos = 0;

        if (m_swr_ctx) {
            swr_free(&m_swr_ctx);
        }
        if (m_codec_ctx) {
            avcodec_free_context(&m_codec_ctx);
        }
    }

    // Use the condition variable in the queue to wait for events, 
    // enabling the entire loop to respond to events.
    void wait_for(int ms) {
        m_audio_buffer->wait_for_write(ms);
    }

private:
    static SwrContext* initSwrContext(AVCodecContext* codec_ctx, const RmAudioSpec& out_audio_spec) {
        // Get the channel layout of the output
        AVChannelLayout out_ch_layout;
        av_channel_layout_default(&out_ch_layout, out_audio_spec.channels);

        // Configure and initialize the resampling context to resample audio buffer
        SwrContext* swr_ctx = nullptr;
        int ret = swr_alloc_set_opts2(&swr_ctx, &out_ch_layout, out_audio_spec.sample_fmt, out_audio_spec.sample_rate,
            &codec_ctx->ch_layout, codec_ctx->sample_fmt, codec_ctx->sample_rate, 0, nullptr);
        if (ret != 0) {
            RM_LOGERROR("[ADecoder] Failed to alloc swr error: %d\n", ret);
            return nullptr;
        }

        ret = swr_init(swr_ctx);
        av_channel_layout_uninit(&out_ch_layout);

        if (ret < 0) {
            swr_free(&swr_ctx);
            return nullptr;
        }

        return swr_ctx;
    }

    void resample(AVFrame* audio_frame, int64_t pts) {
        if (m_swr_ctx == nullptr || audio_frame == nullptr || m_audio_buffer == nullptr) {
            return;
        }

        // Calculate the maximum number of samples expected for resampling.
        int max_out_samples = static_cast<int>(av_rescale_rnd(
            swr_get_delay(m_swr_ctx, m_codec_ctx->sample_rate) + audio_frame->nb_samples,
            m_out_audio_spec.sample_rate, m_codec_ctx->sample_rate, AV_ROUND_UP
        ));

        // Calculate the byte size of the memory buffer required for resampling
        int out_byte_size = av_samples_get_buffer_size(nullptr, m_out_audio_spec.channels, max_out_samples, m_out_audio_spec.sample_fmt, 1);
        if (out_byte_size <= 0) {
            return;
        }
        // If the resampling buffer does not have enough space, reallocate sufficient memory.
        if (out_byte_size > m_resample_buffer.size()) {
            m_resample_buffer.resize(out_byte_size);
        }

        // Resample audio to convert the decoded raw audio frames into the target format,
        uint8_t* out_data[1] = { m_resample_buffer.data() };
        int converted_samples = swr_convert(
            m_swr_ctx, out_data, max_out_samples,
            const_cast<const uint8_t**>(audio_frame->data), audio_frame->nb_samples
        );

        // Save the resampled PCM data to the buffer.
        // audio_frame->nb_samples = converted_samples
        if (converted_samples > 0 && m_audio_buffer) {
            int data_size = converted_samples * m_out_audio_spec.channels * av_get_bytes_per_sample(m_out_audio_spec.sample_fmt);

            int64_t converted_duration = 0;
            if (m_out_audio_spec.sample_rate > 0) {
                converted_duration = (static_cast<int64_t>(converted_samples) * RM_TIME_BASE_US) / m_out_audio_spec.sample_rate;
            }

            m_audio_buffer->write(m_resample_buffer.data(), data_size, converted_duration, pts);
        }
    }
    

private:
    std::thread m_thread;
    RmPacketQueue* m_audio_pkt_queue = nullptr;
    RmAudioBuffer* m_audio_buffer = nullptr;
    RmAudioSpec m_out_audio_spec;

    AVCodecContext* m_codec_ctx = nullptr;
    SwrContext* m_swr_ctx = nullptr;
    std::vector<uint8_t> m_resample_buffer;

    // Seeking
    std::atomic<bool> m_seeking{ false };
    std::atomic<int64_t> m_seek_target_pos{ 0 };
    RmDecoderSeekDoneCallback m_seek_done_cb;
};

NAMESPACE_RIME_END