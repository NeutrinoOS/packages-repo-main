#include "engine.hpp"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libavutil/mem.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

#include "../crt/syscall.hpp"

namespace graphical_browser::engine {
namespace {

constexpr int64_t kMaxImagePixels = 8 * 1024 * 1024;
constexpr int32_t kMaxImageDimension = 4096;
constexpr uint32_t kDefaultFrameDurationMs = 100;
constexpr uint32_t kMaximumFrameDurationMs = 60 * 1000;

enum class ImageFormat : uint8_t { Unknown, Png, Jpeg, Gif, Webp, AnimatedWebp };

ImageFormat image_format(const uint8_t* bytes, size_t length) {
    static constexpr uint8_t png_signature[] = {
        0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a,
    };
    if (length >= sizeof(png_signature) &&
        memcmp(bytes, png_signature, sizeof(png_signature)) == 0)
        return ImageFormat::Png;
    if (length >= 3 && bytes[0] == 0xff && bytes[1] == 0xd8 && bytes[2] == 0xff)
        return ImageFormat::Jpeg;
    if (length >= 6 &&
        (memcmp(bytes, "GIF87a", 6) == 0 || memcmp(bytes, "GIF89a", 6) == 0))
        return ImageFormat::Gif;
    if (length >= 21 && memcmp(bytes, "RIFF", 4) == 0 &&
        memcmp(bytes + 8, "WEBP", 4) == 0) {
        // Animated WebP requires the extended header and its animation flag.
        if (memcmp(bytes + 12, "VP8X", 4) == 0 && (bytes[20] & 0x02) != 0)
            return ImageFormat::AnimatedWebp;
        return ImageFormat::Webp;
    }
    return ImageFormat::Unknown;
}

AVCodecID image_codec(ImageFormat format) {
    switch (format) {
        case ImageFormat::Png: return AV_CODEC_ID_PNG;
        case ImageFormat::Jpeg: return AV_CODEC_ID_MJPEG;
        case ImageFormat::Webp: return AV_CODEC_ID_WEBP;
        default: return AV_CODEC_ID_NONE;
    }
}

bool valid_dimensions(int width, int height) {
    return width > 0 && height > 0 && width <= kMaxImageDimension &&
           height <= kMaxImageDimension &&
           static_cast<int64_t>(width) * height <= kMaxImagePixels;
}

bool reserve_frames(Image& image, uint32_t width, uint32_t height,
                    uint32_t required_frames) {
    if (!valid_dimensions(static_cast<int>(width), static_cast<int>(height)) ||
        required_frames == 0 || required_frames > kMaxAnimationFrames)
        return false;
    if (image.frame_count != 0 && (image.width != width || image.height != height))
        return false;

    const size_t frame_bytes = static_cast<size_t>(width) * height * sizeof(uint32_t);
    if (required_frames > kMaxDecodedImageBytes / frame_bytes) return false;
    const size_t required_bytes = frame_bytes * required_frames;
    if (required_bytes <= image.allocation) return true;

    uint32_t capacity = image.allocation == 0
        ? 1 : static_cast<uint32_t>(image.allocation / frame_bytes);
    while (capacity < required_frames && capacity < kMaxAnimationFrames) {
        capacity = capacity > kMaxAnimationFrames / 2
            ? static_cast<uint32_t>(kMaxAnimationFrames) : capacity * 2;
    }
    if (capacity > kMaxDecodedImageBytes / frame_bytes)
        capacity = static_cast<uint32_t>(kMaxDecodedImageBytes / frame_bytes);
    if (capacity < required_frames) return false;

    const size_t allocation = frame_bytes * capacity;
    auto* pixels = static_cast<uint32_t*>(map_anonymous(allocation, MAP_WRITE));
    if (pixels == nullptr) return false;
    if (image.pixels != nullptr && image.allocation != 0) {
        memcpy(pixels, image.pixels, frame_bytes * image.frame_count);
        unmap(image.pixels, image.allocation);
    }
    image.pixels = pixels;
    image.allocation = allocation;
    image.width = width;
    image.height = height;
    return true;
}

bool append_frame(Image& image, const AVFrame& frame, uint32_t duration_ms) {
    if (!valid_dimensions(frame.width, frame.height) ||
        image.frame_count >= kMaxAnimationFrames ||
        !reserve_frames(image, static_cast<uint32_t>(frame.width),
                        static_cast<uint32_t>(frame.height), image.frame_count + 1))
        return false;

    const size_t frame_pixels = static_cast<size_t>(image.width) * image.height;
    auto* destination_pixels = image.pixels + frame_pixels * image.frame_count;
    SwsContext* converter = sws_getContext(
        frame.width, frame.height, static_cast<AVPixelFormat>(frame.format),
        frame.width, frame.height, AV_PIX_FMT_BGRA, SWS_POINT,
        nullptr, nullptr, nullptr);
    if (converter == nullptr) return false;
    uint8_t* destination[] = {
        reinterpret_cast<uint8_t*>(destination_pixels), nullptr, nullptr, nullptr,
    };
    int destination_stride[] = {
        frame.width * static_cast<int>(sizeof(uint32_t)), 0, 0, 0,
    };
    const bool converted = sws_scale(converter, frame.data, frame.linesize, 0,
                                     frame.height, destination,
                                     destination_stride) == frame.height;
    sws_freeContext(converter);
    if (!converted) return false;

    duration_ms = duration_ms == 0 ? kDefaultFrameDurationMs : duration_ms;
    if (duration_ms > kMaximumFrameDurationMs) duration_ms = kMaximumFrameDurationMs;
    image.frame_duration_ms[image.frame_count++] = duration_ms;
    image.total_duration_ms += duration_ms;
    return true;
}

bool finish_image(Image& image) {
    if (image.frame_count == 0 || image.pixels == nullptr) return false;
    const size_t used = static_cast<size_t>(image.width) * image.height *
                        sizeof(uint32_t) * image.frame_count;
    if (used != image.allocation) {
        auto* exact = static_cast<uint32_t*>(map_anonymous(used, MAP_WRITE));
        if (exact == nullptr) return false;
        memcpy(exact, image.pixels, used);
        unmap(image.pixels, image.allocation);
        image.pixels = exact;
        image.allocation = used;
    }
    if (image.frame_count == 1) {
        image.frame_duration_ms[0] = 0;
        image.total_duration_ms = 0;
    }
    return true;
}

bool decode_still(const uint8_t* bytes, size_t length, AVCodecID codec_id,
                  Image& image) {
    const AVCodec* codec = avcodec_find_decoder(codec_id);
    if (codec == nullptr) return false;
    AVCodecContext* context = avcodec_alloc_context3(codec);
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    if (context == nullptr || packet == nullptr || frame == nullptr) {
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&context);
        return false;
    }

