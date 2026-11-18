// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/audio.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

#include "apollo/aligner/align_job.hpp"

namespace apollo::aligner {

namespace {

// FFmpeg hands out C objects with matching free functions. A unique_ptr with a deleter that calls the right one
// frees each of them on every path out of a function, exceptions included.
struct FormatClose {
    void operator()(AVFormatContext* p) const { avformat_close_input(&p); }
};
struct CodecFree {
    void operator()(AVCodecContext* p) const { avcodec_free_context(&p); }
};
struct SwrFree {
    void operator()(SwrContext* p) const { swr_free(&p); }
};
struct PacketFree {
    void operator()(AVPacket* p) const { av_packet_free(&p); }
};
struct FrameFree {
    void operator()(AVFrame* p) const { av_frame_free(&p); }
};
using Format = std::unique_ptr<AVFormatContext, FormatClose>;
using Codec = std::unique_ptr<AVCodecContext, CodecFree>;
using Swr = std::unique_ptr<SwrContext, SwrFree>;
using Packet = std::unique_ptr<AVPacket, PacketFree>;
using Frame = std::unique_ptr<AVFrame, FrameFree>;

std::string errorText(int code) {
    char text[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, text, sizeof text);
    return text;
}

void check(int code, const char* what) {
    if (code < 0) throw AlignFailed(std::string(what) + ": " + errorText(code));
}

/// Runs `in` (nullptr flushes) through the converter and appends the result to one vector per channel.
class Collector {
public:
    Collector(SwrContext* swr, int channels) : swr_(swr), out_(static_cast<std::size_t>(channels)) {}

    void convert(const std::uint8_t* const* in, int count) {
        const int room = swr_get_out_samples(swr_, count);
        if (room <= 0) return;
        std::vector<std::uint8_t*> planes;
        for (auto& channel : out_) {
            channel.resize(channel.size() + static_cast<std::size_t>(room));
            planes.push_back(reinterpret_cast<std::uint8_t*>(channel.data() + channel.size() - room));
        }
        const int made = swr_convert(swr_, planes.data(), room, in, count);
        check(made, "resampling failed");
        for (auto& channel : out_) channel.resize(channel.size() - static_cast<std::size_t>(room - made));
    }

    void flush() {
        std::size_t before = 0;
        do {
            before = out_.front().size();
            convert(nullptr, 0);
        } while (out_.front().size() > before);
    }

    std::vector<std::vector<float>>& channels() { return out_; }

private:
    SwrContext* swr_;
    std::vector<std::vector<float>> out_;
};

/// `sharp` picks a shorter filter with a 99% cutoff for the 16 kHz step: on music it lands within 0.2% (RMS) of
/// the windowed-sinc resampler the acoustic models were used with. Decoding keeps FFmpeg's defaults.
Swr converter(const AVChannelLayout& inLayout, AVSampleFormat inFormat, int inRate, int channels,
              AVSampleFormat outFormat, int outRate, bool sharp) {
    AVChannelLayout outLayout;
    av_channel_layout_default(&outLayout, channels);
    SwrContext* raw = nullptr;
    check(swr_alloc_set_opts2(&raw, &outLayout, outFormat, outRate, &inLayout, inFormat, inRate, 0, nullptr),
          "cannot set up resampling");
    Swr swr(raw);
    if (sharp) {
        av_opt_set_int(swr.get(), "filter_size", 16, 0);
        av_opt_set_double(swr.get(), "cutoff", 0.99, 0);
        av_opt_set_int(swr.get(), "filter_type", SWR_FILTER_TYPE_BLACKMAN_NUTTALL, 0);
    }
    check(swr_init(swr.get()), "cannot set up resampling");
    return swr;
}

}  // namespace

PlanarAudio decodeAudio(const std::filesystem::path& file, int rate, int channels) {
    AVFormatContext* rawFormat = nullptr;
    check(avformat_open_input(&rawFormat, file.c_str(), nullptr, nullptr), "cannot open audio");
    const Format format(rawFormat);
    check(avformat_find_stream_info(format.get(), nullptr), "cannot read audio");

    const AVCodec* decoder = nullptr;
    const int stream = av_find_best_stream(format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    check(stream, "no audio stream");
    const Codec codec(avcodec_alloc_context3(decoder));
    if (!codec) throw AlignFailed("out of memory");
    check(avcodec_parameters_to_context(codec.get(), format->streams[stream]->codecpar), "cannot read audio");
    check(avcodec_open2(codec.get(), decoder, nullptr), "cannot open decoder");
    if (codec->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) {
        const int count = codec->ch_layout.nb_channels;
        av_channel_layout_uninit(&codec->ch_layout);
        av_channel_layout_default(&codec->ch_layout, count);
    }

    const Swr swr = converter(codec->ch_layout, codec->sample_fmt, codec->sample_rate, channels, AV_SAMPLE_FMT_FLTP,
                              rate, false);
    Collector out(swr.get(), channels);
    const Packet packet(av_packet_alloc());
    const Frame frame(av_frame_alloc());
    if (!packet || !frame) throw AlignFailed("out of memory");

    const auto drain = [&] {
        while (true) {
            const int got = avcodec_receive_frame(codec.get(), frame.get());
            if (got == AVERROR(EAGAIN) || got == AVERROR_EOF) return;
            check(got, "cannot decode audio");
            out.convert(frame->extended_data, frame->nb_samples);
            av_frame_unref(frame.get());
        }
    };
    while (av_read_frame(format.get(), packet.get()) >= 0) {
        if (packet->stream_index == stream) {
            const int sent = avcodec_send_packet(codec.get(), packet.get());
            // A damaged packet is skipped, as the ffmpeg command does; anything else is fatal.
            if (sent != AVERROR_INVALIDDATA) check(sent, "cannot decode audio");
            drain();
        }
        av_packet_unref(packet.get());
    }
    check(avcodec_send_packet(codec.get(), nullptr), "cannot decode audio");
    drain();
    out.flush();

    PlanarAudio audio{rate, channels, out.channels().front().size(), {}};
    if (audio.frames == 0) throw AlignFailed("audio decoded to zero samples");
    audio.samples.reserve(audio.frames * static_cast<std::size_t>(channels));
    for (auto& channel : out.channels()) {
        channel.resize(audio.frames);
        audio.samples.insert(audio.samples.end(), channel.begin(), channel.end());
    }
    return audio;
}

std::vector<float> resample(std::span<const float> samples, int from, int to) {
    const std::size_t wanted =
        (samples.size() * static_cast<std::size_t>(to) + static_cast<std::size_t>(from) - 1) / static_cast<std::size_t>(from);
    if (samples.empty()) return {};
    AVChannelLayout mono;
    av_channel_layout_default(&mono, 1);
    const Swr swr = converter(mono, AV_SAMPLE_FMT_FLT, from, 1, AV_SAMPLE_FMT_FLT, to, true);
    Collector out(swr.get(), 1);
    constexpr std::size_t BLOCK = 1 << 16;
    for (std::size_t at = 0; at < samples.size(); at += BLOCK) {
        const auto block = samples.subspan(at, std::min(BLOCK, samples.size() - at));
        const auto* in = reinterpret_cast<const std::uint8_t*>(block.data());
        out.convert(&in, static_cast<int>(block.size()));
    }
    out.flush();
    std::vector<float> result = std::move(out.channels().front());
    result.resize(wanted, 0.0f);
    return result;
}

}  // namespace apollo::aligner
