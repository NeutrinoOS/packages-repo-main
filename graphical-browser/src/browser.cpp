#include <stddef.h>
#include <stdint.h>
#include <string.h>
// The freestanding syscall shim has a raw getcwd helper with a different
// return type from POSIX. pthread.h includes unistd.h, so keep that unrelated
// declaration out of this translation unit.
#define getcwd newlib_declared_getcwd
#include <pthread.h>
#undef getcwd
#include <time.h>

#include "descriptors.hpp"
#include "keyboard_scancode.hpp"
#include "ui.hpp"
#include "window.hpp"
#include "engine.hpp"
#include "../crt/syscall.hpp"
#include "../desktop_protocol.hpp"

// Reuse the existing, certificate-verifying HTTP/TLS transport.  The textual
// browser keeps this deliberately freestanding transport in one translation
// unit; renaming its entry point lets this graphical frontend share it without
// introducing a second TLS implementation.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define main neutrino_text_browser_entry
#include "../../network-tools/src/browse.cpp"
#undef main
#pragma GCC diagnostic pop

namespace graphical_browser {

constexpr uint32_t kInitialWidth = 900;
constexpr uint32_t kInitialHeight = 650;
constexpr uint32_t kToolbarHeight = 44;
constexpr uint32_t kStatusHeight = 22;
constexpr size_t kMaxResourceBytes = 4 * 1024 * 1024;

neutrino::ui::Window g_window;
uint32_t* g_pixels = nullptr;
uint32_t g_width = kInitialWidth;
uint32_t g_height = kInitialHeight;
bool g_running = true;
bool g_editing = false;
int16_t g_focused_input = -1;
char g_url[512] = "https://fartshots.org";
char g_edit_url[512]{};
char g_status[96] = "Ready";
char g_fetch_error[96] = "Could not load page";
engine::Document g_document{};
engine::Stylesheet g_styles{};
engine::Hit g_hits[engine::kMaxHits]{};
size_t g_hit_count = 0;
int32_t g_scroll = 0;
int32_t g_document_height = 0;
int32_t g_maximum_scroll = 0;
engine::ImageCache g_images{};

struct ImageJob {
    char url[512]{};
    uint32_t generation = 0;
    int16_t image_index = -1;
};

struct ImageResult {
    engine::Image image{};
    uint32_t generation = 0;
    int16_t image_index = -1;
    bool success = false;
    bool occupied = false;
};

pthread_t g_image_thread{};
pthread_mutex_t g_image_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_image_condition = PTHREAD_COND_INITIALIZER;
ImageJob g_image_jobs[engine::kMaxImages]{};
size_t g_image_job_head = 0;
size_t g_image_job_count = 0;
ImageResult g_image_result{};
uint32_t g_image_generation = 1;
size_t g_image_jobs_total = 0;
size_t g_image_jobs_finished = 0;
bool g_image_worker_started = false;
bool g_image_worker_stop = false;

void set_fetch_error(char* error, size_t capacity, const char* message, int code = 0) {
    strlcpy(error, message, capacity);
    if (code == 0) return;
    size_t used = strlen(error);
    if (used + 4 >= capacity) return;
    error[used++] = ' ';
    error[used++] = '(';
    char digits[12]{};
    size_t count = 0;
    uint32_t value = code < 0 ? static_cast<uint32_t>(-code) : static_cast<uint32_t>(code);
    do {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value && count < sizeof(digits));
    if (code < 0 && used + 1 < capacity) error[used++] = '-';
    while (count && used + 2 < capacity) error[used++] = digits[--count];
    if (used + 1 < capacity) error[used++] = ')';
    error[used] = 0;
}

void render(bool present = true) {
    neutrino::ui::Canvas canvas(g_pixels, g_width, g_height);
    canvas.fill({0, 0, static_cast<int32_t>(g_width), static_cast<int32_t>(g_height)},
                g_styles.root.background);
    canvas.fill({0, 0, static_cast<int32_t>(g_width), static_cast<int32_t>(kToolbarHeight)}, 0x20262d);
    canvas.fill({10, 8, static_cast<int32_t>(g_width) - 20, 28}, g_editing ? 0xffffff : 0xe8eef2);
    canvas.frame({10, 8, static_cast<int32_t>(g_width) - 20, 28}, g_editing ? 0x44b7d7 : 0x65737d);
    const char* shown = g_editing ? g_edit_url : g_url;
    canvas.text(18, 18, shown, 0x17232c);
    canvas.fill({0, static_cast<int32_t>(g_height - kStatusHeight), static_cast<int32_t>(g_width), static_cast<int32_t>(kStatusHeight)}, 0x20262d);
    canvas.text(8, static_cast<int32_t>(g_height - 15), g_status, 0xd7e2e8);
    const neutrino::ui::Rect viewport{
        0, static_cast<int32_t>(kToolbarHeight), static_cast<int32_t>(g_width),
        static_cast<int32_t>(g_height - kToolbarHeight - kStatusHeight)};
    engine::RenderMetrics metrics = engine::render_content(
        canvas, g_pixels, g_width, g_height, viewport, g_scroll, g_document, g_styles,
        g_images, g_hits, engine::kMaxHits);
    g_hit_count = metrics.hit_count;
    g_document_height = metrics.document_height;
    g_maximum_scroll = metrics.maximum_scroll;
    int32_t previous_scroll = g_scroll;
    if (g_scroll > g_maximum_scroll) g_scroll = g_maximum_scroll;
    if (g_scroll != previous_scroll) { render(present); return; }
    if (present)
        (void)g_window.present({0, 0, static_cast<int32_t>(g_width), static_cast<int32_t>(g_height)});
}

bool absolute_url(const char* relative, char* output, size_t capacity) {
    Url base{};
    return userspace::http::parse_url(g_url, base, userspace::http::UrlParseMode::DefaultHttps) &&
           userspace::http::build_redirect_url(base, relative, output, capacity);
}

bool fetch_binary(const char* initial_url, Buffer& body, char* final_url,
                  size_t capacity, char* error, size_t error_capacity);

bool fetch(const char* url, Buffer& body, char* final_url, size_t final_capacity) {
    return fetch_binary(url, body, final_url, final_capacity,
                        g_fetch_error, sizeof(g_fetch_error));
}

bool read_binary_body(Stream& stream, const HttpResponseMeta& meta, Buffer& body) {
    buffer_clear(body);
    if (meta.have_content_length && meta.content_length > kMaxResourceBytes) return false;
    if (meta.chunked) {
        char line[128]{};
        for (;;) {
            if (!stream_read_line(stream, line, sizeof(line))) return false;
            size_t chunk = 0;
            if (!userspace::http::parse_hex_size(line, chunk)) return false;
            if (chunk == 0) {
                while (stream_read_line(stream, line, sizeof(line)) && line[0]) {}
                return true;
            }
            if (chunk > kMaxResourceBytes - body.size ||
                !read_chunk_to_buffer(stream, body, chunk)) return false;
        }
    }
    uint8_t bytes[kIoBufferSize];
    size_t remaining = meta.have_content_length ? meta.content_length : static_cast<size_t>(-1);
    while (remaining != 0) {
        size_t wanted = sizeof(bytes);
        if (meta.have_content_length && wanted > remaining) wanted = remaining;
        int count = stream_read(stream, bytes, wanted);
        if (count <= 0) return !meta.have_content_length;
        if (static_cast<size_t>(count) > kMaxResourceBytes - body.size) return false;
        if (!buffer_append(body, bytes, static_cast<size_t>(count))) return false;
        if (meta.have_content_length) remaining -= static_cast<size_t>(count);
    }
    return true;
}

bool fetch_binary(const char* initial_url, Buffer& body, char* final_url, size_t capacity,
                  char* error, size_t error_capacity) {
    set_fetch_error(error, error_capacity, "Could not load page");
    char current[512]{};
    strlcpy(current, initial_url, sizeof(current));
    for (uint32_t redirect = 0; redirect <= kMaxRedirects; ++redirect) {
        Url url{};
        if (!userspace::http::parse_url(current, url,
                userspace::http::UrlParseMode::DefaultHttps)) {
            set_fetch_error(error, error_capacity, "Invalid URL");
            return false;
        }
        TcpConnection tcp{};
        auto* stream = static_cast<Stream*>(
            map_anonymous(sizeof(Stream), MAP_WRITE));
        if (stream == nullptr) {
            set_fetch_error(error, error_capacity, "Out of memory");
            return false;
        }
        stream->tcp = &tcp;
        stream->tls = url.scheme == Scheme::Https;
        if (!stream_connect(*stream, url)) {
            set_fetch_error(error, error_capacity, "DNS/TCP/TLS setup failed");
            stream_close(*stream);
            unmap(stream, sizeof(Stream));
            return false;
        }
        if (!send_http_request(*stream, url)) {
            set_fetch_error(error, error_capacity, "TLS/request failed",
                stream->tls ? br_ssl_engine_last_error(&stream->ssl_client.eng) : 0);
            stream_close(*stream);
            unmap(stream, sizeof(Stream));
            return false;
        }
        HttpResponseMeta meta{};
        if (!read_response_headers(*stream, meta)) {
            set_fetch_error(error, error_capacity, "Response headers failed",
                stream->tls ? br_ssl_engine_last_error(&stream->ssl_client.eng) : 0);
            stream_close(*stream);
            unmap(stream, sizeof(Stream));
            return false;
        }
        if (is_redirect_status(meta.status_code) && meta.location[0]) {
            char next[512]{};
            if (!userspace::http::build_redirect_url(url, meta.location, next, sizeof(next))) {
                set_fetch_error(error, error_capacity, "Invalid redirect URL");
                stream_close(*stream);
                unmap(stream, sizeof(Stream));
                return false;
            }
            stream_close(*stream);
            unmap(stream, sizeof(Stream));
            strlcpy(current, next, sizeof(current));
            continue;
        }
        bool ok = meta.status_code >= 200 && meta.status_code < 400 &&
                  read_binary_body(*stream, meta, body);
        if (!ok) {
            if (meta.status_code < 200 || meta.status_code >= 400)
                set_fetch_error(error, error_capacity, "HTTP request failed", meta.status_code);
            else
                set_fetch_error(error, error_capacity, "Response body failed",
                    stream->tls ? br_ssl_engine_last_error(&stream->ssl_client.eng) : 0);
        }
        stream_close(*stream);
        unmap(stream, sizeof(Stream));
        if (ok) strlcpy(final_url, current, capacity);
        return ok;
    }
    set_fetch_error(error, error_capacity, "Too many redirects");
    return false;
}

uint64_t monotonic_ms() {
    timespec now{};
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return static_cast<uint64_t>(now.tv_sec) * 1000 +
           static_cast<uint64_t>(now.tv_nsec) / 1000000;
}

void* image_worker(void*) {
    for (;;) {
        pthread_mutex_lock(&g_image_mutex);
        while (g_image_job_count == 0 && !g_image_worker_stop)
            pthread_cond_wait(&g_image_condition, &g_image_mutex);
        if (g_image_worker_stop) {
            pthread_mutex_unlock(&g_image_mutex);
            return nullptr;
        }
        const ImageJob job = g_image_jobs[g_image_job_head];
        g_image_job_head = (g_image_job_head + 1) % engine::kMaxImages;
        --g_image_job_count;
        pthread_mutex_unlock(&g_image_mutex);

        Buffer bytes{};
        char final_url[512]{};
        char error[96]{};
        engine::Image decoded{};
        const bool success = fetch_binary(job.url, bytes, final_url, sizeof(final_url),
                                          error, sizeof(error)) &&
                             engine::decode_image(bytes.data, bytes.size, decoded);
        if (bytes.data != nullptr) unmap(bytes.data, bytes.capacity);
        if (!success) engine::release_image(decoded);

        pthread_mutex_lock(&g_image_mutex);
        while (g_image_result.occupied && !g_image_worker_stop)
            pthread_cond_wait(&g_image_condition, &g_image_mutex);
        if (g_image_worker_stop) {
            pthread_mutex_unlock(&g_image_mutex);
            engine::release_image(decoded);
            return nullptr;
        }
        g_image_result.image = decoded;
        g_image_result.generation = job.generation;
        g_image_result.image_index = job.image_index;
        g_image_result.success = success;
        g_image_result.occupied = true;
        pthread_mutex_unlock(&g_image_mutex);
    }
}

void cancel_image_jobs() {
    pthread_mutex_lock(&g_image_mutex);
    ++g_image_generation;
    if (g_image_generation == 0) ++g_image_generation;
    g_image_job_head = 0;
    g_image_job_count = 0;
    g_image_jobs_total = 0;
    g_image_jobs_finished = 0;
    pthread_cond_broadcast(&g_image_condition);
    pthread_mutex_unlock(&g_image_mutex);
}

bool queue_image(const char* relative, size_t element_index) {
    if (element_index >= g_document.count) return false;
    char url[512]{};
    if (!absolute_url(relative, url, sizeof(url))) return false;
    for (size_t index = 0; index < g_images.count; ++index) {
        if (strcmp(url, g_images.images[index].url) == 0) {
            g_document.elements[element_index].image_index = static_cast<int16_t>(index);
            return true;
        }
    }
    if (!g_image_worker_started || g_images.count >= engine::kMaxImages) return false;

    const size_t index = g_images.count++;
    strlcpy(g_images.images[index].url, url, sizeof(g_images.images[index].url));
    g_document.elements[element_index].image_index = static_cast<int16_t>(index);

    pthread_mutex_lock(&g_image_mutex);
    if (g_image_job_count >= engine::kMaxImages) {
        pthread_mutex_unlock(&g_image_mutex);
        g_document.elements[element_index].image_index = -1;
        g_images.images[index] = {};
        --g_images.count;
        return false;
    }
    const size_t tail = (g_image_job_head + g_image_job_count) % engine::kMaxImages;
    strlcpy(g_image_jobs[tail].url, url, sizeof(g_image_jobs[tail].url));
    g_image_jobs[tail].generation = g_image_generation;
    g_image_jobs[tail].image_index = static_cast<int16_t>(index);
    ++g_image_job_count;
    ++g_image_jobs_total;
    pthread_cond_signal(&g_image_condition);
    pthread_mutex_unlock(&g_image_mutex);
    return true;
}

bool collect_image_results() {
    bool changed = false;
    for (;;) {
        ImageResult result{};
        pthread_mutex_lock(&g_image_mutex);
        if (!g_image_result.occupied) {
            pthread_mutex_unlock(&g_image_mutex);
            break;
        }
        result = g_image_result;
        g_image_result = {};
        pthread_cond_signal(&g_image_condition);
        pthread_mutex_unlock(&g_image_mutex);

        if (result.generation != g_image_generation || result.image_index < 0 ||
            static_cast<size_t>(result.image_index) >= g_images.count) {
            engine::release_image(result.image);
            continue;
        }

        engine::Image& cached = g_images.images[result.image_index];
        if (result.success && result.image.allocation <=
                engine::kMaxDecodedImageBytes - g_images.allocated) {
            char url[sizeof(cached.url)]{};
            strlcpy(url, cached.url, sizeof(url));
            cached = result.image;
            strlcpy(cached.url, url, sizeof(cached.url));
            engine::start_image_animation(cached, monotonic_ms());
            g_images.allocated += cached.allocation;
        } else {
            engine::release_image(result.image);
        }
        ++g_image_jobs_finished;
        if (g_image_jobs_finished >= g_image_jobs_total)
            strlcpy(g_status, g_document.title, sizeof(g_status));
        changed = true;
    }
    return changed;
}

bool load_page(const char* requested) {
    cancel_image_jobs();
    g_focused_input = -1;
    strlcpy(g_status, "Loading...", sizeof(g_status));
    render();
    Buffer html{};
    char final_url[512]{};
    if (!fetch(requested, html, final_url, sizeof(final_url))) {
        strlcpy(g_status, g_fetch_error, sizeof(g_status));
        if (html.data != nullptr) unmap(html.data, html.capacity);
        return false;
    }
    strlcpy(g_url, final_url, sizeof(g_url));
    (void)collect_image_results();
    engine::reset_image_cache(g_images);
    engine::parse_html(html.data, html.size, g_document);
    buffer_clear(html);
    engine::reset_stylesheet(g_styles);
    if (g_document.embedded_css[0])
        engine::parse_css(g_styles,
                          reinterpret_cast<const uint8_t*>(g_document.embedded_css),
                          strlen(g_document.embedded_css));
    for (size_t index = 0; index < g_document.stylesheet_count; ++index) {
        char css_url[512]{};
        if (absolute_url(g_document.stylesheets[index], css_url, sizeof(css_url))) {
            Buffer css{}; char css_final[512]{};
            if (fetch(css_url, css, css_final, sizeof(css_final)))
                engine::parse_css(g_styles, css.data, css.size);
            if (css.data != nullptr) unmap(css.data, css.capacity);
        }
    }
    if (html.data != nullptr) unmap(html.data, html.capacity);
    g_scroll = 0;
    for (size_t i = 0; i < g_document.count; ++i) {
        if (g_document.elements[i].kind == engine::ElementKind::Image &&
            g_document.elements[i].target[0])
            (void)queue_image(g_document.elements[i].target, i);
    }
    if (g_image_jobs_total != 0)
        strlcpy(g_status, "Loading images...", sizeof(g_status));
    else
        strlcpy(g_status, g_document.title, sizeof(g_status));
    return true;
}

bool descendant_of(size_t element_index, size_t ancestor_index) {
    int32_t parent = g_document.elements[element_index].parent;
    while (parent >= 0) {
        if (static_cast<size_t>(parent) == ancestor_index) return true;
        parent = g_document.elements[parent].parent;
    }
    return false;
}

bool append_query_character(char* output, size_t capacity, char value) {
    const size_t length = strlen(output);
    if (length + 1 >= capacity) return false;
    output[length] = value;
    output[length + 1] = 0;
    return true;
}

bool append_query_value(char* output, size_t capacity, const char* value) {
    static constexpr char digits[] = "0123456789ABCDEF";
    while (*value) {
        const uint8_t byte = static_cast<uint8_t>(*value++);
        const bool unreserved = (byte >= 'a' && byte <= 'z') ||
                                (byte >= 'A' && byte <= 'Z') ||
                                (byte >= '0' && byte <= '9') ||
                                byte == '-' || byte == '_' || byte == '.' || byte == '~';
        if (unreserved) {
            if (!append_query_character(output, capacity, static_cast<char>(byte))) return false;
        } else if (byte == ' ') {
            if (!append_query_character(output, capacity, '+')) return false;
        } else {
            if (strlen(output) + 3 >= capacity) return false;
            if (!append_query_character(output, capacity, '%') ||
                !append_query_character(output, capacity, digits[byte >> 4]) ||
                !append_query_character(output, capacity, digits[byte & 15])) return false;
        }
    }
    return true;
}

void focus_input(size_t element_index) {
    if (g_focused_input >= 0 &&
        static_cast<size_t>(g_focused_input) < g_document.count)
        g_document.elements[g_focused_input].focused = false;
    g_focused_input = -1;
    if (element_index >= g_document.count) return;
    engine::Element& element = g_document.elements[element_index];
    if (element.kind != engine::ElementKind::Input ||
        (element.form_control != engine::FormControl::Text &&
         element.form_control != engine::FormControl::Password)) return;
    element.focused = true;
    g_focused_input = static_cast<int16_t>(element_index);
    g_editing = false;
    strlcpy(g_status, "Editing form field", sizeof(g_status));
}

void submit_form(size_t control_index) {
    if (control_index >= g_document.count) return;
    int32_t form_index = g_document.elements[control_index].parent;
    while (form_index >= 0 &&
           g_document.elements[form_index].kind != engine::ElementKind::Form)
        form_index = g_document.elements[form_index].parent;
    if (form_index < 0) return;
    const engine::Element& form = g_document.elements[form_index];
    if (form.form_post) {
        strlcpy(g_status, "POST forms are not supported", sizeof(g_status));
        render();
        return;
    }

    char destination[512]{};
    const char* action = form.target[0] ? form.target : g_url;
    if (!absolute_url(action, destination, sizeof(destination))) {
        strlcpy(g_status, "Invalid form action", sizeof(g_status));
        render();
        return;
    }
    bool have_parameter = false;
    for (const char* cursor = destination; *cursor; ++cursor)
        if (*cursor == '?') have_parameter = true;
    for (size_t index = 0; index < g_document.count; ++index) {
        const engine::Element& element = g_document.elements[index];
        if (element.kind != engine::ElementKind::Input || element.name[0] == 0 ||
            !descendant_of(index, static_cast<size_t>(form_index)) ||
            (element.form_control == engine::FormControl::Submit && index != control_index))
            continue;
        if (!append_query_character(destination, sizeof(destination),
                                    have_parameter ? '&' : '?') ||
            !append_query_value(destination, sizeof(destination), element.name) ||
            !append_query_character(destination, sizeof(destination), '=') ||
            !append_query_value(destination, sizeof(destination), element.value)) {
            strlcpy(g_status, "Form query is too long", sizeof(g_status));
            render();
            return;
        }
        have_parameter = true;
    }
    if (load_page(destination)) render();
    else render();
}

void activate(size_t element_index, bool spoiler) {
    if (element_index >= g_document.count) return;
    engine::Element& element = g_document.elements[element_index];
    if (element.kind == engine::ElementKind::Input) {
        if (element.form_control == engine::FormControl::Submit)
            submit_form(element_index);
        else {
            focus_input(element_index);
            render();
        }
        return;
    }
    if (spoiler) {
        element.checked = !element.checked;
        if (element.checked && element.target[0]) {
            (void)queue_image(element.target, element_index);
            if (g_image_jobs_finished < g_image_jobs_total)
                strlcpy(g_status, "Loading images...", sizeof(g_status));
        }
        render(); return;
    }
    if (element.target[0]) {
        char next[512]{};
        if (absolute_url(element.target, next, sizeof(next)) && load_page(next)) render();
        else render();
    }
}

void handle_pointer(const desktop_protocol::PointerMessage& pointer) {
    const int8_t wheel = desktop_protocol::pointer_wheel(pointer.flags);
    if (wheel != 0) {
        // PS/2 reports positive deltas for wheel-down and negative deltas for
        // wheel-up. Move approximately three text lines per detent.
        g_scroll += static_cast<int32_t>(wheel) * 48;
        if (g_scroll < 0) g_scroll = 0;
        if (g_scroll > g_maximum_scroll) g_scroll = g_maximum_scroll;
        render();
        return;
    }
    if ((pointer.flags & desktop_protocol::kPointerPressed) == 0) return;
    if (pointer.y < static_cast<int32_t>(kToolbarHeight)) {
        focus_input(g_document.count);
        g_editing = true; strlcpy(g_edit_url, g_url, sizeof(g_edit_url)); render(); return;
    }
    for (size_t i = g_hit_count; i != 0; --i) {
        if (neutrino::ui::contains(g_hits[i - 1].rect, pointer.x, pointer.y)) {
            activate(g_hits[i - 1].element, g_hits[i - 1].spoiler); return;
        }
    }
}

void handle_keyboard(const desktop_protocol::KeyboardMessage& message) {
    if ((message.flags & descriptor_defs::kKeyboardFlagPressed) == 0) return;
    if ((message.mods & descriptor_defs::kKeyboardModCtrl) != 0 && message.scancode == 0x26) {
        focus_input(g_document.count);
        g_editing = true; g_edit_url[0] = 0; render(); return;
    }
    if (g_editing) {
        size_t length = strlen(g_edit_url);
        if (message.scancode == 0x1c) {
            g_editing = false; if (load_page(g_edit_url)) render(); else render(); return;
        }
        if (message.scancode == 0x01) { g_editing = false; render(); return; }
        if (message.scancode == 0x0e) { if (length) g_edit_url[length - 1] = 0; render(); return; }
        char ch = keyboard::scancode_to_char(static_cast<uint8_t>(message.scancode),
                                             static_cast<uint8_t>(message.mods));
        if (ch >= 0x20 && ch <= 0x7e && length + 1 < sizeof(g_edit_url)) {
            g_edit_url[length] = ch; g_edit_url[length + 1] = 0; render();
        }
        return;
    }
    if (g_focused_input >= 0 &&
        static_cast<size_t>(g_focused_input) < g_document.count) {
        engine::Element& input = g_document.elements[g_focused_input];
        size_t length = strlen(input.value);
        if (message.scancode == 0x1c) {
            submit_form(static_cast<size_t>(g_focused_input));
            return;
        }
        if (message.scancode == 0x01) {
            focus_input(g_document.count);
            render();
            return;
        }
        if (message.scancode == 0x0e) {
            if (length) input.value[length - 1] = 0;
            render();
            return;
        }
        char ch = keyboard::scancode_to_char(static_cast<uint8_t>(message.scancode),
                                             static_cast<uint8_t>(message.mods));
        if (ch >= 0x20 && ch <= 0x7e && length + 1 < sizeof(input.value)) {
            input.value[length] = ch;
            input.value[length + 1] = 0;
            render();
        }
        return;
    }
    int32_t old = g_scroll;
    if (message.scancode == keyboard::kScancodeDown) g_scroll += 40;
    else if (message.scancode == keyboard::kScancodeUp) g_scroll -= 40;
    else if (message.scancode == 0x51) g_scroll += static_cast<int32_t>(g_height) - 96; // Page Down
    else if (message.scancode == 0x49) g_scroll -= static_cast<int32_t>(g_height) - 96; // Page Up
    else if (message.scancode == 0x47) g_scroll = 0;                                  // Home
    else if (message.scancode == 0x4f) g_scroll = g_maximum_scroll;                   // End
    if (g_scroll < 0) g_scroll = 0;
    if (g_scroll > g_maximum_scroll) g_scroll = g_maximum_scroll;
    if (old != g_scroll) render();
}

void handle_event(const desktop_protocol::MessageHeader& header) {
    if (header.token != g_window.token()) return;
    if (desktop_protocol::valid(header, desktop_protocol::MessageType::Close,
                                sizeof(desktop_protocol::CloseMessage))) g_running = false;
    else if (desktop_protocol::valid(header, desktop_protocol::MessageType::Keyboard,
                                     sizeof(desktop_protocol::KeyboardMessage)))
        handle_keyboard(reinterpret_cast<const desktop_protocol::KeyboardMessage&>(header));
    else if (desktop_protocol::valid(header, desktop_protocol::MessageType::Pointer,
                                     sizeof(desktop_protocol::PointerMessage)))
        handle_pointer(reinterpret_cast<const desktop_protocol::PointerMessage&>(header));
    else if (desktop_protocol::valid(header, desktop_protocol::MessageType::Resize,
                                     sizeof(desktop_protocol::ResizeMessage))) {
        const auto& resize = reinterpret_cast<const desktop_protocol::ResizeMessage&>(header);
        if (resize.width && resize.height && resize.width <= desktop_protocol::kMaxSurfaceWidth &&
            resize.height <= desktop_protocol::kMaxSurfaceHeight) {
            g_width = resize.width; g_height = resize.height;
            render(false);
            (void)g_window.commit_resize(g_width, g_height);
            (void)g_window.present({0, 0, static_cast<int32_t>(g_width), static_cast<int32_t>(g_height)});
        }
    }
}

int run() {
    if (!g_window.open_resizable(kInitialWidth, kInitialHeight,
                                 desktop_protocol::kMaxSurfaceWidth,
                                 desktop_protocol::kMaxSurfaceHeight,
                                 "Browser", "neutrino.browser.")) return 1;
    g_pixels = g_window.pixels();
    engine::reset_stylesheet(g_styles);
    if (pthread_create(&g_image_thread, nullptr, image_worker, nullptr) == 0)
        g_image_worker_started = true;
    render();
    (void)load_page(g_url);
    render();
    uint8_t message[512]{};
    while (g_running) {
        for (;;) {
            long count = g_window.next_event(message, sizeof(message));
            if (count == 0) break;
            if (count < 0) { g_running = false; break; }
            handle_event(*reinterpret_cast<desktop_protocol::MessageHeader*>(message));
        }
        bool redraw = collect_image_results();
        if (engine::advance_image_animations(g_images, monotonic_ms())) redraw = true;
        if (redraw) render();
        (void)sleep_ms(8);
    }
    if (g_image_worker_started) {
        pthread_mutex_lock(&g_image_mutex);
        g_image_worker_stop = true;
        g_image_job_count = 0;
        pthread_cond_broadcast(&g_image_condition);
        pthread_mutex_unlock(&g_image_mutex);
        (void)pthread_join(g_image_thread, nullptr);
        if (g_image_result.occupied) {
            engine::release_image(g_image_result.image);
            g_image_result = {};
        }
    }
    engine::reset_image_cache(g_images);
    g_window.close();
    return 0;
}

}  // namespace graphical_browser

int main(int argc, char** argv) {
    if (argc > 1 && argv[1] != nullptr && argv[1][0] != 0)
        strlcpy(graphical_browser::g_url, argv[1], sizeof(graphical_browser::g_url));
    return graphical_browser::run();
}