    context->thread_count = 1;
    context->max_pixels = kMaxImagePixels;
    bool decoded = false;
    if (avcodec_open2(context, codec, nullptr) >= 0 &&
        av_new_packet(packet, static_cast<int>(length)) >= 0) {
        memcpy(packet->data, bytes, length);
        decoded = avcodec_send_packet(context, packet) >= 0 &&
                  avcodec_receive_frame(context, frame) >= 0 &&
                  append_frame(image, *frame, 0);
    }
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&context);
    return decoded && finish_image(image);
}

struct MemoryInput {
    const uint8_t* bytes = nullptr;
    size_t length = 0;
    size_t offset = 0;
};

int read_memory(void* opaque, uint8_t* output, int capacity) {
    auto& input = *static_cast<MemoryInput*>(opaque);
    if (input.offset >= input.length) return AVERROR_EOF;
    size_t count = input.length - input.offset;
    if (count > static_cast<size_t>(capacity)) count = static_cast<size_t>(capacity);
    memcpy(output, input.bytes + input.offset, count);
    input.offset += count;
    return static_cast<int>(count);
}

int64_t seek_memory(void* opaque, int64_t offset, int whence) {
    auto& input = *static_cast<MemoryInput*>(opaque);
    whence &= ~AVSEEK_FORCE;
    if (whence == AVSEEK_SIZE) return static_cast<int64_t>(input.length);
    int64_t base = 0;
    if (whence == SEEK_SET) base = 0;
    else if (whence == SEEK_CUR) base = static_cast<int64_t>(input.offset);
    else if (whence == SEEK_END) base = static_cast<int64_t>(input.length);
    else return AVERROR(EINVAL);
    if (offset < -base || offset > static_cast<int64_t>(input.length) - base)
        return AVERROR(EINVAL);
    input.offset = static_cast<size_t>(base + offset);
    return static_cast<int64_t>(input.offset);
}

