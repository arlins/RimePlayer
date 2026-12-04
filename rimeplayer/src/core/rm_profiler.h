/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements evaluations such as audio-video synchronization.
 *******************************************************************/

#pragma once
#include <chrono>
#include <mutex>
#include <cmath>
#include <algorithm>
#include <vector>
#include <cmath>
#include <memory>
#include <cstdint>
#include <string>
#include "base/rm_types.h"
#include "base/rm_utils_av.h"

NAMESPACE_RIME_BEGIN

class RmPlaybackEvaluator {
    static constexpr int kTempTimeSize = 15;
    static constexpr int kIndex0 = 0;
    static constexpr int kIndex1 = 1;
    static constexpr int kIndex2 = 2;
    static constexpr int kIndex3 = 3;
    static constexpr int kIndex4 = 4;
    static constexpr int kIndex5 = 5;
    static constexpr int kIndex6 = 6;
    static constexpr int kIndex7 = 7;
    static constexpr int kIndex8 = 8;
    static constexpr int kIndex9 = 9;
    static constexpr int kIndex10 = 10;
    static constexpr int kIndex11 = 11;
    static constexpr int kIndex12 = 12;
    static constexpr int kIndex13 = 13;
    static constexpr int kIndex14 = 14;

public:
    static RmPlaybackEvaluator& getInstance() {
        static RmPlaybackEvaluator* inst = new RmPlaybackEvaluator;
        RM_LEAKY_SINGLETON_DEFINE(inst);
        return *inst;
    }

    std::atomic<int64_t> m_temp_time[kTempTimeSize] { };
};


class RmVideoRendererEvaluator {
public:
    RmVideoRendererEvaluator() {
        m_timer_queue = OperationQueue::createShared(1);
    }

    static RmVideoRendererEvaluator* getInstance() {
        static RmVideoRendererEvaluator* inst = new RmVideoRendererEvaluator();
        return inst;
    }

    void record(int64_t base_duration, int64_t clock_diff_us, int speed) {
        m_base_duration = base_duration;
        if (m_speed != speed) {
            reset();
            m_speed = speed;
        }

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_last_record_time == 0) {
                _reset();

                m_last_record_time = now_time_us();
                m_last_eval_time = now_time_us();
                m_timer_queue->addOperation([this] {
                    _evaluate();
                }, 1000);
            }

            m_clock_diffs.push_back(clock_diff_us);

            long long now_us = now_time_us();
            if (m_last_record_time > 0) {
                long long duration_us = now_us - m_last_record_time;

                if (duration_us < 100) {
                    RM_LOGERROR("[VRendererEvaluator] Ignore invaild duration %lld us\n", duration_us);
                    duration_us = base_display_duration();
                }
                m_display_durations.push_back(duration_us);
            }
            m_last_record_time = now_us;
        }
    }

    void reset() {
        std::lock_guard<std::mutex> lock(m_mutex);
        _reset();
    }

