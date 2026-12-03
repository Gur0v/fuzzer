#include "ui.hpp"
#include "icon.hpp"
#include "search.hpp"
#include <fontconfig/fontconfig.h>
#include <pango/pangofc-fontmap.h>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/Xrandr.h>
#include <cairo/cairo-xlib.h>
#include <pango/pangocairo.h>
#include <algorithm>
#include <climits>
#include <chrono>
#include <thread>
#include <poll.h>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <locale.h>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
struct Resources {
    Display* d = nullptr;
    Window w = 0;
    XIM im = nullptr;
    XIC ic = nullptr;
    cairo_surface_t* surface = nullptr;
    cairo_t* cr = nullptr;
    PangoLayout* layout = nullptr;
    PangoFontDescription* font = nullptr;
    ~Resources() {
        if (font) pango_font_description_free(font);
        if (layout) g_object_unref(layout);
        if (cr) cairo_destroy(cr);
        if (surface) cairo_surface_destroy(surface);
        if (ic) XDestroyIC(ic);
        if (im) XCloseIM(im);
        if (w) XDestroyWindow(d, w);
        if (d) XCloseDisplay(d);
    }
};
void color(cairo_t* cr, unsigned rgba) {
    cairo_set_source_rgba(cr, ((rgba >> 24) & 255) / 255.0,
                          ((rgba >> 16) & 255) / 255.0, ((rgba >> 8) & 255) / 255.0,
                          (rgba & 255) / 255.0);
}
std::size_t previous(const std::string& s, std::size_t p) {
    if (p) { --p; while (p && (static_cast<unsigned char>(s[p]) & 0xc0) == 0x80) --p; }
    return p;
}
std::size_t next(const std::string& s, std::size_t p) {
    if (p < s.size()) { ++p; while (p < s.size() && (static_cast<unsigned char>(s[p]) & 0xc0) == 0x80) ++p; }
    return p;
}
}

