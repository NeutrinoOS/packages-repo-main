#pragma once

#include <stddef.h>
#include <stdint.h>

#include "ui.hpp"

namespace graphical_browser::engine {

constexpr size_t kMaxElements = 512;
constexpr size_t kMaxRules = 256;
// A document can have one hit box per element plus additional boxes when an
// inline anchor wraps across lines. Keep interaction capacity above the DOM
// capacity so later controls do not become unreachable on link-heavy pages.
constexpr size_t kMaxHits = 1024;
constexpr size_t kMaxStylesheets = 4;
constexpr size_t kMaxImages = 32;
constexpr size_t kMaxAnimationFrames = 256;
constexpr size_t kMaxDecodedImageBytes = 64 * 1024 * 1024;

enum class ElementKind : uint8_t {
    Paragraph,
    Container,
    Heading1,
    Heading2,
    Heading3,
    Heading4,
    Heading5,
    Heading6,
    Link,
    Image,
    ListItem,
    Preformatted,
    Quote,
    Button,
    Form,
    Input,
    HorizontalRule,
    TableCell,
    Code,
};

enum class FormControl : uint8_t {
    None,
    Text,
    Password,
    Hidden,
    Submit,
};

enum class TextAlign : uint8_t { Left, Center, Right };

struct Element {
    ElementKind kind = ElementKind::Paragraph;
    char tag[16] = "p";
    char text[1024]{};
    char classes[128]{};
    char id[64]{};
    char target[512]{};
    char inline_style[256]{};
    char name[64]{};
    char value[512]{};
    char placeholder[256]{};
    int16_t parent = -1;
    uint16_t source_width = 0;
    uint16_t source_height = 0;
    uint16_t text_offset = 0;
    uint16_t text_length = 0;
    int16_t image_index = -1;
    FormControl form_control = FormControl::None;
    bool checkbox = false;
    bool checked = false;
    bool hidden = false;
    bool ordered = false;
    bool inline_text = false;
    bool focused = false;
    bool form_post = false;
    uint16_t list_index = 0;
};

struct Document {
    Element elements[kMaxElements]{};
    size_t count = 0;
    char title[128] = "Neutrino Browser";
    char stylesheets[kMaxStylesheets][512]{};
    size_t stylesheet_count = 0;
    char embedded_css[8192]{};
};

enum StyleProperty : uint64_t {
    Color = 1ull << 0,
    Background = 1ull << 1,
    FontSize = 1ull << 2,
    FontWeight = 1ull << 3,
    LineHeight = 1ull << 4,
    PaddingTop = 1ull << 5,
    PaddingRight = 1ull << 6,
    PaddingBottom = 1ull << 7,
    PaddingLeft = 1ull << 8,
    MarginTop = 1ull << 9,
    MarginRight = 1ull << 10,
    MarginBottom = 1ull << 11,
    MarginLeft = 1ull << 12,
    Width = 1ull << 13,
    MaxWidth = 1ull << 14,
    BorderTop = 1ull << 15,
    BorderRight = 1ull << 16,
    BorderBottom = 1ull << 17,
    BorderLeft = 1ull << 18,
    BorderColor = 1ull << 19,
    Display = 1ull << 20,
    Align = 1ull << 21,
    Decoration = 1ull << 22,
    WhiteSpace = 1ull << 23,
    MaxWidthPercent = 1ull << 24,
    MarginLeftAuto = 1ull << 25,
    MarginRightAuto = 1ull << 26,
};

struct Style {
    uint32_t color = 0xeeeeee;
    uint32_t background = 0x121212;
    uint32_t border_color = 0x777777;
    int32_t font_px = 16;
    int32_t font_weight = 400;
    int32_t line_height = 0;
    int32_t padding_top = 0;
    int32_t padding_right = 0;
    int32_t padding_bottom = 0;
    int32_t padding_left = 0;
    int32_t margin_top = 0;
    int32_t margin_right = 0;
    int32_t margin_bottom = 0;
    int32_t margin_left = 0;
    int32_t width_percent = 100;
    int32_t width_px = 0;
    int32_t max_width_px = 0;
    int32_t max_width_percent = 0;
    int32_t border_top = 0;
    int32_t border_right = 0;
    int32_t border_bottom = 0;
    int32_t border_left = 0;
    TextAlign align = TextAlign::Left;
    bool hidden = false;
    bool underline = false;
    bool preserve_space = false;
    bool margin_left_auto = false;
    bool margin_right_auto = false;
    uint64_t specified = 0;
};

struct Rule {
    char selector[128]{};
    Style style{};
    uint16_t specificity = 0;
    uint16_t max_viewport_width = 0;
};

struct Stylesheet {
    Rule rules[kMaxRules]{};
    size_t count = 0;
    Style root{};
};

struct Hit {
    neutrino::ui::Rect rect{};
    size_t element = 0;
    bool spoiler = false;
};

struct Image {
    uint32_t* pixels = nullptr;
    size_t allocation = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t frame_count = 0;
    uint32_t current_frame = 0;
    uint32_t total_duration_ms = 0;
    uint32_t frame_duration_ms[kMaxAnimationFrames]{};
    uint64_t animation_started_ms = 0;
    char url[512]{};
};

struct ImageCache {
    Image images[kMaxImages]{};
    size_t count = 0;
    size_t allocated = 0;
};

struct RenderMetrics {
    int32_t document_height = 0;
    int32_t maximum_scroll = 0;
    size_t hit_count = 0;
};

bool ascii_space(char ch);
char ascii_lower(char ch);
bool equal_ci(const char* left, const char* right);
bool starts_ci(const char* text, const char* prefix);
void copy_trimmed(char* out, size_t capacity, const char* begin, const char* end);
bool has_class(const char* classes, const char* wanted);

void parse_html(const uint8_t* bytes, size_t length, Document& document);
void reset_stylesheet(Stylesheet& stylesheet);
void parse_css(Stylesheet& stylesheet, const uint8_t* bytes, size_t length);
Style style_for(const Stylesheet& stylesheet, const Document& document,
                size_t element_index, int32_t viewport_width);

bool decode_image(const uint8_t* bytes, size_t length, Image& image);
void release_image(Image& image);
void reset_image_cache(ImageCache& cache);
const Image* image_for(const ImageCache& cache, const Element& element);
void start_image_animation(Image& image, uint64_t now_ms);
bool advance_image_animations(ImageCache& cache, uint64_t now_ms);

RenderMetrics render_content(neutrino::ui::Canvas& canvas,
                             uint32_t* pixels,
                             uint32_t surface_width,
                             uint32_t surface_height,
                             neutrino::ui::Rect viewport,
                             int32_t scroll,
                             Document& document,
                             const Stylesheet& stylesheet,
                             const ImageCache& images,
                             Hit* hits,
                             size_t hit_capacity);

}  // namespace graphical_browser::engine
