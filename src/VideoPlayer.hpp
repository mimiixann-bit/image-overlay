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

    private:
        class Decoder;
        std::unique_ptr<Decoder> m_decoder;
        std::string m_path;
        int m_maxSide = 1600;
        int64_t m_firstTimestampUs = 0;
        int64_t m_durationUs = 0;
        int64_t m_frameDurationUs = 33333;
        std::atomic<bool> m_stopping{false};
        std::mutex m_mutex;
        std::condition_variable m_cv;
        Frame m_pending;
        bool m_hasPending = false;
        std::thread m_thread;

        void run();
        bool publish(Frame&& frame, int64_t loopOffsetUs, int64_t relativeUs,
                     std::chrono::steady_clock::time_point startedAt);
    };
}