private:
    void _reset() {
        m_clock_diffs.clear();
        m_display_durations.clear();
    }

    void _evaluate() {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (m_clock_diffs.size() > 1) {
            size_t sample_count = m_clock_diffs.size();

            // ClockDiff
            int64_t clock_diff_abs_sum = 0;
            int64_t clock_diff_min = m_clock_diffs[0];
            int64_t clock_diff_max = m_clock_diffs[0];
            for (int64_t val : m_clock_diffs) {
                clock_diff_abs_sum += std::abs(val);
                clock_diff_min = (std::min)(clock_diff_min, val);
                clock_diff_max = (std::max)(clock_diff_max, val);
            }
            int64_t avg_clock_diff = clock_diff_abs_sum / sample_count;

            // Duration
            int64_t display_duration_sum = 0;
            int64_t display_duration_min = 0;
            int64_t display_duration_max = 0;
            int64_t avg_duration = 0;

            if (!m_display_durations.empty()) {
                display_duration_min = m_display_durations[0];
                display_duration_max = m_display_durations[0];
                for (int64_t val : m_display_durations) {
                    display_duration_sum += val;
                    display_duration_min = (std::min)(display_duration_min, val);
                    display_duration_max = (std::max)(display_duration_max, val);
                }
                avg_duration = display_duration_sum / m_display_durations.size();
            }

            int64_t base_duration = base_display_duration();

            // Report
            RM_LOGINFO("\n");
            RM_LOGINFO("[VRendererEvaluator] === Evaluation Report  (Samples = %zu, Speed = %.2fx, cost = %lld ms) ===\n",
                sample_count, m_speed / float(RM_SPEED_UNIT), us2ms(now_time_us() - m_last_eval_time));

            // ClockDiff
            RM_LOGINFO("[VRendererEvaluator] ClockDiff(%d): Avg = %lld ms, Min = %lld ms, Max = %lld ms\n",
                m_clock_diffs.size(), us2ms(avg_clock_diff), us2ms(clock_diff_min), us2ms(clock_diff_max));

            std::string clock_diffs_str;
            std::string error_clock_diffs_str;
            int error_clock_diffs_count = 0;

            // ErrorClockDiffs
            // 30ms is the lower limit for human perception of audio-visual synchronization.
            int64_t min_clock_diff = 30 * 1000;
            int64_t clock_diff_error_threshold = min_clock_diff;
            clock_diff_error_threshold = apply_speed(clock_diff_error_threshold);
            clock_diff_error_threshold = std::max<int64_t>(min_clock_diff, clock_diff_error_threshold);

            for (size_t i = 0; i < m_clock_diffs.size(); ++i) {
                int64_t c = m_clock_diffs[i];
                clock_diffs_str += std::to_string(us2ms(c)) + (i + 1 < m_clock_diffs.size() ? ", " : "");

                if (std::abs(c) > clock_diff_error_threshold) { // 30 ms
                    error_clock_diffs_count++;
                    if (!error_clock_diffs_str.empty()) {
                        error_clock_diffs_str += ",";
                    }
                    error_clock_diffs_str += std::to_string(us2ms(c));
                }
            }
            //RM_LOGINFO("[VRendererEvaluator] ClockDiffs: [%s]\n", clock_diffs_str.c_str());
            RM_LOGINFO("[VRendererEvaluator] ErrorClockDiffs(%d/%d): [%s]\n", error_clock_diffs_count,
                m_clock_diffs.size(), error_clock_diffs_str.c_str());

            // Duration
            RM_LOGINFO("[VRendererEvaluator] Duration(%d): Avg = %lld ms, Min = %lld ms, Max = %lld ms, Base = %lld ms\n",
                m_display_durations.size(), us2ms(avg_duration), us2ms(display_duration_min), us2ms(display_duration_max), us2ms(base_duration));

            std::string durations_str;
            std::string error_durations_str;
            int error_duration_count = 0;

            // ErrorDurations
            int64_t duration_error_threshold = apply_speed(20 * 1000);

            for (size_t i = 0; i < m_display_durations.size(); ++i) {
                int64_t d = m_display_durations[i];
                durations_str += std::to_string(us2ms(d)) + (i + 1 < m_display_durations.size() ? ", " : "");

                if (std::abs(base_duration - d) > std::min<int64_t>(int64_t(base_duration * 0.5), duration_error_threshold)) { // [base_duration * 0.5, 20ms]
                    error_duration_count++;
                    if (!error_durations_str.empty()) {
                        error_durations_str += ",";
                    }
                    error_durations_str += std::to_string(us2ms(d));
                }
            }
            //RM_LOGINFO("[VRendererEvaluator] Durations: [%s]\n", durations_str.c_str());
            RM_LOGINFO("[VRendererEvaluator] ErrorDurations(%d/%d): [%s]\n", error_duration_count,
                m_display_durations.size(), error_durations_str.c_str());
        }

        _reset();
        m_last_eval_time = now_time_us();

        if (now_time_us() - m_last_record_time < 500 * 1000 || m_last_record_time == 0) {
            m_timer_queue->addOperation([this] {
                _evaluate();
            }, 1000);
        } else {
            m_last_record_time = 0;
        }
    }

    int64_t base_display_duration() {
        return apply_speed(m_base_duration);
    }

    int64_t apply_speed(int64_t time) {
        return int64_t(time * RM_SPEED_UNIT / float(m_speed));
    }

private:
    std::shared_ptr<OperationQueue> m_timer_queue;
    std::mutex m_mutex;

    int m_speed = 0;
    int64_t m_base_duration = 0;
    std::vector<int64_t> m_clock_diffs;
    std::vector<int64_t> m_display_durations;

    int64_t m_last_record_time = 0;
    int64_t m_last_eval_time = 0;
};

#ifdef RM_ENABLE_VIDEO_RENDERER_EVAL
#define RmEvaluateVideoRenderer(base_duration, clock_diff, speed) \
RmVideoRendererEvaluator::getInstance()->record(base_duration, clock_diff, speed);
#else
#define RmEvaluateVideoRenderer(base_duration, clock_diff, speed) do{}while(0)
#endif

NAMESPACE_RIME_END