bool decode_animation(const uint8_t* bytes, size_t length, const char* format_name,
                      Image& image) {
    MemoryInput input{bytes, length, 0};
    uint8_t* io_buffer = static_cast<uint8_t*>(av_malloc(4096));
    AVIOContext* io = io_buffer == nullptr ? nullptr :
        avio_alloc_context(io_buffer, 4096, 0, &input, read_memory, nullptr, seek_memory);
    AVFormatContext* format = avformat_alloc_context();
    if (io == nullptr || format == nullptr) {
        if (io != nullptr) avio_context_free(&io);
        else av_free(io_buffer);
        avformat_free_context(format);
        return false;
    }
    format->pb = io;
    format->flags |= AVFMT_FLAG_CUSTOM_IO;
    const AVInputFormat* input_format = av_find_input_format(format_name);
    AVDictionary* options = nullptr;
    av_dict_set(&options, "ignore_loop", "1", 0);
    bool success = input_format != nullptr &&
                   avformat_open_input(&format, nullptr, input_format, &options) >= 0;
    av_dict_free(&options);

    int stream_index = -1;
    const AVCodec* codec = nullptr;
    AVCodecContext* context = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* frame = nullptr;
    if (success) {
        stream_index = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1,
                                           &codec, 0);
        success = stream_index >= 0 && codec != nullptr;
    }
    if (success) {
        context = avcodec_alloc_context3(codec);
        packet = av_packet_alloc();
        frame = av_frame_alloc();
        success = context != nullptr && packet != nullptr && frame != nullptr &&
                  avcodec_parameters_to_context(
                      context, format->streams[stream_index]->codecpar) >= 0;
    }
    if (success) {
        context->thread_count = 1;
        context->max_pixels = kMaxImagePixels;
        success = avcodec_open2(context, codec, nullptr) >= 0;
    }

    while (success && image.frame_count < kMaxAnimationFrames &&
           av_read_frame(format, packet) >= 0) {
        if (packet->stream_index == stream_index) {
            const int64_t packet_duration = packet->duration;
            int result = avcodec_send_packet(context, packet);
            while (result >= 0 && (result = avcodec_receive_frame(context, frame)) >= 0) {
                const int64_t duration = frame->duration > 0
                    ? frame->duration : packet_duration;
                int64_t duration_ms = duration > 0
                    ? av_rescale_q(duration, format->streams[stream_index]->time_base,
                                   AVRational{1, 1000})
                    : kDefaultFrameDurationMs;
                if (duration_ms <= 0) duration_ms = kDefaultFrameDurationMs;
                success = append_frame(image, *frame, static_cast<uint32_t>(duration_ms));
                av_frame_unref(frame);
                if (!success) break;
            }
        }
        av_packet_unref(packet);
    }

    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&context);
    avformat_close_input(&format);
    avio_context_free(&io);
    return success && finish_image(image);
}

}  // namespace

bool decode_image(const uint8_t* bytes, size_t length, Image& image) {
    if (bytes == nullptr || length == 0 || length > INT_MAX) return false;
    const ImageFormat format = image_format(bytes, length);
    Image decoded{};
    bool success = false;
    if (format == ImageFormat::Gif)
        success = decode_animation(bytes, length, "gif", decoded);
    else if (format == ImageFormat::AnimatedWebp)
        success = decode_animation(bytes, length, "webp_anim", decoded);
    else {
        const AVCodecID codec_id = image_codec(format);
        success = codec_id != AV_CODEC_ID_NONE &&
                  decode_still(bytes, length, codec_id, decoded);
    }
    if (!success) {
        release_image(decoded);
        return false;
    }
    release_image(image);
    image = decoded;
    return true;
}

void release_image(Image& image) {
    if (image.pixels != nullptr && image.allocation != 0)
        unmap(image.pixels, image.allocation);
    image = {};
}

void reset_image_cache(ImageCache& cache) {
    for (size_t index = 0; index < cache.count; ++index)
        release_image(cache.images[index]);
    cache = {};
}

const Image* image_for(const ImageCache& cache, const Element& element) {
    if (element.image_index < 0 ||
        static_cast<size_t>(element.image_index) >= cache.count)
        return nullptr;
    const Image& image = cache.images[element.image_index];
    return image.pixels != nullptr && image.width != 0 && image.height != 0 &&
           image.frame_count != 0 ? &image : nullptr;
}

void start_image_animation(Image& image, uint64_t now_ms) {
    image.animation_started_ms = now_ms;
    image.current_frame = 0;
}

bool advance_image_animations(ImageCache& cache, uint64_t now_ms) {
    bool changed = false;
    for (size_t image_index = 0; image_index < cache.count; ++image_index) {
        Image& image = cache.images[image_index];
        if (image.frame_count < 2 || image.total_duration_ms == 0 ||
            image.pixels == nullptr)
            continue;
        const uint32_t elapsed = static_cast<uint32_t>(
            (now_ms - image.animation_started_ms) % image.total_duration_ms);
        uint32_t end = 0;
        uint32_t frame = 0;
        while (frame + 1 < image.frame_count) {
            end += image.frame_duration_ms[frame];
            if (elapsed < end) break;
            ++frame;
        }
        if (frame != image.current_frame) {
            image.current_frame = frame;
            changed = true;
        }
    }
    return changed;
}

}  // namespace graphical_browser::engine
