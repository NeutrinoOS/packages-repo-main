#pragma once

#include <stdint.h>

#include "desktop_protocol.h"

namespace desktop_protocol {

constexpr const char* kRegistryName = "neutrino.desktop";
constexpr uint32_t kRegistryMagic = 0x4E44534Bu;  // NDSK
constexpr uint16_t kVersion = 1;
constexpr uint32_t kMessageMagic = 0x4E44534Du;  // NDSM
constexpr uint32_t kMaxSurfaceWidth = 1920;
constexpr uint32_t kMaxSurfaceHeight = 1080;
constexpr uint32_t kPixelFormatArgb8888 = 1;
constexpr uint32_t kFeaturePointer = 1u << 0;
constexpr uint32_t kFeatureResize = 1u << 1;
constexpr uint32_t kKnownFeatures = kFeaturePointer | kFeatureResize;
constexpr uint32_t kPointerPressed = 1u << 0;
constexpr uint32_t kPointerReleased = 1u << 1;
constexpr uint32_t kPointerWheelShift = 8;
constexpr uint32_t kPointerWheelMask = 0xffu << kPointerWheelShift;

struct Registry {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint32_t server_pipe_id;
    uint32_t desktop_process_id;
};

enum class MessageType : uint16_t {
    Create = 1,
    Damage = 2,
    Destroy = 3,
    Created = 4,
    Keyboard = 5,
    Close = 6,
    Pointer = 7,
    Resize = 8,
    ResizeCommit = 9,
};

struct MessageHeader {
    uint32_t magic;
    uint16_t version;
    MessageType type;
    uint32_t size;
    uint32_t window_id;
    uint64_t token;
};

struct CreateMessage {
    MessageHeader header;
    uint32_t process_id;
    uint32_t reply_pipe_id;
    uint32_t width;
    uint32_t height;
    uint32_t pixel_format;
    uint32_t features;
    char surface_name[48];
    char title[48];
};

struct DamageMessage {
    MessageHeader header;
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
};

struct DestroyMessage {
    MessageHeader header;
};

struct CreatedMessage {
    MessageHeader header;
    int32_t status;
    uint32_t reserved;
};

struct KeyboardMessage {
    MessageHeader header;
    uint16_t scancode;
    uint16_t mods;
    uint32_t flags;
};

struct CloseMessage {
    MessageHeader header;
};

struct PointerMessage {
    MessageHeader header;
    int32_t x;
    int32_t y;
    int32_t dx;
    int32_t dy;
    uint32_t buttons;
    uint32_t flags;
};

inline uint32_t pointer_flags(bool pressed, bool released, int8_t wheel) {
    return (pressed ? kPointerPressed : 0u) |
           (released ? kPointerReleased : 0u) |
           (static_cast<uint32_t>(static_cast<uint8_t>(wheel)) <<
            kPointerWheelShift);
}

inline int8_t pointer_wheel(uint32_t flags) {
    return static_cast<int8_t>((flags & kPointerWheelMask) >>
                               kPointerWheelShift);
}

struct ResizeMessage {
    MessageHeader header;
    uint32_t width;
    uint32_t height;
};

using ResizeCommitMessage = ResizeMessage;

inline MessageHeader header(MessageType type,
                            uint32_t size,
                            uint32_t window_id = 0,
                            uint64_t token = 0) {
    return {kMessageMagic, kVersion, type, size, window_id, token};
}

inline bool valid(const MessageHeader& value, MessageType type, uint32_t size) {
    return value.magic == kMessageMagic && value.version == kVersion &&
           value.type == type && value.size == size;
}

}  // namespace desktop_protocol

static_assert(sizeof(desktop_protocol::Registry) ==
              sizeof(NeutrinoDesktopRegistry));
static_assert(sizeof(desktop_protocol::MessageHeader) ==
              sizeof(NeutrinoDesktopMessageHeader));
static_assert(sizeof(desktop_protocol::CreateMessage) ==
              sizeof(NeutrinoDesktopCreateMessage));
static_assert(sizeof(desktop_protocol::DamageMessage) ==
              sizeof(NeutrinoDesktopDamageMessage));
static_assert(sizeof(desktop_protocol::KeyboardMessage) ==
              sizeof(NeutrinoDesktopKeyboardMessage));
static_assert(sizeof(desktop_protocol::PointerMessage) ==
              sizeof(NeutrinoDesktopPointerMessage));
static_assert(sizeof(desktop_protocol::ResizeMessage) ==
              sizeof(NeutrinoDesktopResizeMessage));
