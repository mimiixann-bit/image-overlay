#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace video {
    struct Frame {
        int width = 0;
        int height = 0;
        int64_t timestampUs = 0;
        std::vector<uint8_t> rgba;
    };

    class Player {
    public:
        Player();
        ~Player();
        Player(Player const&) = delete;
        Player& operator=(Player const&) = delete;

        static bool validate(std::string const& path, std::string& error);
        bool start(std::string const& path, int maxSide, Frame& firstFrame, std::string& error);
        bool takeFrame(Frame& frame);
        void stop();

        void setPaused(bool paused);
        bool isPaused() const { return m_paused.load(); }
        void togglePaused();
        void setMuted(bool muted) { m_muted = muted; }
        bool isMuted() const { return m_muted.load(); }
        void toggleMuted();
        void setTrim(int64_t startUs, int64_t endUs);
        int64_t durationUs() const { return m_durationUs; }
        int64_t positionUs() const;

    private:
        class Decoder;
        std::unique_ptr<Decoder> m_decoder;
        std::string m_path;
        int m_maxSide = 1600;
        int64_t m_firstTimestampUs = 0;
        int64_t m_durationUs = 0;
        int64_t m_frameDurationUs = 33333;
        std::atomic<bool> m_stopping{false};
        std::atomic<bool> m_paused{false};
        std::atomic<bool> m_muted{false};
        int64_t m_trimStartUs = 0;
        int64_t m_trimEndUs = 0;
        std::atomic<int64_t> m_positionUs{0};
        std::mutex m_mutex;
        std::condition_variable m_cv;
        std::chrono::steady_clock::time_point m_startedAt{};
        std::chrono::steady_clock::time_point m_pausedAt{};
        Frame m_pending;
        bool m_hasPending = false;
        std::thread m_thread;

        void run();
        bool publish(Frame&& frame, int64_t loopOffsetUs, int64_t relativeUs,
                     std::chrono::steady_clock::time_point startedAt);
    };
}
