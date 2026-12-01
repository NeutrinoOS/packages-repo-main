#include "engine.hpp"

#include <string.h>

namespace graphical_browser::engine {

bool ascii_space(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f';
}

char ascii_lower(char ch) {
    return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch;
}

bool equal_ci(const char* left, const char* right) {
    while (*left && *right && ascii_lower(*left) == ascii_lower(*right)) {
        ++left;
        ++right;
    }
    return *left == 0 && *right == 0;
}

bool starts_ci(const char* text, const char* prefix) {
    while (*prefix && *text && ascii_lower(*text) == ascii_lower(*prefix)) {
        ++text;
        ++prefix;
    }
    return *prefix == 0;
}

void copy_trimmed(char* out, size_t capacity, const char* begin, const char* end) {
    if (capacity == 0) return;
    while (begin < end && ascii_space(*begin)) ++begin;
    while (end > begin && ascii_space(end[-1])) --end;
    size_t length = static_cast<size_t>(end - begin);
    if (length >= capacity) length = capacity - 1;
    memcpy(out, begin, length);
    out[length] = 0;
}

bool has_class(const char* classes, const char* wanted) {
    const size_t wanted_length = strlen(wanted);
    const char* cursor = classes;
    while (*cursor) {
        while (ascii_space(*cursor)) ++cursor;
        const char* start = cursor;
        while (*cursor && !ascii_space(*cursor)) ++cursor;
        if (static_cast<size_t>(cursor - start) == wanted_length) {
            bool same = true;
            for (size_t i = 0; i < wanted_length; ++i) {
                if (ascii_lower(start[i]) != ascii_lower(wanted[i])) {
                    same = false;
                    break;
                }
            }
            if (same) return true;
        }
    }
    return false;
}

namespace {

struct Frame {
    char tag[16]{};
    int32_t element = -1;
    uint16_t list_counter = 0;
};

bool range_equal_ci(const char* begin, size_t length, const char* value) {
    if (strlen(value) != length) return false;
    for (size_t i = 0; i < length; ++i) {
        if (ascii_lower(begin[i]) != ascii_lower(value[i])) return false;
    }
    return true;
}

void append_text(char* output, size_t capacity, const char* text, size_t length,
                 bool preserve_space);

bool attribute(const char* tag, const char* name, char* out, size_t capacity) {
    const char* cursor = tag;
    while (*cursor) {
        while (*cursor && (ascii_space(*cursor) || *cursor == '/')) ++cursor;
        const char* key = cursor;
        while (*cursor && !ascii_space(*cursor) && *cursor != '=' && *cursor != '>') ++cursor;
        const size_t key_length = static_cast<size_t>(cursor - key);
        while (ascii_space(*cursor)) ++cursor;
        const bool matches = range_equal_ci(key, key_length, name);
        if (*cursor != '=') {
            if (matches) {
                if (capacity) out[0] = 0;
                return true;
            }
            continue;
        }
        ++cursor;
        while (ascii_space(*cursor)) ++cursor;
        const char quote = (*cursor == '\'' || *cursor == '"') ? *cursor++ : 0;
        const char* value = cursor;
        while (*cursor && ((quote && *cursor != quote) ||
               (!quote && !ascii_space(*cursor) && *cursor != '>'))) ++cursor;
        if (matches) {
            while (value < cursor && ascii_space(*value)) ++value;
            while (cursor > value && ascii_space(cursor[-1])) --cursor;
            if (capacity) out[0] = 0;
            append_text(out, capacity, value, static_cast<size_t>(cursor - value), true);
            return true;
        }
        if (quote && *cursor == quote) ++cursor;
    }
    if (capacity) out[0] = 0;
    return false;
}

uint16_t parse_dimension(const char* value) {
    uint32_t result = 0;
    while (ascii_space(*value)) ++value;
    while (*value >= '0' && *value <= '9') {
        result = result * 10u + static_cast<uint32_t>(*value++ - '0');
        if (result > 65535u) return 65535u;
    }
    return static_cast<uint16_t>(result);
}

void append_raw(char* output, size_t capacity, const char* text, size_t length) {
    size_t used = strlen(output);
    if (used >= capacity) return;
    if (length > capacity - used - 1) length = capacity - used - 1;
    memcpy(output + used, text, length);
    output[used + length] = 0;
}

void append_codepoint(char* output, size_t capacity, uint32_t codepoint) {
    // The built-in font is ASCII. Preserve useful punctuation with an ASCII
    // equivalent and make unsupported Unicode explicit instead of corrupting
    // the byte stream.
    char value = '?';
    if (codepoint <= 0x7f) value = static_cast<char>(codepoint);
    else if (codepoint == 0xa0) value = ' ';
    else if (codepoint == 0x2013 || codepoint == 0x2014) value = '-';
    else if (codepoint == 0x2018 || codepoint == 0x2019) value = '\'';
    else if (codepoint == 0x201c || codepoint == 0x201d) value = '"';
    const size_t used = strlen(output);
    if (used + 1 < capacity) {
        output[used] = value;
        output[used + 1] = 0;
    }
}

void append_text(char* output, size_t capacity, const char* text, size_t length,
                 bool preserve_space) {
    size_t used = strlen(output);
    for (size_t i = 0; i < length && strlen(output) + 1 < capacity; ++i) {
        char ch = text[i];
        if (!preserve_space && ascii_space(ch)) {
            used = strlen(output);
            if (used != 0 && output[used - 1] != ' ' && output[used - 1] != '\n') {
                output[used++] = ' ';
                output[used] = 0;
            }
            continue;
        }
        if (ch != '&') {
            used = strlen(output);
            output[used] = ch;
            output[used + 1] = 0;
            continue;
        }
        size_t end = i + 1;
        while (end < length && end - i < 12 && text[end] != ';' &&
               !ascii_space(text[end])) ++end;
        if (end >= length || text[end] != ';') {
            append_codepoint(output, capacity, '&');
            continue;
        }
        const char* entity = text + i + 1;
        const size_t entity_length = end - i - 1;
        uint32_t codepoint = 0;
        bool known = true;
        if (range_equal_ci(entity, entity_length, "amp")) codepoint = '&';
        else if (range_equal_ci(entity, entity_length, "lt")) codepoint = '<';
        else if (range_equal_ci(entity, entity_length, "gt")) codepoint = '>';
        else if (range_equal_ci(entity, entity_length, "quot")) codepoint = '"';
        else if (range_equal_ci(entity, entity_length, "apos")) codepoint = '\'';
        else if (range_equal_ci(entity, entity_length, "nbsp")) codepoint = ' ';
        else if (range_equal_ci(entity, entity_length, "copy")) codepoint = 'C';
        else if (range_equal_ci(entity, entity_length, "ndash")) codepoint = '-';
        else if (range_equal_ci(entity, entity_length, "mdash")) codepoint = '-';
        else if (entity_length > 1 && entity[0] == '#') {
            size_t digit = 1;
            uint32_t base = 10;
            if (digit < entity_length && (entity[digit] == 'x' || entity[digit] == 'X')) {
                base = 16;
                ++digit;
            }
            if (digit == entity_length) known = false;
            for (; known && digit < entity_length; ++digit) {
                char value = ascii_lower(entity[digit]);
                uint32_t number = value >= '0' && value <= '9' ? value - '0' :
                                  value >= 'a' && value <= 'f' ? value - 'a' + 10 : 99;
                if (number >= base) known = false;
                else codepoint = codepoint * base + number;
            }
        } else known = false;
        if (known) {
            append_codepoint(output, capacity, codepoint);
            i = end;
        } else {
            append_codepoint(output, capacity, '&');
        }
    }
}

Element* add_element(Document& document, ElementKind kind, const char* tag) {
    if (document.count >= kMaxElements) return nullptr;
    Element& element = document.elements[document.count++];
    element = {};
    element.kind = kind;
    element.parent = -1;
    strlcpy(element.tag, tag, sizeof(element.tag));
    return &element;
}

bool is_void_tag(const char* tag) {
    return equal_ci(tag, "br") || equal_ci(tag, "hr") || equal_ci(tag, "img") ||
           equal_ci(tag, "input") || equal_ci(tag, "meta") || equal_ci(tag, "link") ||
           equal_ci(tag, "base") || equal_ci(tag, "source") || equal_ci(tag, "wbr");
}

ElementKind kind_for(const char* tag, bool& creates) {
    creates = true;
    if (equal_ci(tag, "h1")) return ElementKind::Heading1;
    if (equal_ci(tag, "h2")) return ElementKind::Heading2;
    if (equal_ci(tag, "h3")) return ElementKind::Heading3;
    if (equal_ci(tag, "h4")) return ElementKind::Heading4;
    if (equal_ci(tag, "h5")) return ElementKind::Heading5;
    if (equal_ci(tag, "h6")) return ElementKind::Heading6;
    if (equal_ci(tag, "a")) return ElementKind::Link;
    if (equal_ci(tag, "li") || equal_ci(tag, "dt") || equal_ci(tag, "dd"))
        return ElementKind::ListItem;
    if (equal_ci(tag, "pre")) return ElementKind::Preformatted;
    if (equal_ci(tag, "code")) return ElementKind::Code;
    if (equal_ci(tag, "blockquote")) return ElementKind::Quote;
    if (equal_ci(tag, "button")) return ElementKind::Button;
    if (equal_ci(tag, "form")) return ElementKind::Form;
    if (equal_ci(tag, "textarea")) return ElementKind::Input;
    if (equal_ci(tag, "td") || equal_ci(tag, "th")) return ElementKind::TableCell;
    if (equal_ci(tag, "p")) return ElementKind::Paragraph;
    if (equal_ci(tag, "div") || equal_ci(tag, "section") || equal_ci(tag, "article") ||
        equal_ci(tag, "main") || equal_ci(tag, "nav") || equal_ci(tag, "header") ||
        equal_ci(tag, "footer") || equal_ci(tag, "aside") || equal_ci(tag, "summary") ||
        equal_ci(tag, "figcaption") || equal_ci(tag, "ul") || equal_ci(tag, "ol"))
        return ElementKind::Container;
    creates = false;
    return ElementKind::Paragraph;
}

int32_t nearest_element(Frame* stack, size_t depth) {
    while (depth) {
        --depth;
        if (stack[depth].element >= 0) return stack[depth].element;
    }
    return -1;
}

void finish_inline_text(Document& document, int32_t index) {
    if (index < 0 || static_cast<size_t>(index) >= document.count) return;
    Element& inline_element = document.elements[index];
    if ((inline_element.kind != ElementKind::Link &&
         inline_element.kind != ElementKind::Code) ||
        inline_element.parent < 0 || inline_element.inline_text) return;
    Element& parent = document.elements[inline_element.parent];
    const size_t before = strlen(parent.text);
    append_text(parent.text, sizeof(parent.text), inline_element.text,
                strlen(inline_element.text),
                inline_element.kind == ElementKind::Code);
    const size_t after = strlen(parent.text);
    inline_element.text_offset = static_cast<uint16_t>(before);
    inline_element.text_length = static_cast<uint16_t>(after - before);
    inline_element.inline_text = inline_element.text_length != 0;
}

bool in_tag(Frame* stack, size_t depth, const char* tag) {
    while (depth) {
        if (equal_ci(stack[--depth].tag, tag)) return true;
    }
    return false;
}

}  // namespace

void parse_html(const uint8_t* bytes, size_t length, Document& document) {
    document = {};
    strlcpy(document.title, "Neutrino Browser", sizeof(document.title));
    Frame stack[40]{};
    size_t depth = 0;
    bool in_script = false;
    bool in_style = false;
    bool in_title = false;
    size_t offset = 0;

    while (offset < length) {
        if (bytes[offset] != '<') {
            const size_t begin = offset;
            while (offset < length && bytes[offset] != '<') ++offset;
            const char* text = reinterpret_cast<const char*>(bytes + begin);
            if (in_style) append_raw(document.embedded_css, sizeof(document.embedded_css),
                                     text, offset - begin);
            else if (in_title) append_text(document.title, sizeof(document.title),
                                           text, offset - begin, false);
            else if (!in_script) {
                int32_t index = nearest_element(stack, depth);
                if (index >= 0) {
                    Element& element = document.elements[index];
                    char* destination = element.kind == ElementKind::Input &&
                        (element.form_control == FormControl::Text ||
                         element.form_control == FormControl::Password)
                        ? element.value : element.text;
                    const size_t capacity = destination == element.value
                        ? sizeof(element.value) : sizeof(element.text);
                    append_text(destination, capacity, text, offset - begin,
                                element.kind == ElementKind::Preformatted ||
                                element.kind == ElementKind::Code ||
                                in_tag(stack, depth, "pre"));
                }
            }
            continue;
        }

        const size_t begin = ++offset;
        bool quoted = false;
        char quote = 0;
        while (offset < length) {
            const char ch = static_cast<char>(bytes[offset]);
            if (!quoted && (ch == '\'' || ch == '"')) { quoted = true; quote = ch; }
            else if (quoted && ch == quote) quoted = false;
            else if (!quoted && ch == '>') break;
            ++offset;
        }
        const size_t end = offset;
        if (offset < length) ++offset;
        char raw[768]{};
        copy_trimmed(raw, sizeof(raw), reinterpret_cast<const char*>(bytes + begin),
                     reinterpret_cast<const char*>(bytes + end));
        if (starts_ci(raw, "!--") || raw[0] == '!') continue;

        char* cursor = raw;
        const bool closing = *cursor == '/';
        if (closing) ++cursor;
        while (ascii_space(*cursor)) ++cursor;
        char tag[16]{};
        size_t tag_length = 0;
        while (*cursor && !ascii_space(*cursor) && *cursor != '/' &&
               tag_length + 1 < sizeof(tag)) tag[tag_length++] = ascii_lower(*cursor++);
        tag[tag_length] = 0;
        if (tag[0] == 0) continue;

        if (closing) {
            if (equal_ci(tag, "script")) in_script = false;
            if (equal_ci(tag, "style")) in_style = false;
            if (equal_ci(tag, "title")) in_title = false;
            for (size_t i = depth; i != 0; --i) {
                if (equal_ci(stack[i - 1].tag, tag)) {
                    if (equal_ci(tag, "a") || equal_ci(tag, "code"))
                        finish_inline_text(document, stack[i - 1].element);
                    depth = i - 1;
                    break;
                }
            }
            continue;
        }

        if (equal_ci(tag, "script")) in_script = true;
        if (equal_ci(tag, "style")) in_style = true;
        if (equal_ci(tag, "title")) {
            in_title = true;
            document.title[0] = 0;
        }
        if (in_script || in_style || in_title) {
            if (depth < sizeof(stack) / sizeof(stack[0])) {
                strlcpy(stack[depth].tag, tag, sizeof(stack[depth].tag));
                stack[depth++].element = -1;
            }
            continue;
        }

        if (equal_ci(tag, "link")) {
            char rel[48]{};
            char href[512]{};
            if (document.stylesheet_count < kMaxStylesheets &&
                attribute(cursor, "rel", rel, sizeof(rel)) && has_class(rel, "stylesheet") &&
                attribute(cursor, "href", href, sizeof(href))) {
                strlcpy(document.stylesheets[document.stylesheet_count++], href,
                        sizeof(document.stylesheets[0]));
            }
            continue;
        }
        if (equal_ci(tag, "br")) {
            int32_t index = nearest_element(stack, depth);
            if (index >= 0) append_raw(document.elements[index].text,
                                       sizeof(document.elements[index].text), "\n", 1);
            continue;
        }
        if (equal_ci(tag, "hr")) {
            Element* rule = add_element(document, ElementKind::HorizontalRule, "hr");
            if (rule) rule->parent = static_cast<int16_t>(nearest_element(stack, depth));
            continue;
        }
        if (equal_ci(tag, "input")) {
            char type[32]{};
            int32_t index = nearest_element(stack, depth);
            const bool has_type = attribute(cursor, "type", type, sizeof(type));
            if (index >= 0 && has_type && equal_ci(type, "checkbox")) {
                document.elements[index].checkbox = true;
                char checked[2]{};
                document.elements[index].checked =
                    attribute(cursor, "checked", checked, sizeof(checked));
            } else {
                Element* input = add_element(document, ElementKind::Input, "input");
                if (input) {
                    input->parent = static_cast<int16_t>(index);
                    input->form_control = has_type && equal_ci(type, "hidden")
                        ? FormControl::Hidden
                        : has_type && (equal_ci(type, "submit") || equal_ci(type, "button"))
                            ? FormControl::Submit
                            : has_type && equal_ci(type, "password")
                                ? FormControl::Password : FormControl::Text;
                    input->hidden = input->form_control == FormControl::Hidden;
                    (void)attribute(cursor, "name", input->name, sizeof(input->name));
                    (void)attribute(cursor, "value", input->value, sizeof(input->value));
                    (void)attribute(cursor, "placeholder", input->placeholder,
                                    sizeof(input->placeholder));
                    (void)attribute(cursor, "class", input->classes, sizeof(input->classes));
                    (void)attribute(cursor, "id", input->id, sizeof(input->id));
                    (void)attribute(cursor, "style", input->inline_style,
                                    sizeof(input->inline_style));
                    char size[24]{};
                    if (input->form_control != FormControl::Submit &&
                        attribute(cursor, "size", size, sizeof(size))) {
                        const uint16_t columns = parse_dimension(size);
                        if (columns != 0 && columns < 512)
                            input->source_width = static_cast<uint16_t>(columns * 8 + 18);
                    }
                }
            }
            continue;
        }
        if (equal_ci(tag, "img")) {
            char source[512]{}, alt[256]{};
            (void)attribute(cursor, "src", source, sizeof(source));
            (void)attribute(cursor, "alt", alt, sizeof(alt));
            int32_t parent = nearest_element(stack, depth);
            if (parent >= 0 && document.elements[parent].checkbox) {
                strlcpy(document.elements[parent].target, source,
                        sizeof(document.elements[parent].target));
            } else {
                Element* image = add_element(document, ElementKind::Image, "img");
                if (image) {
                    image->parent = static_cast<int16_t>(parent);
                    strlcpy(image->target, source, sizeof(image->target));
                    strlcpy(image->text, alt[0] ? alt : "Image", sizeof(image->text));
                    (void)attribute(cursor, "class", image->classes, sizeof(image->classes));
                    (void)attribute(cursor, "id", image->id, sizeof(image->id));
                    (void)attribute(cursor, "style", image->inline_style,
                                    sizeof(image->inline_style));
                    char dimension[24]{};
                    if (attribute(cursor, "width", dimension, sizeof(dimension)))
                        image->source_width = parse_dimension(dimension);
                    if (attribute(cursor, "height", dimension, sizeof(dimension)))
                        image->source_height = parse_dimension(dimension);
                }
            }
            continue;
        }

        bool creates = false;
        ElementKind kind = kind_for(tag, creates);
        int32_t element_index = nearest_element(stack, depth);
        if (creates) {
            Element* element = add_element(document, kind, tag);
            if (element) {
                element_index = static_cast<int32_t>(document.count - 1);
                element->parent = static_cast<int16_t>(nearest_element(stack, depth));
                (void)attribute(cursor, "class", element->classes, sizeof(element->classes));
                (void)attribute(cursor, "id", element->id, sizeof(element->id));
                (void)attribute(cursor, "style", element->inline_style,
                                sizeof(element->inline_style));
                char hidden[2]{};
                element->hidden = attribute(cursor, "hidden", hidden, sizeof(hidden));
                if (kind == ElementKind::Link)
                    (void)attribute(cursor, "href", element->target, sizeof(element->target));
                if (kind == ElementKind::Form) {
                    (void)attribute(cursor, "action", element->target, sizeof(element->target));
                    char method[16]{};
                    element->form_post = attribute(cursor, "method", method, sizeof(method)) &&
                                         equal_ci(method, "post");
                }
                if (kind == ElementKind::Input) {
                    element->form_control = FormControl::Text;
                    (void)attribute(cursor, "name", element->name, sizeof(element->name));
                    (void)attribute(cursor, "placeholder", element->placeholder,
                                    sizeof(element->placeholder));
                }
                if (kind == ElementKind::Button) {
                    char value[256]{};
                    if (attribute(cursor, "value", value, sizeof(value)))
                        strlcpy(element->text, value, sizeof(element->text));
                }
                if (kind == ElementKind::ListItem) {
                    for (size_t i = depth; i != 0; --i) {
                        if (equal_ci(stack[i - 1].tag, "ol")) {
                            element->ordered = true;
                            element->list_index = ++stack[i - 1].list_counter;
                            break;
                        }
                        if (equal_ci(stack[i - 1].tag, "ul")) break;
                    }
                }
            }
        }

        if (!is_void_tag(tag) && depth < sizeof(stack) / sizeof(stack[0])) {
            Frame& frame = stack[depth++];
            frame = {};
            strlcpy(frame.tag, tag, sizeof(frame.tag));
            frame.element = element_index;
        }
    }
}

}  // namespace graphical_browser::engine
