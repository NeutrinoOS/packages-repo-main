#include "engine.hpp"

#include <string.h>

namespace graphical_browser::engine {
namespace {

int hex_digit(char ch) {
    ch = ascii_lower(ch);
    if (ch >= '0' && ch <= '9') return ch - '0';
    return ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
}

const char* skip_space(const char* cursor) {
    while (ascii_space(*cursor)) ++cursor;
    return cursor;
}

bool color_name(const char* value, uint32_t& color) {
    struct NamedColor { const char* name; uint32_t value; };
    static constexpr NamedColor colors[] = {
        {"black", 0x000000}, {"white", 0xffffff}, {"red", 0xff0000},
        {"green", 0x008000}, {"blue", 0x0000ff}, {"yellow", 0xffff00},
        {"gray", 0x808080}, {"grey", 0x808080}, {"silver", 0xc0c0c0},
        {"maroon", 0x800000}, {"purple", 0x800080}, {"fuchsia", 0xff00ff},
        {"lime", 0x00ff00}, {"olive", 0x808000}, {"navy", 0x000080},
        {"teal", 0x008080}, {"aqua", 0x00ffff}, {"orange", 0xffa500},
        {"aliceblue", 0xf0f8ff}, {"whitesmoke", 0xf5f5f5},
        {"transparent", 0x000000},
    };
    char word[32]{};
    size_t length = 0;
    while (value[length] && !ascii_space(value[length]) && value[length] != ';' &&
           length + 1 < sizeof(word)) {
        word[length] = ascii_lower(value[length]);
        ++length;
    }
    word[length] = 0;
    for (const auto& entry : colors) {
        if (strcmp(word, entry.name) == 0) {
            color = entry.value;
            return true;
        }
    }
    return false;
}

bool parse_color(const char* value, uint32_t& color) {
    value = skip_space(value);
    if (*value == '#') {
        ++value;
        size_t length = 0;
        while (hex_digit(value[length]) >= 0) ++length;
        if (length != 3 && length != 4 && length != 6 && length != 8) return false;
        uint32_t result = 0;
        if (length == 3 || length == 4) {
            for (size_t i = 0; i < 3; ++i) {
                const int digit = hex_digit(value[i]);
                result = (result << 8) | static_cast<uint32_t>(digit * 17);
            }
        } else {
            for (size_t i = 0; i < 6; ++i)
                result = (result << 4) | static_cast<uint32_t>(hex_digit(value[i]));
        }
        if (length == 4 || length == 8) {
            const size_t alpha_offset = length == 4 ? 3 : 6;
            const uint32_t alpha = length == 4 ?
                static_cast<uint32_t>(hex_digit(value[alpha_offset]) * 17) :
                static_cast<uint32_t>(hex_digit(value[alpha_offset]) * 16 +
                                      hex_digit(value[alpha_offset + 1]));
            const uint32_t base = color;
            const uint32_t red = ((((result >> 16) & 255) * alpha) +
                                  (((base >> 16) & 255) * (255 - alpha))) / 255;
            const uint32_t green = ((((result >> 8) & 255) * alpha) +
                                    (((base >> 8) & 255) * (255 - alpha))) / 255;
            const uint32_t blue = (((result & 255) * alpha) +
                                   ((base & 255) * (255 - alpha))) / 255;
            result = (red << 16) | (green << 8) | blue;
        }
        color = result;
        return true;
    }
    if (starts_ci(value, "rgb(")) {
        value += 4;
        uint32_t components[3]{};
        for (size_t i = 0; i < 3; ++i) {
            value = skip_space(value);
            bool any = false;
            while (*value >= '0' && *value <= '9') {
                any = true;
                components[i] = components[i] * 10 + static_cast<uint32_t>(*value++ - '0');
            }
            if (!any) return false;
            if (components[i] > 255) components[i] = 255;
            value = skip_space(value);
            if (i != 2 && *value++ != ',') return false;
        }
        color = (components[0] << 16) | (components[1] << 8) | components[2];
        return true;
    }
    return color_name(value, color);
}

int32_t parse_number(const char* value, int32_t fallback, bool* percent = nullptr) {
    value = skip_space(value);
    bool negative = *value == '-';
    if (negative || *value == '+') ++value;
    int32_t whole = 0;
    bool any = false;
    while (*value >= '0' && *value <= '9') {
        any = true;
        whole = whole * 10 + (*value++ - '0');
    }
    int32_t fraction = 0;
    int32_t divisor = 1;
    if (*value == '.') {
        ++value;
        while (*value >= '0' && *value <= '9' && divisor < 1000) {
            fraction = fraction * 10 + (*value++ - '0');
            divisor *= 10;
        }
        while (*value >= '0' && *value <= '9') ++value;
    }
    if (!any) return fallback;
    int32_t result = whole;
    if (starts_ci(value, "pt")) result = (whole * divisor + fraction) * 4 / (3 * divisor);
    else if (starts_ci(value, "em") || starts_ci(value, "rem"))
        result = (whole * divisor + fraction) * 16 / divisor;
    if (negative) result = -result;
    // A block's containing width is the viewport in this compact layout
    // engine, so vw maps directly to a percentage for width declarations.
    if (percent) *percent = *value == '%' || starts_ci(value, "vw");
    return result;
}

void set_box_values(Style& style, const char* value, bool padding) {
    int32_t values[4]{};
    size_t count = 0;
    const char* cursor = value;
    while (*cursor && count < 4) {
        cursor = skip_space(cursor);
        if (!*cursor) break;
        values[count++] = parse_number(cursor, 0);
        while (*cursor && !ascii_space(*cursor)) ++cursor;
    }
    if (!count) return;
    int32_t top = values[0];
    int32_t right = count > 1 ? values[1] : top;
    int32_t bottom = count > 2 ? values[2] : top;
    int32_t left = count > 3 ? values[3] : right;
    if (count == 2) bottom = top;
    if (count == 3) left = right;
    if (padding) {
        style.padding_top = top; style.padding_right = right;
        style.padding_bottom = bottom; style.padding_left = left;
        style.specified |= PaddingTop | PaddingRight | PaddingBottom | PaddingLeft;
    } else {
        style.margin_top = top; style.margin_right = right;
        style.margin_bottom = bottom; style.margin_left = left;
        style.specified |= MarginTop | MarginRight | MarginBottom | MarginLeft;
        bool automatic[4]{};
        size_t token_count = 0;
        const char* scan = value;
        while (*scan && token_count < 4) {
            scan = skip_space(scan);
            if (!*scan) break;
            automatic[token_count++] = starts_ci(scan, "auto");
            while (*scan && !ascii_space(*scan)) ++scan;
        }
        const bool right_auto = token_count > 1 ? automatic[1] : automatic[0];
        const bool left_auto = token_count > 3 ? automatic[3] : right_auto;
        style.margin_left_auto = left_auto;
        style.margin_right_auto = right_auto;
        style.specified |= MarginLeftAuto | MarginRightAuto;
    }
}

void set_border(Style& style, const char* value, uint64_t mask) {
    const int32_t width = parse_number(value, 1);
    uint32_t color = style.border_color;
    const char* cursor = value;
    while (*cursor) {
        if (*cursor == '#' || starts_ci(cursor, "rgb(") || color_name(cursor, color)) {
            (void)parse_color(cursor, color);
            break;
        }
        while (*cursor && !ascii_space(*cursor)) ++cursor;
        cursor = skip_space(cursor);
    }
    if (mask & BorderTop) style.border_top = width;
    if (mask & BorderRight) style.border_right = width;
    if (mask & BorderBottom) style.border_bottom = width;
    if (mask & BorderLeft) style.border_left = width;
    style.border_color = color;
    style.specified |= mask | BorderColor;
}

void declaration(Style& style, const char* key, const char* value) {
    value = skip_space(value);
    if (equal_ci(key, "color")) {
        uint32_t parsed = style.color;
        if (parse_color(value, parsed)) { style.color = parsed; style.specified |= Color; }
    } else if (equal_ci(key, "background") || equal_ci(key, "background-color")) {
        uint32_t parsed = style.background;
        const char* color_start = value;
        while (*color_start && *color_start != '#' && !starts_ci(color_start, "rgb(") &&
               !color_name(color_start, parsed)) ++color_start;
        if (*color_start && parse_color(color_start, parsed)) {
            style.background = parsed;
            style.specified |= Background;
        }
    } else if (equal_ci(key, "font-size")) {
        style.font_px = parse_number(value, style.font_px); style.specified |= FontSize;
    } else if (equal_ci(key, "font-weight")) {
        style.font_weight = starts_ci(value, "bold") ? 700 : parse_number(value, 400);
        style.specified |= FontWeight;
    } else if (equal_ci(key, "line-height")) {
        style.line_height = parse_number(value, style.line_height); style.specified |= LineHeight;
    } else if (equal_ci(key, "padding")) set_box_values(style, value, true);
    else if (equal_ci(key, "margin")) set_box_values(style, value, false);
    else if (equal_ci(key, "padding-top")) { style.padding_top = parse_number(value, 0); style.specified |= PaddingTop; }
    else if (equal_ci(key, "padding-right")) { style.padding_right = parse_number(value, 0); style.specified |= PaddingRight; }
    else if (equal_ci(key, "padding-bottom")) { style.padding_bottom = parse_number(value, 0); style.specified |= PaddingBottom; }
    else if (equal_ci(key, "padding-left")) { style.padding_left = parse_number(value, 0); style.specified |= PaddingLeft; }
    else if (equal_ci(key, "margin-top")) { style.margin_top = parse_number(value, 0); style.specified |= MarginTop; }
    else if (equal_ci(key, "margin-right")) { style.margin_right = parse_number(value, 0); style.margin_right_auto = starts_ci(value, "auto"); style.specified |= MarginRight | MarginRightAuto; }
    else if (equal_ci(key, "margin-bottom")) { style.margin_bottom = parse_number(value, 0); style.specified |= MarginBottom; }
    else if (equal_ci(key, "margin-left")) { style.margin_left = parse_number(value, 0); style.margin_left_auto = starts_ci(value, "auto"); style.specified |= MarginLeft | MarginLeftAuto; }
    else if (equal_ci(key, "width")) {
        bool percent = false;
        int32_t width = parse_number(value, 100, &percent);
        style.width_percent = percent ? width : 0;
        style.width_px = percent ? 0 : width;
        style.specified |= Width;
    } else if (equal_ci(key, "max-width")) {
        bool percent = false;
        const int32_t width = parse_number(value, 0, &percent);
        style.max_width_px = percent ? 0 : width;
        style.max_width_percent = percent ? width : 0;
        style.specified |= MaxWidth | MaxWidthPercent;
    } else if (equal_ci(key, "border")) {
        set_border(style, value, BorderTop | BorderRight | BorderBottom | BorderLeft);
    } else if (equal_ci(key, "border-top") || equal_ci(key, "border-top-width"))
        set_border(style, value, BorderTop);
    else if (equal_ci(key, "border-right") || equal_ci(key, "border-right-width"))
        set_border(style, value, BorderRight);
    else if (equal_ci(key, "border-bottom") || equal_ci(key, "border-bottom-width"))
        set_border(style, value, BorderBottom);
    else if (equal_ci(key, "border-left") || equal_ci(key, "border-left-width"))
        set_border(style, value, BorderLeft);
    else if (equal_ci(key, "border-color") || equal_ci(key, "border-left-color")) {
        uint32_t parsed = style.border_color;
        if (parse_color(value, parsed)) { style.border_color = parsed; style.specified |= BorderColor; }
    } else if (equal_ci(key, "display")) {
        style.hidden = starts_ci(value, "none"); style.specified |= Display;
    } else if (equal_ci(key, "text-align")) {
        style.align = starts_ci(value, "center") ? TextAlign::Center :
                      starts_ci(value, "right") ? TextAlign::Right : TextAlign::Left;
        style.specified |= Align;
    } else if (equal_ci(key, "text-decoration") || equal_ci(key, "text-decoration-line")) {
        style.underline = starts_ci(value, "underline"); style.specified |= Decoration;
    } else if (equal_ci(key, "white-space")) {
        style.preserve_space = starts_ci(value, "pre"); style.specified |= WhiteSpace;
    }
}

void parse_declarations(Style& style, const char* begin, const char* end) {
    const char* cursor = begin;
    while (cursor < end) {
        while (cursor < end && (ascii_space(*cursor) || *cursor == ';')) ++cursor;
        const char* key_begin = cursor;
        while (cursor < end && *cursor != ':' && *cursor != ';') ++cursor;
        if (cursor >= end || *cursor != ':') {
            while (cursor < end && *cursor != ';') ++cursor;
            continue;
        }
        const char* key_end = cursor++;
        const char* value_begin = cursor;
        int parentheses = 0;
        while (cursor < end) {
            if (*cursor == '(') ++parentheses;
            else if (*cursor == ')' && parentheses) --parentheses;
            else if (*cursor == ';' && parentheses == 0) break;
            ++cursor;
        }
        const char* value_end = cursor;
        char key[48]{}, value[192]{};
        copy_trimmed(key, sizeof(key), key_begin, key_end);
        copy_trimmed(value, sizeof(value), value_begin, value_end);
        char* important = nullptr;
        for (size_t i = 0; value[i]; ++i) {
            if (value[i] == '!') { important = value + i; break; }
        }
        if (important) *important = 0;
        declaration(style, key, value);
        if (cursor < end) ++cursor;
    }
}

void apply(Style& target, const Style& patch) {
#define APPLY_PROPERTY(bit, field) if (patch.specified & bit) target.field = patch.field
    APPLY_PROPERTY(Color, color);
    APPLY_PROPERTY(Background, background);
    APPLY_PROPERTY(FontSize, font_px);
    APPLY_PROPERTY(FontWeight, font_weight);
    APPLY_PROPERTY(LineHeight, line_height);
    APPLY_PROPERTY(PaddingTop, padding_top);
    APPLY_PROPERTY(PaddingRight, padding_right);
    APPLY_PROPERTY(PaddingBottom, padding_bottom);
    APPLY_PROPERTY(PaddingLeft, padding_left);
    APPLY_PROPERTY(MarginTop, margin_top);
    APPLY_PROPERTY(MarginRight, margin_right);
    APPLY_PROPERTY(MarginBottom, margin_bottom);
    APPLY_PROPERTY(MarginLeft, margin_left);
    APPLY_PROPERTY(MarginLeftAuto, margin_left_auto);
    APPLY_PROPERTY(MarginRightAuto, margin_right_auto);
    if (patch.specified & Width) {
        target.width_percent = patch.width_percent;
        target.width_px = patch.width_px;
    }
    APPLY_PROPERTY(MaxWidth, max_width_px);
    APPLY_PROPERTY(MaxWidthPercent, max_width_percent);
    APPLY_PROPERTY(BorderTop, border_top);
    APPLY_PROPERTY(BorderRight, border_right);
    APPLY_PROPERTY(BorderBottom, border_bottom);
    APPLY_PROPERTY(BorderLeft, border_left);
    APPLY_PROPERTY(BorderColor, border_color);
    APPLY_PROPERTY(Display, hidden);
    APPLY_PROPERTY(Align, align);
    APPLY_PROPERTY(Decoration, underline);
    APPLY_PROPERTY(WhiteSpace, preserve_space);
#undef APPLY_PROPERTY
    target.specified |= patch.specified;
}

bool simple_matches(const char* selector, const Element& element) {
    const char* cursor = selector;
    while (ascii_space(*cursor)) ++cursor;
    if (*cursor == '*') ++cursor;
    else if (*cursor && *cursor != '.' && *cursor != '#' && *cursor != ':' && *cursor != '[') {
        const char* start = cursor;
        while (*cursor && *cursor != '.' && *cursor != '#' && *cursor != ':' && *cursor != '[' &&
               !ascii_space(*cursor)) ++cursor;
        const size_t length = static_cast<size_t>(cursor - start);
        if (strlen(element.tag) != length) return false;
        for (size_t i = 0; i < length; ++i)
            if (ascii_lower(start[i]) != ascii_lower(element.tag[i])) return false;
    }
    while (*cursor && !ascii_space(*cursor) && *cursor != '>' && *cursor != '+' && *cursor != '~') {
        if (*cursor == '.') {
            const char* start = ++cursor;
            while (*cursor && *cursor != '.' && *cursor != '#' && *cursor != ':' && *cursor != '[' &&
                   !ascii_space(*cursor)) ++cursor;
            char klass[64]{};
            size_t length = static_cast<size_t>(cursor - start);
            if (length >= sizeof(klass)) return false;
            memcpy(klass, start, length); klass[length] = 0;
            if (!has_class(element.classes, klass)) return false;
        } else if (*cursor == '#') {
            const char* start = ++cursor;
            while (*cursor && *cursor != '.' && *cursor != '#' && *cursor != ':' && *cursor != '[' &&
                   !ascii_space(*cursor)) ++cursor;
            const size_t length = static_cast<size_t>(cursor - start);
            if (strlen(element.id) != length || strncmp(start, element.id, length) != 0) return false;
        } else if (*cursor == '[') {
            const char* end = cursor;
            while (*end && *end != ']') ++end;
            if (starts_ci(cursor + 1, "hidden")) {
                if (!element.hidden) return false;
            } else {
                // Arbitrary attributes are not retained in the compact DOM,
                // so claiming that they match would apply unrelated rules.
                return false;
            }
            cursor = *end ? end + 1 : end;
        } else if (*cursor == ':') {
            // Dynamic/structural pseudo-class state is not represented. It is
            // safer to omit those rules than to permanently apply :hover,
            // :visited, :checked, and similar styles.
            return false;
        } else return false;
    }
    return true;
}

bool selector_matches(const char* selector, const Document& document,
                      size_t element_index) {
    char compounds[8][64]{};
    char relations[8]{};
    size_t count = 0;
    const char* cursor = selector;
    char next_relation = 0;
    while (*cursor && count < 8) {
        while (ascii_space(*cursor)) ++cursor;
        const char* begin = cursor;
        int brackets = 0;
        while (*cursor) {
            if (*cursor == '[') ++brackets;
            else if (*cursor == ']' && brackets) --brackets;
            if (!brackets && (ascii_space(*cursor) || *cursor == '>' ||
                              *cursor == '+' || *cursor == '~')) break;
            ++cursor;
        }
        if (cursor > begin) {
            copy_trimmed(compounds[count], sizeof(compounds[count]), begin, cursor);
            relations[count] = count == 0 ? 0 : next_relation;
            ++count;
        }
        bool saw_space = false;
        while (ascii_space(*cursor)) { saw_space = true; ++cursor; }
        if (*cursor == '>' || *cursor == '+' || *cursor == '~') {
            next_relation = *cursor++;
            while (ascii_space(*cursor)) ++cursor;
        } else if (saw_space) {
            next_relation = ' ';
        } else if (*cursor) {
            return false;
        }
    }
    if (count == 0 || element_index >= document.count ||
        !simple_matches(compounds[count - 1], document.elements[element_index])) {
        return false;
    }
    int32_t current = static_cast<int32_t>(element_index);
    for (size_t part = count - 1; part != 0; --part) {
        const char relation = relations[part];
        if (relation == '+' || relation == '~') return false;
        int32_t parent = document.elements[current].parent;
        if (relation == '>') {
            if (parent < 0 ||
                !simple_matches(compounds[part - 1], document.elements[parent])) return false;
            current = parent;
            continue;
        }
        bool found = false;
        while (parent >= 0) {
            if (simple_matches(compounds[part - 1], document.elements[parent])) {
                current = parent;
                found = true;
                break;
            }
            parent = document.elements[parent].parent;
        }
        if (!found) return false;
    }
    return true;
}

bool root_selector(const char* selector) {
    while (ascii_space(*selector)) ++selector;
    return equal_ci(selector, ":root") || equal_ci(selector, "html") || equal_ci(selector, "body");
}

uint16_t selector_specificity(const char* selector) {
    uint16_t ids = 0;
    uint16_t classes = 0;
    uint16_t types = 0;
    bool may_start_type = true;
    for (const char* cursor = selector; *cursor; ++cursor) {
        if (*cursor == '#') { ++ids; may_start_type = false; }
        else if (*cursor == '.' || *cursor == '[' || *cursor == ':') {
            ++classes;
            may_start_type = false;
        } else if (*cursor == '>' || *cursor == '+' || *cursor == '~' ||
                   ascii_space(*cursor) || *cursor == ',') {
            may_start_type = true;
        } else if (may_start_type && *cursor != '*') {
            ++types;
            may_start_type = false;
        }
    }
    uint32_t value = static_cast<uint32_t>(ids) * 100u +
                     static_cast<uint32_t>(classes) * 10u + types;
    return static_cast<uint16_t>(value > 65535u ? 65535u : value);
}

void rebuild_root(Stylesheet& stylesheet) {
    Style root{};
    root.color = 0x000000;
    root.background = 0xffffff;
    root.font_px = 16;
    root.specified = Color | Background | FontSize;
    for (size_t i = 0; i < stylesheet.count; ++i)
        if (stylesheet.rules[i].max_viewport_width == 0 &&
            root_selector(stylesheet.rules[i].selector))
            apply(root, stylesheet.rules[i].style);
    stylesheet.root = root;
}

void add_rule(Stylesheet& stylesheet, const char* begin, const char* end,
              const Style& style, uint16_t max_viewport_width) {
    while (begin < end) {
        const char* comma = begin;
        int brackets = 0;
        while (comma < end) {
            if (*comma == '[' || *comma == '(') ++brackets;
            else if ((*comma == ']' || *comma == ')') && brackets) --brackets;
            else if (*comma == ',' && brackets == 0) break;
            ++comma;
        }
        if (stylesheet.count < kMaxRules) {
            Rule& rule = stylesheet.rules[stylesheet.count++];
            rule = {};
            copy_trimmed(rule.selector, sizeof(rule.selector), begin, comma);
            rule.style = style;
            rule.specificity = selector_specificity(rule.selector);
            rule.max_viewport_width = max_viewport_width;
        }
        begin = comma < end ? comma + 1 : end;
    }
}

void parse_range(Stylesheet& stylesheet, const char* begin, const char* end,
                 uint16_t max_viewport_width = 0) {
    const char* cursor = begin;
    while (cursor < end && stylesheet.count < kMaxRules) {
        while (cursor < end && ascii_space(*cursor)) ++cursor;
        if (cursor + 1 < end && cursor[0] == '/' && cursor[1] == '*') {
            cursor += 2;
            while (cursor + 1 < end && !(cursor[0] == '*' && cursor[1] == '/')) ++cursor;
            if (cursor + 1 < end) cursor += 2;
            continue;
        }
        const char* selector_begin = cursor;
        while (cursor < end && *cursor != '{') ++cursor;
        if (cursor >= end) break;
        const char* selector_end = cursor++;
        const char* body_begin = cursor;
        int depth = 1;
        while (cursor < end && depth) {
            if (cursor + 1 < end && cursor[0] == '/' && cursor[1] == '*') {
                cursor += 2;
                while (cursor + 1 < end && !(cursor[0] == '*' && cursor[1] == '/')) ++cursor;
                if (cursor + 1 < end) cursor += 2;
                continue;
            }
            if (*cursor == '{') ++depth;
            else if (*cursor == '}') --depth;
            ++cursor;
        }
        const char* body_end = depth == 0 ? cursor - 1 : end;
        const char* first = selector_begin;
        while (first < selector_end && ascii_space(*first)) ++first;
        if (first < selector_end && *first == '@') {
            if (starts_ci(first, "@media")) {
                uint16_t media_max = 0;
                for (const char* scan = first; scan < selector_end; ++scan) {
                    if (starts_ci(scan, "max-width")) {
                        while (scan < selector_end && *scan != ':') ++scan;
                        if (scan < selector_end) {
                            const int32_t parsed = parse_number(scan + 1, 0);
                            if (parsed > 0 && parsed <= 65535) media_max = static_cast<uint16_t>(parsed);
                        }
                        break;
                    }
                }
                uint16_t nested_max = max_viewport_width;
                if (media_max != 0 &&
                    (nested_max == 0 || media_max < nested_max))
                    nested_max = media_max;
                parse_range(stylesheet, body_begin, body_end, nested_max);
            } else if (starts_ci(first, "@supports") || starts_ci(first, "@layer")) {
                parse_range(stylesheet, body_begin, body_end, max_viewport_width);
            }
            continue;
        }
        Style style{};
        style.specified = 0;
        parse_declarations(style, body_begin, body_end);
        add_rule(stylesheet, selector_begin, selector_end, style, max_viewport_width);
    }
}

}  // namespace

void reset_stylesheet(Stylesheet& stylesheet) {
    stylesheet = {};
    rebuild_root(stylesheet);
}

void parse_css(Stylesheet& stylesheet, const uint8_t* bytes, size_t length) {
    if (bytes && length)
        parse_range(stylesheet, reinterpret_cast<const char*>(bytes),
                    reinterpret_cast<const char*>(bytes + length), 0);
    rebuild_root(stylesheet);
}

Style style_for(const Stylesheet& stylesheet, const Document& document,
                size_t element_index, int32_t viewport_width) {
    const Element& element = document.elements[element_index];
    Style style{};
    style.color = stylesheet.root.color;
    style.background = stylesheet.root.background;
    style.font_px = stylesheet.root.font_px;
    style.line_height = stylesheet.root.line_height;
    style.specified = stylesheet.root.specified & (Color | FontSize | LineHeight);
    switch (element.kind) {
        case ElementKind::Paragraph: style.margin_bottom = 8; break;
        case ElementKind::Heading1: style.font_px = 32; style.font_weight = 700; style.margin_top = 18; style.margin_bottom = 12; break;
        case ElementKind::Heading2: style.font_px = 24; style.font_weight = 700; style.margin_top = 16; style.margin_bottom = 10; break;
        case ElementKind::Heading3: style.font_px = 20; style.font_weight = 700; style.margin_top = 14; break;
        case ElementKind::Heading4:
        case ElementKind::Heading5:
        case ElementKind::Heading6: style.font_px = 16; style.font_weight = 700; style.margin_top = 12; break;
        case ElementKind::Link: style.color = 0x0000ee; style.underline = true; break;
        case ElementKind::Image: style.margin_top = style.margin_bottom = 6; break;
        case ElementKind::ListItem: style.margin_left = 18; style.margin_bottom = 3; break;
        case ElementKind::Preformatted: style.preserve_space = true; style.margin_top = style.margin_bottom = 8; break;
        case ElementKind::Code: break;
        case ElementKind::Quote: style.border_left = 4; style.border_color = 0x65737d; style.padding_left = 10; style.margin_left = 8; style.margin_top = style.margin_bottom = 8; break;
        case ElementKind::Button: style.background = 0xefefef; style.specified |= Background; style.padding_top = style.padding_bottom = 6; style.padding_left = style.padding_right = 10; style.border_top = style.border_right = style.border_bottom = style.border_left = 1; style.margin_top = style.margin_bottom = 4; style.align = TextAlign::Center; break;
        case ElementKind::Input:
            style.color = 0x000000;
            style.background = element.form_control == FormControl::Submit ? 0xefefef : 0xffffff;
            style.specified |= Color | Background | Width;
            style.padding_top = style.padding_bottom = 5;
            style.padding_left = style.padding_right = 7;
            style.border_top = style.border_right = style.border_bottom = style.border_left = 1;
            style.border_color = element.focused ? 0x1a73e8 : 0x767676;
            style.margin_top = style.margin_bottom = 4;
            style.width_percent = 0;
            style.width_px = element.form_control == FormControl::Submit
                ? static_cast<int32_t>((strlen(element.value[0] ? element.value : "Submit") + 2) * 8 + 16)
                : element.source_width != 0 ? element.source_width : 260;
            break;
        case ElementKind::HorizontalRule: style.margin_top = style.margin_bottom = 8; break;
        case ElementKind::TableCell: style.border_top = style.border_right = style.border_bottom = style.border_left = 1; style.padding_top = style.padding_bottom = 4; style.padding_left = style.padding_right = 6; break;
        default: break;
    }
    // Apply matching rules from least to most specific. Within one
    // specificity, source order wins because later patches are applied later.
    uint16_t previous_specificity = 0;
    size_t previous_index = 0;
    bool have_previous = false;
    for (size_t pass = 0; pass < stylesheet.count; ++pass) {
        size_t selected = stylesheet.count;
        for (size_t i = 0; i < stylesheet.count; ++i) {
            const Rule& candidate = stylesheet.rules[i];
            if ((have_previous &&
                 (candidate.specificity < previous_specificity ||
                  (candidate.specificity == previous_specificity &&
                   i <= previous_index))) ||
                (candidate.max_viewport_width != 0 &&
                 viewport_width > stylesheet.rules[i].max_viewport_width) ||
                !selector_matches(stylesheet.rules[i].selector, document, element_index)) continue;
            if (selected == stylesheet.count ||
                candidate.specificity < stylesheet.rules[selected].specificity ||
                (candidate.specificity == stylesheet.rules[selected].specificity &&
                 i < selected))
                selected = i;
        }
        if (selected == stylesheet.count) break;
        apply(style, stylesheet.rules[selected].style);
        previous_specificity = stylesheet.rules[selected].specificity;
        previous_index = selected;
        have_previous = true;
    }
    if (element.inline_style[0]) {
        Style inline_style{};
        inline_style.specified = 0;
        parse_declarations(inline_style, element.inline_style,
                           element.inline_style + strlen(element.inline_style));
        apply(style, inline_style);
    }
    if (element.hidden) style.hidden = true;
    return style;
}

}  // namespace graphical_browser::engine
