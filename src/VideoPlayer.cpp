#include "VideoPlayer.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

namespace video {

class Player::Decoder {
public:
    ~Decoder() { close(); }

    bool open(std::string const& path, int maxSide, std::string& error) {
        close();
        m_path = path;
        m_maxSide = std::clamp(maxSide, 256, 4096);
        if (avformat_open_input(&m_format, path.c_str(), nullptr, nullptr) < 0 ||
            avformat_find_stream_info(m_format, nullptr) < 0) {
            error = "Could not read the video.";
            close();
            return false;
        }

        const AVCodec* codec = nullptr;
        m_streamIndex = av_find_best_stream(m_format, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (m_streamIndex < 0 || !codec) {
            error = "This video has no supported video stream.";
            close();
            return false;
        }
        m_stream = m_format->streams[m_streamIndex];
        m_codec = avcodec_alloc_context3(codec);
        if (!m_codec || avcodec_parameters_to_context(m_codec, m_stream->codecpar) < 0) {
            error = "This video could not be decoded.";
            close();
            return false;
        }
        m_codec->pkt_timebase = m_stream->time_base;
        m_codec->thread_count = std::clamp((int)std::thread::hardware_concurrency(), 1, 4);
        m_codec->max_pixels = 4096LL * 4096LL;
        if (avcodec_open2(m_codec, codec, nullptr) < 0) {
            error = "This video could not be decoded.";
            close();
            return false;
        }
        m_packet = av_packet_alloc();
        m_frame = av_frame_alloc();
        if (!m_packet || !m_frame) {
            error = "Could not allocate video decoder memory.";
            close();
            return false;
        }

        m_durationUs = 0;
        if (m_stream->duration != AV_NOPTS_VALUE && m_stream->duration > 0) {
            m_durationUs = av_rescale_q(m_stream->duration, m_stream->time_base, AVRational{1, 1000000});
        }
        AVRational rate = m_stream->avg_frame_rate;
        if (rate.num <= 0 || rate.den <= 0) rate = m_stream->r_frame_rate;
        double fps = rate.num > 0 && rate.den > 0 ? av_q2d(rate) : 0.0;
        m_frameDurationUs = fps > 0.0 ? std::clamp<int64_t>((int64_t)std::llround(1000000.0 / fps), 1000, 1000000) : 33333;
        m_nextTimestampUs = 0;
        m_sentFlush = false;
        m_failed = false;
        return true;
    }

    bool next(Frame& out) {
        for (;;) {
            int result = avcodec_receive_frame(m_codec, m_frame);
            if (result == 0) {
                if (!convert(out)) {
                    m_failed = true;
                    av_frame_unref(m_frame);
                    return false;
                }
                int64_t timestamp = m_frame->best_effort_timestamp;
                out.timestampUs = timestamp == AV_NOPTS_VALUE
                    ? m_nextTimestampUs
                    : av_rescale_q(timestamp, m_stream->time_base, AVRational{1, 1000000});
                m_nextTimestampUs = out.timestampUs + m_frameDurationUs;
                av_frame_unref(m_frame);
                return true;
            }
            if (result == AVERROR_EOF) return false;
            if (result != AVERROR(EAGAIN)) {
                m_failed = true;
                return false;
            }
            if (m_sentFlush) return false;

            result = av_read_frame(m_format, m_packet);
            if (result < 0) {
                if (result != AVERROR_EOF) {
                    m_failed = true;
                    return false;
                }
                m_sentFlush = true;
                if (avcodec_send_packet(m_codec, nullptr) < 0) {
                    m_failed = true;
                    return false;
                }
                continue;
            }
            if (m_packet->stream_index == m_streamIndex) {
                result = avcodec_send_packet(m_codec, m_packet);
                av_packet_unref(m_packet);
                if (result < 0 && result != AVERROR(EAGAIN)) {
                    m_failed = true;
                    return false;
                }
            } else {
                av_packet_unref(m_packet);
            }
        }
    }

    int64_t durationUs() const { return m_durationUs; }
    int64_t frameDurationUs() const { return m_frameDurationUs; }
    bool failed() const { return m_failed; }

    bool seek(int64_t timestampUs) {
        if (!m_format || m_streamIndex < 0) return false;
        int64_t target = av_rescale_q(timestampUs, AVRational{1, 1000000}, m_stream->time_base);
        if (av_seek_frame(m_format, m_streamIndex, target, AVSEEK_FLAG_BACKWARD) < 0) return false;
        avcodec_flush_buffers(m_codec);
        m_sentFlush = false;
        m_failed = false;
        m_nextTimestampUs = timestampUs;
        return true;
    }

private:
    AVFormatContext* m_format = nullptr;
    AVCodecContext* m_codec = nullptr;
    AVPacket* m_packet = nullptr;
    AVFrame* m_frame = nullptr;
    SwsContext* m_sws = nullptr;
    AVStream* m_stream = nullptr;
    int m_streamIndex = -1;
    int m_maxSide = 1600;
    int64_t m_durationUs = 0;
    int64_t m_frameDurationUs = 33333;
    int64_t m_nextTimestampUs = 0;
    bool m_sentFlush = false;
    bool m_failed = false;
    std::string m_path;

    bool convert(Frame& out) {
        int width = m_frame->width;
        int height = m_frame->height;
        if (width <= 0 || height <= 0) return false;
        float scale = std::min(1.f, (float)m_maxSide / std::max(width, height));
        int outWidth = std::max(1, (int)std::lround(width * scale));
        int outHeight = std::max(1, (int)std::lround(height * scale));
        m_sws = sws_getCachedContext(m_sws, width, height, (AVPixelFormat)m_frame->format,
            outWidth, outHeight, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!m_sws) return false;
        out.width = outWidth;
        out.height = outHeight;
        out.rgba.resize((size_t)outWidth * outHeight * 4);
        uint8_t* dst[] = {out.rgba.data(), nullptr, nullptr, nullptr};
        int dstStride[] = {outWidth * 4, 0, 0, 0};
        return sws_scale(m_sws, m_frame->data, m_frame->linesize, 0, height, dst, dstStride) == outHeight;
    }

    void close() {
        sws_freeContext(m_sws);
        m_sws = nullptr;
        av_frame_free(&m_frame);
        av_packet_free(&m_packet);
        avcodec_free_context(&m_codec);
        avformat_close_input(&m_format);
        m_stream = nullptr;
        m_streamIndex = -1;
    }
};

Player::Player() = default;

Player::~Player() {
    stop();
}

bool Player::validate(std::string const& path, std::string& error) {
    Decoder decoder;
    if (!decoder.open(path, 256, error)) return false;
    Frame frame;
    if (!decoder.next(frame)) {
        error = decoder.failed() ? "This video could not be decoded." : "The selected file contains no decodable video frames.";
        return false;
    }
    if (decoder.durationUs() >= 1000) return true;
    int64_t firstTimestamp = frame.timestampUs;
    for (;;) {
        if (decoder.durationUs() > 0 || frame.timestampUs - firstTimestamp + decoder.frameDurationUs() >= 1000) return true;
        if (!decoder.next(frame)) break;
    }
    error = decoder.failed() ? "This video could not be decoded." : "Video must be at least one second long.";
    return false;
}

bool Player::start(std::string const& path, int maxSide, Frame& firstFrame, std::string& error) {
    stop();
    m_path = path;
    m_maxSide = std::clamp(maxSide, 256, 4096);
    m_decoder = std::make_unique<Decoder>();
    if (!m_decoder->open(m_path, m_maxSide, error) || !m_decoder->next(firstFrame)) {
        if (error.empty()) error = "This video could not be decoded.";
        m_decoder.reset();
        return false;
    }
    m_firstTimestampUs = firstFrame.timestampUs;
    m_durationUs = m_decoder->durationUs();
    if (m_durationUs <= 0) m_durationUs = firstFrame.timestampUs + m_decoder->frameDurationUs();
    m_trimStartUs = 0;
    m_trimEndUs = m_durationUs;
    m_frameDurationUs = m_decoder->frameDurationUs();
    m_stopping = false;
    m_paused = false;
    {
        std::lock_guard lock(m_mutex);
        m_startedAt = std::chrono::steady_clock::now();
    }
    m_thread = std::thread([this] { run(); });
    return true;
}

bool Player::takeFrame(Frame& frame) {
    std::lock_guard lock(m_mutex);
    if (!m_hasPending) return false;
    frame = std::move(m_pending);
    m_hasPending = false;
    return true;
}

void Player::stop() {
    m_stopping = true;
    m_cv.notify_all();
    if (m_thread.joinable()) m_thread.join();
    m_decoder.reset();
    std::lock_guard lock(m_mutex);
    m_hasPending = false;
}

bool Player::publish(Frame&& frame, int64_t loopOffsetUs, int64_t relativeUs,
                     std::chrono::steady_clock::time_point startedAt) {
    std::unique_lock lock(m_mutex);
    for (;;) {
        if (m_stopping.load()) return false;
        if (m_paused.load()) {
            m_cv.wait(lock, [this] { return m_stopping.load() || !m_paused.load(); });
            continue;
        }
        auto due = m_startedAt + std::chrono::microseconds(loopOffsetUs + relativeUs);
        if (m_cv.wait_until(lock, due, [this] { return m_stopping.load() || m_paused.load(); })) {
            if (m_stopping.load()) return false;
            if (m_paused.load()) continue;
        } else {
            m_pending = std::move(frame);
            m_hasPending = true;
            m_positionUs.store(loopOffsetUs + relativeUs);
            break;
        }
    }
    return true;
}

void Player::run() {
    int64_t loopOffsetUs = 0;
    int64_t firstTimestampUs = m_firstTimestampUs;
    int64_t lastRelativeUs = 0;

    while (!m_stopping) {
        Frame frame;
        if (m_decoder->next(frame)) {
            int64_t relativeUs = std::max<int64_t>(0, frame.timestampUs - firstTimestampUs);
            relativeUs = std::max(relativeUs, lastRelativeUs);
            int64_t absoluteUs = loopOffsetUs + relativeUs;
            if (relativeUs < m_trimStartUs) continue;
            if (m_trimEndUs > m_trimStartUs && relativeUs >= m_trimEndUs) {
                loopOffsetUs += std::max(m_trimEndUs - m_trimStartUs, m_frameDurationUs);
                if (!m_decoder->seek(m_trimStartUs + m_firstTimestampUs)) break;
                Frame firstFrame;
                if (!m_decoder->next(firstFrame)) break;
                firstTimestampUs = firstFrame.timestampUs;
                lastRelativeUs = 0;
                if (!publish(std::move(firstFrame), loopOffsetUs, 0, std::chrono::steady_clock::now())) break;
                continue;
            }
            m_positionUs.store(absoluteUs);
            if (!publish(std::move(frame), loopOffsetUs, relativeUs, std::chrono::steady_clock::now())) break;
            lastRelativeUs = relativeUs;
            continue;
        }

        if (m_decoder->failed()) {
            geode::log::error("Video decode failed for '{}'; stopping playback", m_path);
            break;
        }
        int64_t loopDurationUs = m_durationUs > 0
            ? m_durationUs
            : lastRelativeUs + m_frameDurationUs;
        loopOffsetUs += std::max(loopDurationUs, lastRelativeUs + m_frameDurationUs);
        std::string error;
        if (!m_decoder->open(m_path, m_maxSide, error)) {
            geode::log::error("Could not restart video '{}': {}", m_path, error);
            break;
        }
        if (m_trimStartUs > 0 && !m_decoder->seek(m_trimStartUs + m_firstTimestampUs)) {
            geode::log::error("Could not seek video '{}' to trim start", m_path);
            break;
        }
        Frame firstFrame;
        if (!m_decoder->next(firstFrame)) {
            geode::log::error("Could not decode the first frame of '{}'", m_path);
            break;
        }
        firstTimestampUs = firstFrame.timestampUs;
        lastRelativeUs = 0;
        if (!publish(std::move(firstFrame), loopOffsetUs, 0, std::chrono::steady_clock::now())) break;
    }
}

void Player::setPaused(bool paused) {
    if (paused == m_paused.load()) return;
    std::lock_guard lock(m_mutex);
    if (paused) {
        m_pausedAt = std::chrono::steady_clock::now();
        m_paused = true;
    } else {
        if (m_paused.load()) m_startedAt += std::chrono::steady_clock::now() - m_pausedAt;
        m_paused = false;
    }
    m_cv.notify_all();
}

void Player::togglePaused() { setPaused(!m_paused.load()); }
void Player::toggleMuted() { m_muted = !m_muted.load(); }

void Player::setTrim(int64_t startUs, int64_t endUs) {
    int64_t duration = std::max<int64_t>(m_durationUs, 1);
    m_trimStartUs = std::clamp(startUs, int64_t{0}, duration);
    m_trimEndUs = std::clamp(endUs, m_trimStartUs, duration);
    if (m_trimEndUs <= m_trimStartUs) m_trimEndUs = duration;
}

int64_t Player::positionUs() const { return m_positionUs.load(); }

}
