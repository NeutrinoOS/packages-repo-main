#include "engine.hpp"

#include <string.h>

namespace graphical_browser::engine {
namespace {

int32_t maximum(int32_t left, int32_t right) { return left > right ? left : right; }
int32_t minimum(int32_t left, int32_t right) { return left < right ? left : right; }

uint32_t font_scale(int32_t pixels) {
    if (pixels >= 28) return 4;
    if (pixels >= 20) return 3;
    if (pixels >= 12) return 2;
    return 1;
}

struct TextMetrics {
    int32_t height = 0;
    int32_t lines = 0;
};

struct InlineTextContext {
    const Document* document = nullptr;
    const Stylesheet* stylesheet = nullptr;
    size_t owner = 0;
    int32_t viewport_width = 0;
    neutrino::ui::Rect viewport{};
    Hit* hits = nullptr;
    size_t hit_capacity = 0;
    size_t* hit_count = nullptr;
};

int32_t inline_element_at(const InlineTextContext& context, size_t offset) {
    if (context.document == nullptr) return -1;
    for (size_t index = context.owner + 1; index < context.document->count; ++index) {
        const Element& candidate = context.document->elements[index];
        if (!candidate.inline_text || candidate.parent != static_cast<int16_t>(context.owner))
            continue;
        const size_t begin = candidate.text_offset;
        const size_t end = begin + candidate.text_length;
        if (offset >= begin && offset < end) return static_cast<int32_t>(index);
    }
    return -1;
}

void add_inline_hit(const InlineTextContext& context, int32_t element,
                    int32_t x, int32_t y, int32_t width, int32_t height) {
    if (element < 0 || context.hits == nullptr || context.hit_count == nullptr ||
        *context.hit_count >= context.hit_capacity || width <= 0 || height <= 0)
        return;
    if (context.document->elements[element].kind != ElementKind::Link) return;
    const neutrino::ui::Rect clipped = neutrino::ui::intersect(
        {x, y, width, height}, context.viewport);
    if (clipped.width > 0 && clipped.height > 0)
        context.hits[(*context.hit_count)++] = {
            clipped, static_cast<size_t>(element), false,
        };
}

void draw_character(neutrino::ui::Canvas& canvas, int32_t x, int32_t y, char value,
                    uint32_t color, uint32_t scale, bool bold) {
    canvas.glyph(x, y, static_cast<uint8_t>(value), color, scale);
    if (bold) canvas.glyph(x + 1, y, static_cast<uint8_t>(value), color, scale);
}

TextMetrics text_block(neutrino::ui::Canvas& canvas, const char* text, int32_t x, int32_t y,
                       int32_t width, const Style& style, bool paint,
                       const InlineTextContext* inline_context = nullptr) {
    if (!text || text[0] == 0) return {};
    const uint32_t scale = font_scale(style.font_px);
    const int32_t glyph_width = static_cast<int32_t>(8 * scale);
    const int32_t glyph_height = static_cast<int32_t>(8 * scale);
    const int32_t line_height = maximum(glyph_height, style.line_height ? style.line_height : glyph_height + 2);
    const int32_t columns = maximum(1, width / glyph_width);
    const bool bold = style.font_weight >= 600;
    const char* cursor = text ? text : "";
    int32_t line = 0;

    // Lay out one line at a time. This gives alignment and wrapping identical
    // geometry during the measurement and painting passes.
    do {
        const char* begin = cursor;
        const char* end = cursor;
        const char* last_space = nullptr;
        int32_t used = 0;
        while (*end && *end != '\n' && used < columns) {
            if (*end == ' ' || *end == '\t') last_space = end;
            ++end;
            ++used;
        }
        if (*end && *end != '\n' && used == columns && !style.preserve_space &&
            last_space && last_space > begin) {
            end = last_space;
            used = static_cast<int32_t>(end - begin);
        }
        int32_t visible = used;
        if (!style.preserve_space) {
            while (visible > 0 && (begin[visible - 1] == ' ' || begin[visible - 1] == '\t')) --visible;
        }
        int32_t line_x = x;
        if (style.align == TextAlign::Center) line_x += (width - visible * glyph_width) / 2;
        else if (style.align == TextAlign::Right) line_x += width - visible * glyph_width;
        if (paint) {
            int32_t active_link = -1;
            int32_t link_begin = 0;
            Style link_style{};
            for (int32_t column = 0; column < visible; ++column) {
                char value = begin[column] == '\t' ? ' ' : begin[column];
                const size_t offset = static_cast<size_t>(begin - text) +
                                      static_cast<size_t>(column);
                const int32_t link = inline_context == nullptr
                    ? -1 : inline_element_at(*inline_context, offset);
                if (link != active_link) {
                    if (active_link >= 0)
                        add_inline_hit(*inline_context, active_link,
                                       line_x + link_begin * glyph_width,
                                       y + line * line_height,
                                       (column - link_begin) * glyph_width, line_height);
                    active_link = link;
                    link_begin = column;
                    if (link >= 0)
                        link_style = style_for(*inline_context->stylesheet,
                                               *inline_context->document,
                                               static_cast<size_t>(link),
                                               inline_context->viewport_width);
                }
                const uint32_t glyph_color = link >= 0 ? link_style.color : style.color;
                const bool glyph_bold = link >= 0
                    ? link_style.font_weight >= 600 : bold;
                draw_character(canvas, line_x + column * glyph_width, y + line * line_height,
                               value, glyph_color, scale, glyph_bold);
                if ((link >= 0 ? link_style.underline : style.underline))
                    canvas.fill({line_x + column * glyph_width,
                                 y + line * line_height + glyph_height,
                                 glyph_width,
                                 maximum(1, static_cast<int32_t>(scale / 2))},
                                glyph_color);
            }
            if (active_link >= 0)
                add_inline_hit(*inline_context, active_link,
                               line_x + link_begin * glyph_width,
                               y + line * line_height,
                               (visible - link_begin) * glyph_width, line_height);
            if (style.underline && visible && inline_context == nullptr)
                canvas.fill({line_x, y + line * line_height + glyph_height,
                             visible * glyph_width, maximum(1, static_cast<int32_t>(scale / 2))},
                            style.color);
        }
        ++line;
        cursor = end;
        if (*cursor == '\n') ++cursor;
        else if (*cursor) {
            if (!style.preserve_space)
                while (*cursor == ' ' || *cursor == '\t') ++cursor;
        }
    } while (*cursor || line == 0);

    return {line * line_height, line};
}

void draw_borders(neutrino::ui::Canvas& canvas, neutrino::ui::Rect box, const Style& style) {
    if (style.border_top) canvas.fill({box.x, box.y, box.width, style.border_top}, style.border_color);
    if (style.border_right)
        canvas.fill({box.x + box.width - style.border_right, box.y,
                     style.border_right, box.height}, style.border_color);
    if (style.border_bottom)
        canvas.fill({box.x, box.y + box.height - style.border_bottom,
                     box.width, style.border_bottom}, style.border_color);
    if (style.border_left) canvas.fill({box.x, box.y, style.border_left, box.height}, style.border_color);
}

int32_t image_height(const Image& image, int32_t available_width) {
    if (!image.pixels || !image.width || !image.height) return 160;
    int32_t width = minimum(available_width, static_cast<int32_t>(image.width));
    if (width <= 0) return 0;
    return static_cast<int32_t>(static_cast<uint64_t>(image.height) * width / image.width);
}

void draw_image(uint32_t* pixels, uint32_t surface_width, uint32_t surface_height,
                neutrino::ui::Rect viewport, const Image& image, int32_t x, int32_t y,
                int32_t available_width) {
    if (!image.pixels || !image.width || !image.height || !pixels) return;
    const size_t frame_pixels = static_cast<size_t>(image.width) * image.height;
    const uint32_t frame = image.current_frame < image.frame_count
        ? image.current_frame : 0;
    const uint32_t* source_pixels = image.pixels + frame_pixels * frame;
    const int32_t output_width = minimum(available_width, static_cast<int32_t>(image.width));
    const int32_t output_height = image_height(image, available_width);
    if (output_width <= 0 || output_height <= 0) return;
    const neutrino::ui::Rect clipped = neutrino::ui::intersect(
        {x, y, output_width, output_height},
        neutrino::ui::intersect(viewport, {0, 0, static_cast<int32_t>(surface_width),
                                           static_cast<int32_t>(surface_height)}));
    for (int32_t row = 0; row < clipped.height; ++row) {
        const int32_t destination_y = clipped.y + row;
        const uint32_t source_y = static_cast<uint32_t>(
            static_cast<uint64_t>(destination_y - y) * image.height / output_height);
        for (int32_t column = 0; column < clipped.width; ++column) {
            const int32_t destination_x = clipped.x + column;
            const uint32_t source_x = static_cast<uint32_t>(
                static_cast<uint64_t>(destination_x - x) * image.width / output_width);
            uint32_t& destination =
                pixels[static_cast<size_t>(destination_y) * surface_width + destination_x];
            const uint32_t source =
                source_pixels[static_cast<size_t>(source_y) * image.width + source_x];
            const uint32_t alpha = source >> 24;
            if (alpha == 255) {
                destination = source & 0x00ffffffu;
            } else if (alpha != 0) {
                const uint32_t inverse = 255 - alpha;
                const uint32_t red = (((source >> 16) & 0xffu) * alpha +
                                      ((destination >> 16) & 0xffu) * inverse + 127) / 255;
                const uint32_t green = (((source >> 8) & 0xffu) * alpha +
                                        ((destination >> 8) & 0xffu) * inverse + 127) / 255;
                const uint32_t blue = ((source & 0xffu) * alpha +
                                       (destination & 0xffu) * inverse + 127) / 255;
                destination = (red << 16) | (green << 8) | blue;
            }
        }
    }
}

void add_hit(Hit* hits, size_t capacity, size_t& count, neutrino::ui::Rect rect,
             size_t element, bool spoiler) {
    if (rect.width > 0 && rect.height > 0 && count < capacity)
        hits[count++] = {rect, element, spoiler};
}

struct RenderContext {
    neutrino::ui::Canvas& canvas;
    uint32_t* pixels;
    uint32_t surface_width;
    uint32_t surface_height;
    neutrino::ui::Rect viewport;
    int32_t scroll;
    Document& document;
    const Stylesheet& stylesheet;
    const ImageCache& images;
    Hit* hits;
    size_t hit_capacity;
    size_t hit_count = 0;
    char display[1152]{};
};

bool has_child(const Document& document, size_t parent) {
    for (size_t index = parent + 1; index < document.count; ++index)
        if (document.elements[index].parent == static_cast<int16_t>(parent) &&
            !document.elements[index].inline_text) return true;
    return false;
}

void display_text(const Element& element, bool has_image, char* display, size_t capacity) {
    if (element.kind == ElementKind::ListItem) {
        if (element.ordered) {
            uint16_t value = element.list_index;
            char reversed[6]{};
            size_t count = 0;
            do { reversed[count++] = static_cast<char>('0' + value % 10); value /= 10; }
            while (value && count < sizeof(reversed));
            size_t at = 0;
            while (count && at + 1 < capacity) display[at++] = reversed[--count];
            if (at + 2 < capacity) { display[at++] = '.'; display[at++] = ' '; display[at] = 0; }
        } else strlcpy(display, "+ ", capacity);
    }
    if (element.checkbox) {
        size_t at = strlen(display);
        strlcpy(display + at, element.checked ? "[x] " : "[ ] ", capacity - at);
    }
    if (element.kind == ElementKind::Input) {
        if (element.form_control == FormControl::Submit) {
            strlcpy(display, element.value[0] ? element.value : "Submit", capacity);
        } else if (element.form_control == FormControl::Password && element.value[0]) {
            size_t length = strlen(element.value);
            if (length >= capacity) length = capacity - 1;
            memset(display, '*', length);
            display[length] = 0;
        } else {
            strlcpy(display, element.value[0] ? element.value : element.placeholder,
                    capacity);
        }
        if (element.focused) {
            const size_t length = strlen(display);
            if (length + 1 < capacity) {
                display[length] = '|';
                display[length + 1] = 0;
            }
        }
        if (display[0] == 0) strlcpy(display, " ", capacity);
        return;
    }
    size_t used = strlen(display);
    if (!(element.kind == ElementKind::Image && has_image))
        strlcpy(display + used, element.text, capacity - used);
}

int32_t render_element(RenderContext& context, size_t index, int32_t parent_x,
                       int32_t parent_width, int32_t logical_top, bool paint) {
    Element& element = context.document.elements[index];
    if (element.inline_text) return 0;
    const Style style = style_for(context.stylesheet, context.document, index,
                                  context.viewport.width);
    if (style.hidden) return 0;

    int32_t available = maximum(1, parent_width - maximum(0, style.margin_left) -
                                maximum(0, style.margin_right));
    int32_t box_width = style.width_px > 0 ? style.width_px :
        parent_width * maximum(0, style.width_percent) / 100;
    if (style.max_width_percent > 0)
        box_width = minimum(box_width, parent_width * style.max_width_percent / 100);
    if (style.max_width_px > 0) box_width = minimum(box_width, style.max_width_px);
    box_width = maximum(1, minimum(box_width, available));
    int32_t x = parent_x + maximum(0, style.margin_left);
    if (style.margin_left_auto && style.margin_right_auto && box_width < parent_width)
        x = parent_x + (parent_width - box_width) / 2;
    else if (style.margin_left_auto && box_width < parent_width)
        x = parent_x + parent_width - box_width - maximum(0, style.margin_right);

    const int32_t outer_top = logical_top;
    const int32_t box_top = outer_top + style.margin_top;
    const int32_t horizontal_edges = style.padding_left + style.padding_right +
        style.border_left + style.border_right;
    const int32_t inner_width = maximum(1, box_width - horizontal_edges);
    const int32_t inner_x = x + style.border_left + style.padding_left;
    int32_t inner_height = 0;

    if (element.kind == ElementKind::HorizontalRule) {
        const int32_t height = maximum(1, style.border_top ? style.border_top : 1);
        if (paint)
            context.canvas.fill({x, context.viewport.y + box_top - context.scroll,
                                 box_width, height}, style.border_color);
        return style.margin_top + height + style.margin_bottom;
    }

    const Image* image = image_for(context.images, element);
    const bool has_image = image != nullptr;
    context.display[0] = 0;
    display_text(element, has_image, context.display, sizeof(context.display));
    const int32_t text_logical_y = box_top + style.border_top + style.padding_top;
    TextMetrics text = text_block(context.canvas, context.display, inner_x,
        context.viewport.y + text_logical_y - context.scroll, inner_width, style, false);
    inner_height += text.height;

    const bool shows_image = element.kind == ElementKind::Image ||
                             (element.checkbox && element.checked && element.target[0]);
    int32_t media_height = 0;
    if (shows_image && has_image) {
        media_height = image_height(*image, inner_width);
        if (text.height) inner_height += 6;
        inner_height += media_height;
    }

    for (size_t child = index + 1; child < context.document.count; ++child) {
        if (context.document.elements[child].parent != static_cast<int16_t>(index) ||
            context.document.elements[child].inline_text) continue;
        inner_height += render_element(context, child, inner_x, inner_width,
                                       text_logical_y + inner_height, false);
    }
    const bool children = has_child(context.document, index);
    int32_t box_height = style.border_top + style.padding_top + inner_height +
                         style.padding_bottom + style.border_bottom;
    if (box_height == 0 && !children && context.display[0] == 0) box_height = 1;
    const neutrino::ui::Rect box{x, context.viewport.y + box_top - context.scroll,
                                 box_width, box_height};

    if (paint) {
        if (style.specified & Background) context.canvas.fill(box, style.background);
        draw_borders(context.canvas, box, style);
        context.display[0] = 0;
        display_text(element, has_image, context.display, sizeof(context.display));
        InlineTextContext inline_context{
            &context.document, &context.stylesheet, index, context.viewport.width,
            context.viewport, context.hits, context.hit_capacity, &context.hit_count,
        };
        (void)text_block(context.canvas, context.display, inner_x,
                         context.viewport.y + text_logical_y - context.scroll,
                         inner_width, style, true, &inline_context);
        int32_t child_y = text_logical_y + text.height;
        if (shows_image && has_image) {
            if (text.height) child_y += 6;
            draw_image(context.pixels, context.surface_width, context.surface_height,
                       context.viewport, *image, inner_x,
                       context.viewport.y + child_y - context.scroll, inner_width);
            child_y += media_height;
        }
        for (size_t child = index + 1; child < context.document.count; ++child) {
            if (context.document.elements[child].parent != static_cast<int16_t>(index) ||
                context.document.elements[child].inline_text) continue;
            child_y += render_element(context, child, inner_x, inner_width, child_y, true);
        }
        if (element.kind == ElementKind::Link || element.kind == ElementKind::Button ||
            element.kind == ElementKind::Input)
            add_hit(context.hits, context.hit_capacity, context.hit_count,
                    neutrino::ui::intersect(box, context.viewport), index, false);
        if (element.checkbox)
            add_hit(context.hits, context.hit_capacity, context.hit_count,
                    neutrino::ui::intersect(box, context.viewport), index, true);
    }
    return style.margin_top + box_height + style.margin_bottom;
}

}  // namespace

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
                             size_t hit_capacity) {
    RenderMetrics result{};
    canvas.set_clip(viewport);
    const bool has_left_margin = (stylesheet.root.specified & MarginLeft) != 0;
    const bool has_right_margin = (stylesheet.root.specified & MarginRight) != 0;
    const bool has_top_margin = (stylesheet.root.specified & MarginTop) != 0;
    const int32_t left_margin = has_left_margin
        ? maximum(0, stylesheet.root.margin_left) : 12;
    const int32_t right_margin = has_right_margin
        ? maximum(0, stylesheet.root.margin_right) : 12;
    const int32_t content_left = viewport.x + left_margin;
    const int32_t content_width = maximum(
        1, viewport.width - left_margin - right_margin);
    int32_t logical_y = has_top_margin
        ? maximum(0, stylesheet.root.margin_top) : 10;
    RenderContext context{canvas, pixels, surface_width, surface_height, viewport, scroll,
                          document, stylesheet, images, hits, hit_capacity};
    for (size_t index = 0; index < document.count; ++index) {
        if (document.elements[index].parent >= 0) continue;
        logical_y += render_element(context, index, content_left, content_width,
                                    logical_y, true);
    }

    result.document_height = logical_y + 10;
    result.maximum_scroll = maximum(0, result.document_height - viewport.height);
    result.hit_count = context.hit_count;
    return result;
}

}  // namespace graphical_browser::engine