UIResult run_ui(const UIConfig& c, const std::vector<Entry>& entries,
                std::function<std::vector<std::size_t>(const std::string&)> filter) {
    if (!filter || c.lines < 0 || c.width <= 0 || c.hpad < 0 || c.vpad < 0 ||
        c.inner_pad < 0 || c.border < 0 || c.width > 32767 ||
        c.lines > 32767 || c.hpad > 32767 || c.vpad > 32767 ||
        c.inner_pad > 32767 || c.border > 32767)
        throw std::invalid_argument("invalid UI configuration");
    auto get_color = [&](const char* name) {
        auto it = c.colors.find(name);
        if (it == c.colors.end() || it->second.size() != 8 ||
            !std::all_of(it->second.begin(), it->second.end(), [](unsigned char ch) { return std::isxdigit(ch); }))
            throw std::invalid_argument("invalid UI color");
        return static_cast<unsigned>(std::strtoul(it->second.c_str(), nullptr, 16));
    };
    unsigned background = get_color("background"), foreground = get_color("text"),
        match_color = get_color("match"), selection = get_color("selection"),
        selection_text = get_color("selection-text"), selection_match = get_color("selection-match"),
        border_color = get_color("border");
    Resources r;
    r.d = XOpenDisplay(nullptr);
    if (!r.d) throw std::runtime_error("cannot open X display");
    int screen = DefaultScreen(r.d);
    Window root = RootWindow(r.d, screen);
    setlocale(LC_CTYPE, "");
    XSetLocaleModifiers("");
    r.im = XOpenIM(r.d, nullptr, nullptr, nullptr);
    if (!r.im) throw std::runtime_error("cannot open X input method");

    // Measure before creating the window.
    r.surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    r.cr = cairo_create(r.surface);
    r.layout = pango_cairo_create_layout(r.cr);
    if (!FcInit()) throw std::runtime_error("cannot initialize fontconfig");
    FcPattern* pattern = FcNameParse(reinterpret_cast<const FcChar8*>((c.font.empty() ? "monospace:size=10" : c.font.c_str())));
    if (!pattern) throw std::invalid_argument("invalid font pattern");
    double point_size;
    double pixel_size;
    if (FcPatternGetDouble(pattern, FC_SIZE, 0, &point_size) != FcResultMatch &&
        FcPatternGetDouble(pattern, FC_PIXEL_SIZE, 0, &pixel_size) != FcResultMatch) {
        FcPattern* configured = FcPatternDuplicate(pattern);
        if (!configured) { FcPatternDestroy(pattern); throw std::bad_alloc(); }
        if (!FcConfigSubstitute(nullptr, configured, FcMatchPattern) ||
            (FcPatternGetDouble(configured, FC_SIZE, 0, &point_size) != FcResultMatch &&
             FcPatternGetDouble(configured, FC_PIXEL_SIZE, 0, &pixel_size) != FcResultMatch))
            FcPatternAddDouble(pattern, FC_SIZE, 12);
        else if (FcPatternGetDouble(configured, FC_SIZE, 0, &point_size) == FcResultMatch)
            FcPatternAddDouble(pattern, FC_SIZE, point_size);
        else
            FcPatternAddDouble(pattern, FC_PIXEL_SIZE, pixel_size);
        FcPatternDestroy(configured);
    }
    r.font = pango_fc_font_description_from_pattern(pattern, TRUE);
    FcPatternDestroy(pattern);
    if (!r.font) throw std::invalid_argument("invalid font pattern");
    pango_layout_set_font_description(r.layout, r.font);
    pango_layout_set_text(r.layout, "Mg", -1);
    int text_height = 0;
    pango_layout_get_pixel_size(r.layout, nullptr, &text_height);
    long long row64 = text_height;
    long long height64 = 2LL * (c.border + c.vpad) + c.inner_pad + (static_cast<long long>(c.lines) + 1) * row64;
    if (row64 <= 0 || height64 <= 0 || height64 > 32767)
        throw std::invalid_argument("UI dimensions are too large");
    PangoFontMetrics* metrics = pango_context_get_metrics(pango_layout_get_context(r.layout), r.font, nullptr);
    int descent = PANGO_PIXELS_CEIL(pango_font_metrics_get_descent(metrics));
    pango_font_metrics_unref(metrics);
    pango_layout_set_text(r.layout, " ", -1);
    int space_width = 0;
    pango_layout_get_pixel_size(r.layout, &space_width, nullptr);
    pango_layout_set_text(r.layout, "o", -1);
    int cell_width = 0;
    pango_layout_get_pixel_size(r.layout, &cell_width, nullptr);
    long long width64 = static_cast<long long>(c.width) * cell_width + 2LL * (c.border + c.hpad);
    if (cell_width <= 0 || width64 > 32767) throw std::invalid_argument("UI dimensions are too large");
    int width = static_cast<int>(width64);
    int row = static_cast<int>(row64), height = static_cast<int>(height64);
    int mx = 0, my = 0, mw = DisplayWidth(r.d, screen), mh = DisplayHeight(r.d, screen);
    Window rr, child; int rx, ry, wx, wy; unsigned mask;
    if (XQueryPointer(r.d, root, &rr, &child, &rx, &ry, &wx, &wy, &mask)) {
        int n = 0;
        XRRMonitorInfo* monitors = XRRGetMonitors(r.d, root, True, &n);
        for (int i = 0; i < n; ++i) {
            const auto& m = monitors[i];
            if (rx >= m.x && ry >= m.y && rx < m.x + m.width && ry < m.y + m.height) {
                mx = m.x; my = m.y; mw = m.width; mh = m.height; break;
            }
        }
        if (monitors) XRRFreeMonitors(monitors);
    }
    XSetWindowAttributes attr{};
    attr.override_redirect = True;
    attr.event_mask = ExposureMask | KeyPressMask | ButtonPressMask | FocusChangeMask | StructureNotifyMask | PropertyChangeMask;
    r.w = XCreateWindow(r.d, root, mx + (mw-width)/2, my + (mh-height)/2,
                        width, height, 0, CopyFromParent, InputOutput,
                        CopyFromParent, CWOverrideRedirect | CWEventMask, &attr);
    if (!r.w) throw std::runtime_error("cannot create X window");
    r.ic = XCreateIC(r.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                     XNClientWindow, r.w, XNFocusWindow, r.w, nullptr);
    if (!r.ic) throw std::runtime_error("cannot create X input context");
    g_object_unref(r.layout); r.layout = nullptr;
    cairo_destroy(r.cr); r.cr = nullptr;
    cairo_surface_destroy(r.surface);
    r.surface = cairo_xlib_surface_create(r.d, r.w, DefaultVisual(r.d, screen), width, height);
    r.cr = cairo_create(r.surface);
    r.layout = pango_cairo_create_layout(r.cr);
    pango_layout_set_font_description(r.layout, r.font);
    pango_layout_set_single_paragraph_mode(r.layout, TRUE);
    pango_layout_set_ellipsize(r.layout, PANGO_ELLIPSIZE_END);
    if (cairo_status(r.cr) != CAIRO_STATUS_SUCCESS || cairo_surface_status(r.surface) != CAIRO_STATUS_SUCCESS)
        throw std::runtime_error("cannot create Cairo surface");
    Atom wm_delete = XInternAtom(r.d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(r.d, r.w, &wm_delete, 1);
    XMapRaised(r.d, r.w);
    XEvent mapped;
    do { XWindowEvent(r.d, r.w, StructureNotifyMask, &mapped); } while (mapped.type != MapNotify && mapped.type != DestroyNotify);
    if (mapped.type == DestroyNotify) { r.w = 0; throw std::runtime_error("window destroyed before mapping"); }
    int grab;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    do {
        grab = XGrabKeyboard(r.d, r.w, True, GrabModeAsync, GrabModeAsync, CurrentTime);
        if (grab != AlreadyGrabbed || std::chrono::steady_clock::now() >= deadline) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (true);
    if (grab != GrabSuccess) throw std::runtime_error("cannot grab keyboard");
    XSetICFocus(r.ic);

    std::string input;
    std::size_t cursor = 0, selected = 0, top = 0;
    std::vector<std::size_t> matches;
    using Icon = std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)>;
    std::map<std::string, Icon> icons;
    int icon_size = std::min(std::max(0, row - descent), 4096);
    bool has_icons = false;
    std::map<std::size_t, std::vector<matcher_span>> highlights;
    auto update = [&] {
        highlights.clear();
        matches = filter(input);
        for (auto i : matches) if (i >= entries.size()) throw std::out_of_range("filter returned invalid entry position");
        has_icons = c.icons_enabled && std::any_of(matches.begin(), matches.end(), [&](std::size_t i) {
            if (entries[i].icon.empty() || icon_size == 0) return false;
            auto it = icons.find(entries[i].icon);
            if (it == icons.end())
                it = icons.emplace(entries[i].icon, Icon(load_icon(entries[i].icon, c.icon_theme, icon_size), cairo_surface_destroy)).first;
            return static_cast<bool>(it->second);
        });
        selected = top = 0;
    };
    update();
    Atom clipboard = XInternAtom(r.d, "CLIPBOARD", False);
    Atom utf8 = XInternAtom(r.d, "UTF8_STRING", False);
    Atom paste_property = XInternAtom(r.d, "FUZZER_PASTE", False);
    Window paste_window = None;
    Atom incr = XInternAtom(r.d, "INCR", False);
    bool receiving = false, pending = false;
    Atom paste_selection = None, paste_target = None;
    Time paste_time = CurrentTime;
    std::string paste;
    auto paste_deadline = std::chrono::steady_clock::now();
    auto cancel_paste = [&] {
        if (paste_window) XDestroyWindow(r.d, paste_window);
        paste_window = None;
        pending = receiving = false;
        paste.clear();
    };
    auto request_paste = [&](Atom selection, Time time) {
        if (pending) return;
        paste_window = XCreateSimpleWindow(r.d, r.w, 0, 0, 1, 1, 0, 0, 0);
        XSelectInput(r.d, paste_window, PropertyChangeMask);
        pending = true; paste_selection = selection; paste_target = utf8; paste_time = time;
        paste_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        XConvertSelection(r.d, selection, paste_target, paste_property, paste_window, paste_time);
    };
    int scroll = 0;
    auto draw = [&] {
        cairo_set_operator(r.cr, CAIRO_OPERATOR_SOURCE);
        color(r.cr, border_color); cairo_paint(r.cr);
        if (width > 2*c.border && height > 2*c.border) {
            color(r.cr, background); cairo_rectangle(r.cr, c.border, c.border, width-2*c.border, height-2*c.border); cairo_fill(r.cr);
        }
        cairo_set_operator(r.cr, CAIRO_OPERATOR_OVER);
        int x = c.border + c.hpad, y = c.border + c.vpad, available = width - 2*x;
        auto text = [&](const std::string& s, int tx, int ty, int width, unsigned fg, const std::vector<matcher_span>* spans, unsigned highlight) {
            PangoAttrList* attrs = pango_attr_list_new();
            if (spans) {
                for (const auto& span : *spans) {
                    PangoAttribute* a = pango_attr_foreground_new(((highlight >> 24) & 255) * 257, ((highlight >> 16) & 255) * 257, ((highlight >> 8) & 255) * 257);
                    a->start_index = static_cast<guint>(span.start);
                    a->end_index = static_cast<guint>(a->start_index + span.length);
                    pango_attr_list_insert(attrs, a);
                    a = pango_attr_foreground_alpha_new((highlight & 255) * 257);
                    a->start_index = static_cast<guint>(span.start);
                    a->end_index = static_cast<guint>(a->start_index + span.length);
                    pango_attr_list_insert(attrs, a);
                }
            }
            pango_layout_set_attributes(r.layout, attrs);
            pango_attr_list_unref(attrs);
            pango_layout_set_width(r.layout, std::max(0, width) * PANGO_SCALE);
            pango_layout_set_text(r.layout, s.c_str(), static_cast<int>(std::min<std::size_t>(s.size(), INT_MAX)));
            int th; pango_layout_get_pixel_size(r.layout, nullptr, &th);
            color(r.cr, fg); cairo_move_to(r.cr, tx, ty + (row-th)/2); pango_cairo_show_layout(r.cr, r.layout);
        };
        std::string line = c.prompt + input;
        pango_layout_set_attributes(r.layout, nullptr);
        pango_layout_set_width(r.layout, -1);
        pango_layout_set_ellipsize(r.layout, PANGO_ELLIPSIZE_NONE);
        pango_layout_set_text(r.layout, line.c_str(), static_cast<int>(std::min<std::size_t>(line.size(), INT_MAX)));
        PangoRectangle caret_rect;
        pango_layout_get_cursor_pos(r.layout, static_cast<int>(std::min<std::size_t>(c.prompt.size() + cursor, INT_MAX)), &caret_rect, nullptr);
        int caret = PANGO_PIXELS(caret_rect.x);
        if (caret < scroll) scroll = caret;
        if (available > 0 && caret - scroll >= available) scroll = caret - available + 1;
        scroll = std::max(0, scroll);
        cairo_save(r.cr);
        cairo_rectangle(r.cr, x, y, std::max(0, available), row);
        cairo_clip(r.cr);
        int th; pango_layout_get_pixel_size(r.layout, nullptr, &th);
        color(r.cr, foreground); cairo_move_to(r.cr, x - scroll, y + (row-th)/2); pango_cairo_show_layout(r.cr, r.layout);
        cairo_rectangle(r.cr, x + caret - scroll, y, 1, text_height); cairo_fill(r.cr);
        cairo_restore(r.cr);
        pango_layout_set_ellipsize(r.layout, PANGO_ELLIPSIZE_END);
        for (int i = 0; i < c.lines && top + static_cast<std::size_t>(i) < matches.size(); ++i) {
            std::size_t pos = top + i; int yy = y + row + c.inner_pad + i*row;
            if (pos == selected) { color(r.cr, selection); cairo_rectangle(r.cr, x - c.hpad/3, yy, available + 2*(c.hpad/3), row); cairo_fill(r.cr); }
            const Entry& e = entries[matches[pos]];
            int offset = has_icons ? std::min(available, row + space_width) : 0;
            if (c.icons_enabled && !e.icon.empty() && icon_size > 0) {
                auto it = icons.find(e.icon);
                if (it == icons.end())
                    it = icons.emplace(e.icon, Icon(load_icon(e.icon, c.icon_theme, icon_size), cairo_surface_destroy)).first;
                if (it->second) {
                    cairo_save(r.cr);
                    cairo_rectangle(r.cr, x, yy, available, row);
                    cairo_clip(r.cr);
                    cairo_set_source_surface(r.cr, it->second.get(), x, yy + (row - icon_size) / 2);
                    cairo_paint(r.cr);
                    cairo_restore(r.cr);
                }
            }
            const std::vector<matcher_span>* spans = nullptr;
            if (!input.empty()) {
                auto it = highlights.find(matches[pos]);
                if (it == highlights.end())
                    it = highlights.emplace(matches[pos], search({SearchText(e.text)}, input).spans).first;
                spans = &it->second;
            }
            cairo_save(r.cr);
            cairo_rectangle(r.cr, x + offset, yy, std::max(0, available - offset), row);
            cairo_clip(r.cr);
            text(e.text, x + offset, yy, available - offset,
                 pos == selected ? selection_text : foreground, spans,
                 pos == selected ? selection_match : match_color);
            cairo_restore(r.cr);
        }
        cairo_surface_flush(r.surface); XFlush(r.d);
    };
    draw();
    for (;;) {
        if (pending && std::chrono::steady_clock::now() >= paste_deadline) cancel_paste();
        if (pending && !XPending(r.d)) {
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(paste_deadline - std::chrono::steady_clock::now()).count();
            pollfd fd{ConnectionNumber(r.d), POLLIN, 0};
            if (poll(&fd, 1, static_cast<int>(std::max<int64_t>(1, ms))) <= 0) continue;
        }
        XEvent ev; XNextEvent(r.d, &ev);
        if (ev.type == DestroyNotify && ev.xdestroywindow.window == r.w) {
            r.w = 0;
            return {false, input, 0, false};
        }
        if (XFilterEvent(&ev, r.w)) continue;
        if (ev.type == Expose) { if (!ev.xexpose.count) draw(); continue; }
        if (ev.type == FocusIn) { XSetICFocus(r.ic); continue; }
        if (ev.type == FocusOut) { XUnsetICFocus(r.ic); continue; }
        if (ev.type == ClientMessage && static_cast<Atom>(ev.xclient.data.l[0]) == wm_delete)
            return {false, input, 0, false};
        if (ev.type == SelectionNotify && pending && !receiving && ev.xselection.requestor == paste_window &&
            ev.xselection.selection == paste_selection && ev.xselection.target == paste_target &&
            ev.xselection.time == paste_time && ev.xselection.property == None) {
            if (paste_target == utf8) {
                paste_target = XA_STRING;
                XConvertSelection(r.d, paste_selection, paste_target, paste_property, paste_window, paste_time);
            } else cancel_paste();
            continue;
        }
        if ((ev.type == SelectionNotify && pending && !receiving && ev.xselection.requestor == paste_window &&
             ev.xselection.selection == paste_selection && ev.xselection.target == paste_target && ev.xselection.property == paste_property) ||
            (ev.type == PropertyNotify && receiving && ev.xproperty.window == paste_window &&
             ev.xproperty.atom == paste_property && ev.xproperty.state == PropertyNewValue)) {
            Atom type; int format; unsigned long n, remaining; unsigned char* data = nullptr;
            int result = XGetWindowProperty(r.d, paste_window, paste_property, 0, 262144, True, AnyPropertyType, &type, &format, &n, &remaining, &data);
            if (ev.type == SelectionNotify && result == Success && type == incr && format == 32 && !remaining) {
                receiving = true;
                paste_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                paste.clear();
            } else if (result == Success && type == paste_target && format == 8 && !remaining && n <= 1048576 - paste.size()) {
                if (n && data) {
                    paste.append(reinterpret_cast<char*>(data), n);
                    paste_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                }
                if (!receiving || !n) {
                    if (paste_target == XA_STRING) {
                        gsize written = 0;
                        gchar* converted = g_convert(paste.data(), paste.size(), "UTF-8", "ISO-8859-1", nullptr, &written, nullptr);
                        if (converted) { paste.assign(converted, written); g_free(converted); }
                        else paste.clear();
                    }
                    if (g_utf8_validate(paste.data(), paste.size(), nullptr)) {
                        paste.erase(std::remove_if(paste.begin(), paste.end(), [](unsigned char ch) { return ch < 32 || ch == 127; }), paste.end());
                        input.insert(cursor, paste); cursor += paste.size(); update(); draw();
                    }
                    cancel_paste();
                }
            } else {
                cancel_paste();
            }
            if (data) XFree(data);
            continue;
        }
        if (ev.type == ButtonPress) {
            auto previous_selected = selected;
            if (ev.xbutton.button == Button2) request_paste(XA_PRIMARY, ev.xbutton.time);
            else if (ev.xbutton.button == Button4 && selected > 0) --selected;
            else if (ev.xbutton.button == Button5 && selected + 1 < matches.size()) ++selected;
            else if (ev.xbutton.button == Button1 && ev.xbutton.x >= c.border + c.hpad && ev.xbutton.x < width - c.border - c.hpad) {
                int list_y = c.border + c.vpad + row + c.inner_pad;
                int line = (ev.xbutton.y - list_y) / row;
                if (ev.xbutton.y >= list_y && line >= 0 && line < c.lines && top + line < matches.size())
                    selected = top + line;
            }
            if (selected < top) top = selected;
            if (c.lines > 0 && selected >= top + static_cast<std::size_t>(c.lines)) top = selected - c.lines + 1;
            if (selected != previous_selected) draw();
            continue;
        }
        if (ev.type != KeyPress) continue;
        KeySym key = NoSymbol; Status status; char small[128];
        int len = Xutf8LookupString(r.ic, &ev.xkey, small, sizeof small, &key, &status);
        std::vector<char> buffer;
        const char* chars = small;
        if (status == XBufferOverflow) {
            buffer.resize(static_cast<std::size_t>(len) + 1);
            len = Xutf8LookupString(r.ic, &ev.xkey, buffer.data(), static_cast<int>(buffer.size()), &key, &status);
            chars = buffer.data();
        }
        bool changed = false;
        auto previous_cursor = cursor, previous_selected = selected;
        if (key == XK_Escape) return {false, input, 0, false};
        if (key == XK_Return || key == XK_KP_Enter) {
            bool has_selection = !(ev.xkey.state & ShiftMask) && !matches.empty();
            return {true, input, has_selection ? entries[matches[selected]].index : 0, has_selection};
        }
        bool ctrl = ev.xkey.state & ControlMask;
        if (ctrl && (key == XK_v || key == XK_V)) request_paste(clipboard, ev.xkey.time);
        else if (ctrl && (key == XK_a || key == XK_A)) cursor = 0;
        else if (ctrl && (key == XK_e || key == XK_E)) cursor = input.size();
        else if (ctrl && (key == XK_b || key == XK_B)) cursor = previous(input, cursor);
        else if (ctrl && (key == XK_f || key == XK_F)) cursor = next(input, cursor);
        else if (ctrl && (key == XK_p || key == XK_P) && selected > 0) --selected;
        else if (ctrl && (key == XK_n || key == XK_N) && selected + 1 < matches.size()) ++selected;
        else if (ctrl && (key == XK_u || key == XK_U) && cursor) { input.erase(0, cursor); cursor = 0; changed = true; }
        else if (ctrl && (key == XK_k || key == XK_K) && cursor < input.size()) { input.erase(cursor); changed = true; }
        else if (ctrl && (key == XK_w || key == XK_W) && cursor) {
            auto p = cursor;
            while (p && input[previous(input, p)] == ' ') p = previous(input, p);
            while (p && input[previous(input, p)] != ' ') p = previous(input, p);
            input.erase(p, cursor-p); cursor = p; changed = true;
        }
        else if (ctrl && (key == XK_d || key == XK_D) && cursor < input.size()) { input.erase(cursor, next(input, cursor)-cursor); changed = true; }
        else if (key == XK_Up && selected > 0) --selected;
        else if (key == XK_Down && selected + 1 < matches.size()) ++selected;
        else if (key == XK_Home) cursor = 0;
        else if (key == XK_End) cursor = input.size();
        else if (key == XK_Left) cursor = previous(input, cursor);
        else if (key == XK_Right) cursor = next(input, cursor);
        else if (key == XK_BackSpace) {
            if (cursor) { auto p = previous(input, cursor); input.erase(p, cursor-p); cursor = p; changed = true; }
        }
        else if (key == XK_Delete) {
            if (cursor < input.size()) { input.erase(cursor, next(input, cursor)-cursor); changed = true; }
        }
        else if (len > 0 && (status == XLookupChars || status == XLookupBoth) && !(ev.xkey.state & (ControlMask | Mod1Mask))) {
            for (int i = 0; i < len; ++i) {
                unsigned char ch = static_cast<unsigned char>(chars[i]);
                if (ch >= 32 && ch != 127) { input.insert(cursor++, 1, chars[i]); changed = true; }
            }
        }
        if (changed || cursor != previous_cursor) cancel_paste();
        if (changed) update();
        if (selected < top) top = selected;
        if (c.lines > 0 && selected >= top + static_cast<std::size_t>(c.lines)) top = selected - c.lines + 1;
        if (changed || cursor != previous_cursor || selected != previous_selected) draw();
    }
}
