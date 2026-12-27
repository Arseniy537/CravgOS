/* apps/liteweb.cpp - нативный C++ веб-браузер CravgOS 0.12.0 на движке litehtml 0.10 + gumbo + CFP1.
 * Поддерживает HTML5, CSS3 (Flexbox, таблицы, границы, градиенты), пропорциональные UTF-8 шрифты (Латиница + Кириллица),
 * изображения PNG/JPEG/GIF/BMP, интерактивные формы (<input>/<form>), историю, скроллбар и локальные файлы. */
#define CRAVG_NO_LIBC_DECLS
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <algorithm>

#include "litehtml.h"
#include "litehtml/url.h"
#include "litehtml/el_text.h"
#include "litehtml/render_item.h"
#include "../sdk/cravg_sdk.h"
#include "fontpack.h"
#include "webp_dec.h"

extern "C" {
int cravg_vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int strncasecmp(const char *a, const char *b, size_t n);
int strcasecmp(const char *a, const char *b);
}

namespace {

static int decode_any_img(const cravg_api *api, const cravg_u8 *data, cravg_u32 sz, int *w_out, int *h_out) {
    if (!api || !data || sz < 4) return -1;
    if (cravg_webp::is_webp(data, sz)) {
        int w = 0, h = 0;
        uint32_t *argb = cravg_webp::decode_argb(data, sz, &w, &h);
        if (argb && w > 0 && h > 0) {
            int sf = api->gfx_surface(w, h);
            if (sf > 0) {
                int sw = 0, sh = 0;
                cravg_u32 *dst = api->gfx_pixels(sf, &sw, &sh);
                if (dst && sw == w && sh == h) memcpy(dst, argb, (size_t)w * (size_t)h * 4);
                if (w_out) *w_out = w;
                if (h_out) *h_out = h;
            }
            free(argb);
            return sf;
        }
        return -1;
    }
    if (sz >= 54 && data[0] == 'B' && data[1] == 'M') {
        int sf = api->gfx_load_bmp(data, (int)sz);
        if (sf > 0) api->gfx_pixels(sf, w_out, h_out);
        return sf;
    }
    int sf = api->img_decode_surf(data, sz, w_out, h_out);
    if (sf <= 0) {
        sf = api->gfx_load_bmp(data, (int)sz);
        if (sf > 0) api->gfx_pixels(sf, w_out, h_out);
    }
    return sf;
}

/* Конвертация CP866 (из kernel key_poll при раскладке RU) + ASCII в UTF-8 */
static void append_key_utf8(std::string &out, int k) {
    if (k >= 32 && k < 127) { out.push_back((char)k); return; }
    uint32_t cp = 0;
    if (k >= 0x80 && k <= 0xAF) cp = 0x0410u + (uint32_t)(k - 0x80);      /* А..Я, а..п */
    else if (k >= 0xE0 && k <= 0xEF) cp = 0x0440u + (uint32_t)(k - 0xE0); /* р..я */
    else if (k == 0xF0) cp = 0x0401u;                                     /* Ё */
    else if (k == 0xF1) cp = 0x0451u;                                     /* ё */
    else if (k == 0xFC) cp = 0x2116u;                                     /* № */
    if (!cp) return;
    if (cp < 0x800u) {
        out.push_back((char)(0xC0u | (cp >> 6)));
        out.push_back((char)(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back((char)(0xE0u | (cp >> 12)));
        out.push_back((char)(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back((char)(0x80u | (cp & 0x3Fu)));
    }
}

static void pop_utf8_char(std::string &s) {
    while (!s.empty()) {
        unsigned char c = (unsigned char)s.back();
        s.pop_back();
        if ((c & 0xC0u) != 0x80u) break;
    }
}

static const char *MASTER_CSS = R"CSS(
html { display: block; height: 100%; }
head, style, script, title, meta, link { display: none; }
body { display: block; margin: 10px; background-color: #ffffff; color: #1e293b; font-family: sans-serif; font-size: 16px; line-height: 1.45; }
div, section, article, main, header, footer, nav, aside, figure, figcaption, form { display: block; }
h1 { display: block; font-size: 28px; font-weight: bold; margin: 14px 0 8px 0; color: #0f172a; }
h2 { display: block; font-size: 22px; font-weight: bold; margin: 12px 0 6px 0; color: #0f172a; }
h3 { display: block; font-size: 18px; font-weight: bold; margin: 10px 0 5px 0; color: #1e293b; }
h4, h5, h6 { display: block; font-size: 16px; font-weight: bold; margin: 8px 0 4px 0; }
p { display: block; margin: 8px 0; }
a { color: #1d4ed8; text-decoration: underline; }
a:hover { color: #2563eb; }
b, strong { font-weight: bold; }
i, em { font-style: italic; }
code, pre, tt, kbd { font-family: monospace; font-size: 14px; }
pre { display: block; white-space: pre; margin: 8px 0; padding: 8px; background-color: #f1f5f9; border: 1px solid #cbd5e1; }
code { background-color: #f1f5f9; padding: 1px 4px; }
blockquote { display: block; margin: 8px 18px; padding-left: 10px; border-left: 3px solid #94a3b8; color: #475569; }
ul, ol { display: block; margin: 8px 0; padding-left: 26px; }
ul { list-style-type: disc; }
ol { list-style-type: decimal; }
li { display: list-item; margin: 2px 0; }
hr { display: block; border-top: 1px solid #cbd5e1; margin: 10px 0; }
table { display: table; border-collapse: separate; border-spacing: 2px; margin: 8px 0; }
thead { display: table-header-group; }
tbody { display: table-row-group; }
tfoot { display: table-footer-group; }
tr { display: table-row; }
td, th { display: table-cell; padding: 4px 8px; }
th { font-weight: bold; text-align: center; }
img { display: inline-block; max-width: 100%; }
small { font-size: 13px; }
center { display: block; text-align: center; }
input, button { display: inline-block; }
[hidden], .hidden, .sr-only, .visually-hidden, .screen-reader-text, .skip-to-content,
.mw-jump-link, .vector-pinnable-header-toggle-button, .vector-dropdown-checkbox,
.vector-menu-checkbox, .mw-editsection { display: none !important; }
.infobox { border: 1px solid #cbd5e1; background-color: #f8fafc; padding: 6px; margin: 6px 0; }
)CSS";

static const char *ABOUT_START_HTML = R"HTML(<!DOCTYPE html>
<html><head><title>CravgOS Web (litehtml)</title><style>
body { background: #f8fafc; color: #0f172a; margin: 0; font-family: sans-serif; }
.hero { background: linear-gradient(to right, #0f172a, #1d4ed8); color: #ffffff; padding: 18px 20px; }
.hero h1 { color: #ffffff; margin: 0 0 4px 0; font-size: 24px; }
.hero p { color: #cbd5e1; margin: 0; font-size: 14px; }
.wrap { padding: 14px 18px; }
.searchbox { background: #ffffff; border: 1px solid #cbd5e1; padding: 12px 14px; margin-bottom: 14px; }
.grid { display: flex; flex-wrap: wrap; gap: 12px; }
.card { flex: 1; min-width: 240px; background: #ffffff; border: 1px solid #cbd5e1; padding: 12px 14px; }
.card h3 { margin: 0 0 8px 0; color: #1d4ed8; font-size: 16px; border-bottom: 1px solid #e2e8f0; padding-bottom: 4px; }
.card ul { margin: 4px 0; padding-left: 20px; }
.card li { margin: 4px 0; font-size: 14px; }
.badge { display: inline-block; background: #dbeafe; color: #1e40af; padding: 2px 6px; font-size: 12px; font-weight: bold; }
.note { margin-top: 12px; padding: 8px 12px; background: #eff6ff; border-left: 3px solid #2563eb; font-size: 13px; color: #334155; }
</style></head><body>
<div class="hero">
  <h1>CravgOS 0.15.0 &mdash; litehtml Web Browser</h1>
  <p>Native C++ ELF64: HTML5 &bull; CSS3 &bull; HTTP gzip &bull; WebP/PNG/JPEG &bull; Unlimited Downloads &bull; RU/EN (Alt+Shift)</p>
</div>
<div class="wrap">
  <div class="searchbox">
    <form action="https://en.wikipedia.org/w/index.php" method="get">
      <b>Wikipedia Search:</b>
      <input type="text" name="search" value="Operating system" width="240" />
      <input type="submit" value="Search Wiki" />
    </form>
  </div>
  <div class="grid">
    <div class="card">
      <h3>Popular Sites (HTTPS / HTTP + gzip)</h3>
      <ul>
        <li><a href="https://en.wikipedia.org/wiki/Main_Page">Wikipedia (English)</a></li>
        <li><a href="https://ru.wikipedia.org/wiki/%D0%97%D0%B0%D0%B3%D0%BB%D0%B0%D0%B2%D0%BD%D0%B0%D1%8F_%D1%81%D1%82%D1%80%D0%B0%D0%BD%D0%B8%D1%86%D0%B0">Википедия (Русская)</a></li>
        <li><a href="https://github.com/torvalds/linux">GitHub: torvalds/linux</a></li>
        <li><a href="http://example.com">example.com (HTTP)</a></li>
        <li><a href="http://info.cern.ch">info.cern.ch (First Website)</a></li>
      </ul>
    </div>
    <div class="card">
      <h3>Downloads, Bookmarks &amp; Apps</h3>
      <ul>
        <li><a href="about:downloads"><b>Downloads (/downloads)</b> &mdash; Photos, Video, Audio</a></li>
        <li><a href="about:bookmarks"><b>Bookmarks (/etc/liteweb.bm)</b></a></li>
        <li><a href="about:demo">CSS3, Flexbox &amp; Кириллица Showcase</a></li>
        <li><a href="cravg://open?app=cravgview">Open CravgView (Photo Viewer)</a></li>
        <li><a href="cravg://open?app=cravgmedia">Open CravgMedia (MP3 / OGG / MPEG-1)</a></li>
      </ul>
    </div>
  </div>
  <div class="note">
    <span class="badge">TIP</span> Ctrl+L &mdash; URL, Ctrl+F &mdash; поиск, Ctrl+T / Ctrl+W &mdash; вкладки, Alt+Shift &mdash; RU/EN,
    Правый клик по картинке &mdash; сохранить в <code>/downloads</code>.
  </div>
</div></body></html>)HTML";

static const char *ABOUT_DEMO_HTML = R"HTML(<!DOCTYPE html>
<html><head><title>CSS3 &amp; Cyrillic Showcase</title><style>
body { background: #ffffff; color: #1e293b; margin: 14px; }
.bar { display: flex; justify-content: space-between; background: #0f172a; color: #f8fafc; padding: 10px 14px; margin-bottom: 12px; }
.bar a { color: #38bdf8; }
.cols { display: flex; gap: 12px; margin: 10px 0; }
.box { flex: 1; border: 1px solid #94a3b8; padding: 10px; background: #f8fafc; }
.box h2 { margin-top: 0; color: #0369a1; }
table { width: 100%; border-collapse: collapse; margin-top: 8px; }
th { background: #1e293b; color: #ffffff; border: 1px solid #334155; padding: 6px; }
td { border: 1px solid #cbd5e1; padding: 6px; }
.ok { color: #15803d; font-weight: bold; }
</style></head><body>
<div class="bar"><b>CravgOS 0.15.0 CSS3 Engine Test</b> <a href="about:start">&larr; Back to Start</a></div>
<h1>Заголовок H1 &mdash; Кириллица и Латиница</h1>
<p>Браузер <b>litehtml</b> в CravgOS 0.15.0 рендерит HTML5-дерево (парсер <code>gumbo</code>), каскадные таблицы стилей <b>CSS3</b>,
флексбоксы (<code>display: flex</code>), таблицы и сглаженные пропорциональные шрифты разных кеглей (12&ndash;32 px).</p>
<div class="cols">
  <div class="box">
    <h2>Flexbox Column 1</h2>
    <ul><li>Элемент списка 1</li><li>Элемент списка 2</li><li><code>monospace code</code></li></ul>
  </div>
  <div class="box">
    <h2>Flexbox Column 2</h2>
    <p>Интерактивная форма прямо в DOM:</p>
    <form action="about:echo" method="get">
      <input type="text" name="q" value="Привет CravgOS!" width="160" />
      <input type="submit" value="Send" />
    </form>
  </div>
</div>
<table>
  <tr><th>Подсистема</th><th>Технология</th><th>Статус</th></tr>
  <tr><td>HTML5 Parser</td><td>Gumbo (C99)</td><td class="ok">Active</td></tr>
  <tr><td>CSS3 Layout</td><td>litehtml 0.10 (C++17)</td><td class="ok">Flexbox + Tables</td></tr>
  <tr><td>Fonts</td><td>CFP1 Anti-Aliased UTF-8</td><td class="ok">13 Faces (RU + EN)</td></tr>
</table>
</body></html>)HTML";

struct Rect {
    int x0, y0, x1, y1;
};

struct FontHandle {
    int face_idx;
    int px_size;
    int bold;
    int underline;
    int linethrough;
};

struct CachedImg {
    int surf = -1;
    int w = 0;
    int h = 0;
    bool tried = false;
};

struct DrawCtx {
    cravg_u32 *px = nullptr;
    int surf = 0;
    int sw = 0;
    int sh = 0;
    int ox = 0;       /* viewport origin X */
    int oy = 0;       /* viewport origin Y */
    int scroll_y = 0; /* vertical scroll offset */
    std::vector<Rect> clips;

    Rect cur_clip() const {
        return clips.empty() ? Rect{0, 0, sw, sh} : clips.back();
    }
    void push_clip(int x, int y, int w, int h) {
        Rect c = cur_clip();
        Rect n = { x > c.x0 ? x : c.x0, y > c.y0 ? y : c.y0,
                   x + w < c.x1 ? x + w : c.x1, y + h < c.y1 ? y + h : c.y1 };
        if (n.x1 < n.x0) n.x1 = n.x0;
        if (n.y1 < n.y0) n.y1 = n.y0;
        clips.push_back(n);
    }
    void pop_clip() { if (clips.size() > 1) clips.pop_back(); }

    void fill_rect(int x, int y, int w, int h, cravg_u32 rgb, cravg_u8 alpha = 255) const {
        if (!px || w <= 0 || h <= 0 || alpha == 0) return;
        Rect c = cur_clip();
        int x0 = x > c.x0 ? x : c.x0;
        int y0 = y > c.y0 ? y : c.y0;
        int x1 = (x + w) < c.x1 ? (x + w) : c.x1;
        int y1 = (y + h) < c.y1 ? (y + h) : c.y1;
        if (x0 >= x1 || y0 >= y1) return;
        if (alpha >= 254) {
            cravg_u32 col = 0xFF000000u | (rgb & 0xFFFFFFu);
            for (int py = y0; py < y1; py++) {
                cravg_u32 *row = px + py * sw;
                for (int px_i = x0; px_i < x1; px_i++) row[px_i] = col;
            }
        } else {
            cravg_u32 sr = (rgb >> 16) & 255u, sg = (rgb >> 8) & 255u, sb = rgb & 255u;
            cravg_u32 ia = 255u - alpha;
            for (int py = y0; py < y1; py++) {
                cravg_u32 *row = px + py * sw;
                for (int px_i = x0; px_i < x1; px_i++) {
                    cravg_u32 d = row[px_i];
                    cravg_u32 dr = (sr * alpha + ((d >> 16) & 255u) * ia) / 255u;
                    cravg_u32 dg = (sg * alpha + ((d >> 8) & 255u) * ia) / 255u;
                    cravg_u32 db = (sb * alpha + (d & 255u) * ia) / 255u;
                    row[px_i] = 0xFF000000u | (dr << 16) | (dg << 8) | db;
                }
            }
        }
    }
};

static cravg_u32 wc_to_rgb(const litehtml::web_color &c) {
    return ((cravg_u32)c.red << 16) | ((cravg_u32)c.green << 8) | (cravg_u32)c.blue;
}

class LiteWebApp;

/* Интерактивный DOM-элемент для <input> и <button> */
class FormControlEl : public litehtml::html_tag {
public:
    LiteWebApp *app;
    std::string kind; /* "text", "submit", "button" */
    std::string field_name;
    std::string value;
    int box_w;
    int box_h;

    FormControlEl(const std::shared_ptr<litehtml::document> &doc, LiteWebApp *a,
                  const char *tag, const litehtml::string_map &attrs)
        : litehtml::html_tag(doc), app(a), box_w(160), box_h(26) {
        auto it_t = attrs.find("type");
        std::string tp = (it_t != attrs.end()) ? it_t->second : (strcmp(tag, "button") == 0 ? "submit" : "text");
        for (char &ch : tp) ch = (char)tolower((unsigned char)ch);
        if (tp == "submit" || tp == "button") kind = "submit";
        else if (tp == "hidden") kind = "hidden";
        else if (tp == "checkbox" || tp == "radio") kind = "check";
        else kind = "text";

        auto it_n = attrs.find("name");
        if (it_n != attrs.end()) field_name = it_n->second;
        auto it_v = attrs.find("value");
        if (it_v != attrs.end()) value = it_v->second;
        else if (kind == "submit") value = "Submit";

        auto it_w = attrs.find("width");
        if (it_w != attrs.end()) {
            int wv = atoi(it_w->second.c_str());
            if (wv >= 40 && wv <= 480) box_w = wv;
        }
        if (kind == "submit") {
            box_w = (int)value.size() * 9 + 20;
            if (box_w < 68) box_w = 68;
        } else if (kind == "check") {
            box_w = 14; box_h = 14;
        } else if (kind == "hidden") {
            box_w = 0; box_h = 0;
        }
    }

    bool is_replaced() const override { return true; }

    void parse_attributes() override {
        litehtml::html_tag::parse_attributes();
        if (kind == "hidden") {
            m_style.add_property(litehtml::_display_, "none");
            return;
        }
        char wb[24], hb[24];
        snprintf(wb, sizeof wb, "%dpx", box_w);
        snprintf(hb, sizeof hb, "%dpx", box_h);
        m_style.add_property(litehtml::_width_, wb);
        m_style.add_property(litehtml::_height_, hb);
        m_style.add_property(litehtml::_vertical_align_, "middle");
    }

    void get_content_size(litehtml::size &sz, litehtml::pixel_t) override {
        sz.width = (litehtml::pixel_t)box_w;
        sz.height = (litehtml::pixel_t)box_h;
    }

    void draw(litehtml::uint_ptr hdc, litehtml::pixel_t x, litehtml::pixel_t y,
              const litehtml::position *, const std::shared_ptr<litehtml::render_item> &ri) override;
};

class CravgContainer : public litehtml::document_container {
public:
    const cravg_api *api;
    LiteWebApp *app;
    FontPack *fp;
    int view_w = 700;
    int view_h = 460;
    std::string base_url;
    std::string page_title;
    std::string hover_url;
    std::string pending_nav;
    std::map<std::string, CachedImg> img_cache;
    std::map<std::string, std::string> css_cache;
    std::vector<std::string> pending_imgs;
    std::vector<std::string> pending_css;
    bool defer_net_subres = false;
    int net_css_fetched = 0;
    int net_img_fetched = 0;

    CravgContainer(const cravg_api *a, LiteWebApp *w, FontPack *f) : api(a), app(w), fp(f) {}

    void clear_images() {
        for (auto &kv : img_cache) {
            if (kv.second.surf > 0) api->gfx_free(kv.second.surf);
        }
        img_cache.clear();
        net_img_fetched = 0;
    }

    std::string resolve_url(const char *src, const char *base) const {
        std::string s = src ? src : "";
        if (s.empty()) return "";
        if (s.find("://") != std::string::npos || s.compare(0, 6, "about:") == 0) return s;
        std::string b = (base && *base) ? base : base_url;
        if (b.empty()) return s;
        if (s.size() >= 2 && s[0] == '/' && s[1] == '/') {
            size_t col = b.find(':');
            return (col != std::string::npos ? b.substr(0, col + 1) : "https:") + s;
        }
        litehtml::url bu(b);
        litehtml::url su(s);
        return litehtml::resolve(bu, su).str();
    }

    litehtml::uint_ptr create_font(const litehtml::font_description &descr, const litehtml::document *,
                                   litehtml::font_metrics *fm) override {
        FontHandle *fh = new FontHandle();
        int fam = 0;
        std::string fl = descr.family;
        for (char &ch : fl) ch = (char)tolower((unsigned char)ch);
        if (fl.find("mono") != std::string::npos || fl.find("courier") != std::string::npos ||
            fl.find("consolas") != std::string::npos) fam = 1;
        fh->bold = descr.weight >= 600 ? 1 : 0;
        fh->px_size = (int)(descr.size + 0.5f);
        if (fh->px_size < 10) fh->px_size = 10;
        if (fh->px_size > 36) fh->px_size = 36;
        fh->underline = (descr.decoration_line & litehtml::text_decoration_line_underline) ? 1 : 0;
        fh->linethrough = (descr.decoration_line & litehtml::text_decoration_line_line_through) ? 1 : 0;
        fh->face_idx = fp ? fp->pick_face(fam, fh->bold, fh->px_size) : -1;
        if (fm) {
            if (fp && fp->hdr && fh->face_idx >= 0) {
                const cfp_face &fc = fp->faces[fh->face_idx];
                fm->font_size = (litehtml::pixel_t)fc.px;
                fm->ascent = (litehtml::pixel_t)fc.ascent;
                fm->descent = (litehtml::pixel_t)fc.descent;
                fm->height = (litehtml::pixel_t)fc.line_h;
                fm->x_height = (litehtml::pixel_t)(fc.ascent * 6 / 10);
                fm->ch_width = (litehtml::pixel_t)fp->text_width(fh->face_idx, "0");
            } else {
                fm->font_size = 16; fm->ascent = 13; fm->descent = 3; fm->height = 16; fm->x_height = 9; fm->ch_width = 8;
            }
            fm->draw_spaces = true;
        }
        return (litehtml::uint_ptr)fh;
    }

    void delete_font(litehtml::uint_ptr hFont) override {
        delete reinterpret_cast<FontHandle *>(hFont);
    }

    litehtml::pixel_t text_width(const char *text, litehtml::uint_ptr hFont) override {
        FontHandle *fh = reinterpret_cast<FontHandle *>(hFont);
        if (!fh || !text) return 0;
        return (litehtml::pixel_t)(fp ? fp->text_width(fh->face_idx, text) : (int)strlen(text) * 8);
    }

    void draw_text(litehtml::uint_ptr hdc, const char *text, litehtml::uint_ptr hFont,
                   litehtml::web_color color, const litehtml::position &pos) override {
        DrawCtx *dc = reinterpret_cast<DrawCtx *>(hdc);
        FontHandle *fh = reinterpret_cast<FontHandle *>(hFont);
        if (!dc || !fh || !text || !*text) return;
        int x = dc->ox + (int)pos.x;
        int y = dc->oy + (int)pos.y - dc->scroll_y;
        Rect cl = dc->cur_clip();
        if (y + (int)pos.height < cl.y0 || y > cl.y1) return;
        cravg_u32 rgb = wc_to_rgb(color);
        if (fp && fp->hdr && fh->face_idx >= 0) {
            fp->draw_text(dc->px, dc->sw, dc->sh, cl.x0, cl.y0, cl.x1, cl.y1,
                          fh->face_idx, x, y, text, rgb, color.alpha);
            if (fh->underline) {
                int w = fp->text_width(fh->face_idx, text);
                int uy = y + (int)fp->faces[fh->face_idx].ascent + 1;
                dc->fill_rect(x, uy, w, 1, rgb, color.alpha);
            }
            if (fh->linethrough) {
                int w = fp->text_width(fh->face_idx, text);
                int ly = y + (int)fp->faces[fh->face_idx].ascent * 6 / 10;
                dc->fill_rect(x, ly, w, 1, rgb, color.alpha);
            }
        } else {
            api->gfx_target(dc->surf);
            api->gfx_clip(cl.x0, cl.y0, cl.x1 - cl.x0, cl.y1 - cl.y0);
            api->gfx_text(x, y, text, (int)strlen(text), rgb, 1);
        }
    }

    litehtml::pixel_t pt_to_px(float pt) const override { return pt * 96.0f / 72.0f; }
    litehtml::pixel_t get_default_font_size() const override { return 16.0f; }
    const char *get_default_font_name() const override { return "sans-serif"; }

    void draw_list_marker(litehtml::uint_ptr hdc, const litehtml::list_marker &marker) override {
        DrawCtx *dc = reinterpret_cast<DrawCtx *>(hdc);
        if (!dc) return;
        int x = dc->ox + (int)marker.pos.x;
        int y = dc->oy + (int)marker.pos.y - dc->scroll_y;
        cravg_u32 rgb = wc_to_rgb(marker.color);
        if (marker.marker_type == litehtml::list_style_type_disc ||
            marker.marker_type == litehtml::list_style_type_circle ||
            marker.marker_type == litehtml::list_style_type_square) {
            int sz = (int)marker.pos.width;
            if (sz < 4) sz = 5;
            if (sz > 8) sz = 8;
            dc->fill_rect(x, y + 4, sz, sz, rgb, marker.color.alpha);
        }
    }

    void load_image(const char *src, const char *baseurl, bool) override {
        std::string full = resolve_url(src, baseurl);
        if (full.empty()) return;
        auto it = img_cache.find(full);
        if (it != img_cache.end()) return;
        CachedImg ci;
        ci.tried = true;
        if (full.compare(0, 7, "file://") == 0) {
            std::string p = full.substr(7);
            cravg_u32 sz = 0;
            cravg_u8 *d = api->fs_read_alloc ? api->fs_read_alloc(p.c_str(), &sz) : nullptr;
            if (d && sz > 0) {
                int sf = decode_any_img(api, d, sz, &ci.w, &ci.h);
                if (sf > 0) ci.surf = sf;
                api->free(d);
            } else if (!api->fs_read_alloc) {
                static cravg_u8 fbuf[8192];
                int n = api->fs_read(p.c_str(), fbuf, sizeof fbuf);
                if (n > 0) {
                    int sf = decode_any_img(api, fbuf, (cravg_u32)n, &ci.w, &ci.h);
                    if (sf > 0) ci.surf = sf;
                }
            }
        } else if (full.compare(0, 6, "iso://") == 0) {
            cravg_u32 sz = 0;
            cravg_u8 *d = api->iso_read_alloc(full.substr(6).c_str(), &sz);
            if (d) {
                int sf = decode_any_img(api, d, sz, &ci.w, &ci.h);
                if (sf > 0) ci.surf = sf;
                api->free(d);
            }
        } else if ((full.compare(0, 7, "http://") == 0 || full.compare(0, 8, "https://") == 0) && net_img_fetched < 10) {
            /* пропускаем SVG/ICO — декодируем PNG/JPEG/GIF/WebP/BMP */
            std::string lo = full;
            for (char &ch : lo) ch = (char)tolower((unsigned char)ch);
            if (lo.find(".svg") == std::string::npos && lo.find(".ico") == std::string::npos) {
                net_img_fetched++;
                if (defer_net_subres) {
                    pending_imgs.push_back(full);
                } else {
                    cravg_u32 sz = 0; int st = 0; char ct[48];
                    cravg_u8 *d = api->http_get(full.c_str(), &sz, &st, ct, sizeof ct);
                    if (d && st == 200 && sz > 0) {
                        int sf = decode_any_img(api, d, sz, &ci.w, &ci.h);
                        if (sf > 0) ci.surf = sf;
                    }
                    if (d) api->free(d);
                }
            }
        }
        img_cache[full] = ci;
    }

    void get_image_size(const char *src, const char *baseurl, litehtml::size &sz) override {
        std::string full = resolve_url(src, baseurl);
        auto it = img_cache.find(full);
        if (it != img_cache.end() && it->second.surf > 0) {
            sz.width = (litehtml::pixel_t)it->second.w;
            sz.height = (litehtml::pixel_t)it->second.h;
        } else {
            sz.width = 0; sz.height = 0;
        }
    }

    void draw_image(litehtml::uint_ptr hdc, const litehtml::background_layer &layer,
                    const std::string &url, const std::string &base) override {
        DrawCtx *dc = reinterpret_cast<DrawCtx *>(hdc);
        if (!dc) return;
        std::string full = resolve_url(url.c_str(), base.c_str());
        auto it = img_cache.find(full);
        if (it == img_cache.end() || it->second.surf <= 0) return;
        int x = dc->ox + (int)layer.origin_box.x;
        int y = dc->oy + (int)layer.origin_box.y - dc->scroll_y;
        int w = (int)layer.origin_box.width;
        int h = (int)layer.origin_box.height;
        if (w <= 0 || h <= 0) return;
        Rect cl = dc->cur_clip();
        if (y + h < cl.y0 || y > cl.y1) return;
        api->gfx_target(dc->surf);
        api->gfx_clip(cl.x0, cl.y0, cl.x1 - cl.x0, cl.y1 - cl.y0);
        if (w == it->second.w && h == it->second.h) api->gfx_blit(it->second.surf, x, y, 0, 0, w, h, 255);
        else api->gfx_scale(it->second.surf, x, y, w, h, 255);
    }

    void draw_solid_fill(litehtml::uint_ptr hdc, const litehtml::background_layer &layer,
                         const litehtml::web_color &color) override {
        DrawCtx *dc = reinterpret_cast<DrawCtx *>(hdc);
        if (!dc || color.alpha == 0) return;
        int x = dc->ox + (int)layer.clip_box.x;
        int y = dc->oy + (int)layer.clip_box.y - dc->scroll_y;
        dc->fill_rect(x, y, (int)layer.clip_box.width, (int)layer.clip_box.height, wc_to_rgb(color), color.alpha);
    }

    void draw_linear_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer &layer,
                              const litehtml::background_layer::linear_gradient &grad) override {
        DrawCtx *dc = reinterpret_cast<DrawCtx *>(hdc);
        if (!dc || grad.color_points.empty()) return;
        int x = dc->ox + (int)layer.clip_box.x;
        int y = dc->oy + (int)layer.clip_box.y - dc->scroll_y;
        int w = (int)layer.clip_box.width;
        int h = (int)layer.clip_box.height;
        if (w <= 0 || h <= 0) return;
        const auto &c0 = grad.color_points.front().color;
        const auto &c1 = grad.color_points.back().color;
        Rect cl = dc->cur_clip();
        int x0 = x > cl.x0 ? x : cl.x0, y0 = y > cl.y0 ? y : cl.y0;
        int x1 = (x + w) < cl.x1 ? (x + w) : cl.x1, y1 = (y + h) < cl.y1 ? (y + h) : cl.y1;
        if (x0 >= x1 || y0 >= y1) return;
        bool horiz = fabs(grad.end.x - grad.start.x) > fabs(grad.end.y - grad.start.y);
        for (int py = y0; py < y1; py++) {
            cravg_u32 *row = dc->px + py * dc->sw;
            for (int px_i = x0; px_i < x1; px_i++) {
                int num = horiz ? (px_i - x) : (py - y);
                int den = horiz ? (w > 1 ? w - 1 : 1) : (h > 1 ? h - 1 : 1);
                if (num < 0) num = 0;
                if (num > den) num = den;
                cravg_u32 r = (cravg_u32)c0.red + (cravg_u32)(((int)c1.red - (int)c0.red) * num / den);
                cravg_u32 g = (cravg_u32)c0.green + (cravg_u32)(((int)c1.green - (int)c0.green) * num / den);
                cravg_u32 b = (cravg_u32)c0.blue + (cravg_u32)(((int)c1.blue - (int)c0.blue) * num / den);
                row[px_i] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
    }

    void draw_radial_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer &layer,
                              const litehtml::background_layer::radial_gradient &grad) override {
        if (!grad.color_points.empty()) draw_solid_fill(hdc, layer, grad.color_points.front().color);
    }

    void draw_conic_gradient(litehtml::uint_ptr hdc, const litehtml::background_layer &layer,
                             const litehtml::background_layer::conic_gradient &grad) override {
        if (!grad.color_points.empty()) draw_solid_fill(hdc, layer, grad.color_points.front().color);
    }

    void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders &borders,
                      const litehtml::position &draw_pos, bool) override {
        DrawCtx *dc = reinterpret_cast<DrawCtx *>(hdc);
        if (!dc) return;
        int x = dc->ox + (int)draw_pos.x;
        int y = dc->oy + (int)draw_pos.y - dc->scroll_y;
        int w = (int)draw_pos.width;
        int h = (int)draw_pos.height;
        if (borders.top.width > 0 && borders.top.style > litehtml::border_style_hidden)
            dc->fill_rect(x, y, w, (int)borders.top.width, wc_to_rgb(borders.top.color), borders.top.color.alpha);
        if (borders.bottom.width > 0 && borders.bottom.style > litehtml::border_style_hidden)
            dc->fill_rect(x, y + h - (int)borders.bottom.width, w, (int)borders.bottom.width, wc_to_rgb(borders.bottom.color), borders.bottom.color.alpha);
        if (borders.left.width > 0 && borders.left.style > litehtml::border_style_hidden)
            dc->fill_rect(x, y, (int)borders.left.width, h, wc_to_rgb(borders.left.color), borders.left.color.alpha);
        if (borders.right.width > 0 && borders.right.style > litehtml::border_style_hidden)
            dc->fill_rect(x + w - (int)borders.right.width, y, (int)borders.right.width, h, wc_to_rgb(borders.right.color), borders.right.color.alpha);
    }

    void set_caption(const char *caption) override { page_title = caption ? caption : ""; }
    void set_base_url(const char *bu) override { if (bu && *bu) base_url = bu; }
    void link(const std::shared_ptr<litehtml::document> &, const litehtml::element::ptr &) override {}

    void on_anchor_click(const char *url, const litehtml::element::ptr &) override {
        if (url && *url) pending_nav = resolve_url(url, base_url.c_str());
    }

    bool on_element_click(const litehtml::element::ptr &el) override;

    void on_mouse_event(const litehtml::element::ptr &el, litehtml::mouse_event event) override {
        if (event == litehtml::mouse_event_enter && el) {
            auto cur = el;
            while (cur) {
                const char *href = cur->get_attr("href");
                if (href && *href) { hover_url = resolve_url(href, base_url.c_str()); return; }
                cur = cur->parent();
            }
        } else if (event == litehtml::mouse_event_leave) {
            hover_url.clear();
        }
    }

    void set_cursor(const char *) override {}

    void transform_text(litehtml::string &text, litehtml::text_transform tt) override {
        if (tt == litehtml::text_transform_uppercase) {
            for (char &ch : text) ch = (char)toupper((unsigned char)ch);
        } else if (tt == litehtml::text_transform_lowercase) {
            for (char &ch : text) ch = (char)tolower((unsigned char)ch);
        }
    }

    void import_css(litehtml::string &text, const litehtml::string &url, litehtml::string &baseurl) override {
        std::string full = resolve_url(url.c_str(), baseurl.c_str());
        if (full.empty()) return;
        auto it = css_cache.find(full);
        if (it != css_cache.end()) { text = it->second; return; }
        if ((full.compare(0, 7, "http://") == 0 || full.compare(0, 8, "https://") == 0) && net_css_fetched < 2) {
            /* пропускаем огромные бандлы load.php (тысячи селекторов), чтобы крупные сайты рендерились мгновенно */
            if (full.find("load.php") != std::string::npos) return;
            net_css_fetched++;
            if (defer_net_subres) {
                pending_css.push_back(full);
            } else {
                cravg_u32 sz = 0; int st = 0; char ct[48];
                cravg_u8 *d = api->http_get(full.c_str(), &sz, &st, ct, sizeof ct);
                if (d && st == 200 && sz > 0 && sz <= 48u * 1024u) {
                    text.assign((const char *)d, sz);
                    css_cache[full] = text;
                }
                if (d) api->free(d);
            }
        }
    }

    void set_clip(const litehtml::position &, const litehtml::border_radiuses &) override {}
    void del_clip() override {}

    void get_viewport(litehtml::position &viewport) const override {
        viewport.x = 0; viewport.y = 0;
        viewport.width = (litehtml::pixel_t)view_w;
        viewport.height = (litehtml::pixel_t)view_h;
    }

    litehtml::element::ptr create_element(const char *tag_name, const litehtml::string_map &attributes,
                                          const std::shared_ptr<litehtml::document> &doc) override {
        if (tag_name && strcasecmp(tag_name, "input") == 0) {
            return std::make_shared<FormControlEl>(doc, app, tag_name, attributes);
        }
        return nullptr;
    }

    void get_media_features(litehtml::media_features &media) const override {
        media.type = litehtml::media_type_screen;
        media.width = (litehtml::pixel_t)view_w;
        media.height = (litehtml::pixel_t)view_h;
        media.device_width = 1024;
        media.device_height = 768;
        media.color = 8;
        media.resolution = 96;
    }

    void get_language(litehtml::string &language, litehtml::string &culture) const override {
        language = "ru"; culture = "RU";
    }
};

struct BtnHit { int x, y, w, h; const char *lbl; cravg_u32 bg; int act; };
struct TabHit { int x, w, idx, close_x; };

struct TabState {
    std::string url = "about:start";
    std::string title = "Start Page";
    std::string status = "ready";
    std::vector<std::string> hist;
    int hist_idx = -1;
    int scroll_y = 0;
};

struct PageCacheEntry {
    std::string url;
    std::string final_url;
    std::string ctype;
    std::string body;
    int status = 200;
};

/* Препроцессор современного CSS (идея из Cravgoser): подстановка var(--x, fallback) и display:grid -> flex */
static std::string preprocess_css(const std::string &in, std::map<std::string, std::string> &vars) {
    if (in.empty()) return in;
    /* 1. Собираем определения --name: value; */
    size_t n = in.size();
    for (size_t i = 0; i + 4 < n; i++) {
        if (in[i] == '-' && in[i + 1] == '-' && (i == 0 || !isalnum((unsigned char)in[i - 1]))) {
            size_t j = i + 2;
            while (j < n && (isalnum((unsigned char)in[j]) || in[j] == '-' || in[j] == '_')) j++;
            size_t k = j;
            while (k < n && isspace((unsigned char)in[k])) k++;
            if (k < n && in[k] == ':' && j > i + 2) {
                std::string name = in.substr(i, j - i);
                k++;
                while (k < n && isspace((unsigned char)in[k])) k++;
                size_t v0 = k;
                while (k < n && in[k] != ';' && in[k] != '}') k++;
                size_t v1 = k;
                while (v1 > v0 && isspace((unsigned char)in[v1 - 1])) v1--;
                if (v1 > v0 && v1 - v0 < 96 && vars.size() < 256) {
                    std::string val = in.substr(v0, v1 - v0);
                    if (val.find("var(") == std::string::npos) vars[name] = val;
                }
                i = k;
            }
        }
    }
    /* 2. Подставляем var(--name[, fallback]) и display: grid -> display: flex */
    std::string out;
    out.reserve(in.size() + 128);
    for (size_t i = 0; i < n; ) {
        if (i + 4 < n && (in[i] == 'v' || in[i] == 'V') && strncasecmp(in.c_str() + i, "var(", 4) == 0) {
            size_t p = i + 4;
            int depth = 1;
            size_t comma = std::string::npos;
            while (p < n && depth > 0) {
                if (in[p] == '(') depth++;
                else if (in[p] == ')') { depth--; if (depth == 0) break; }
                else if (in[p] == ',' && depth == 1 && comma == std::string::npos) comma = p;
                p++;
            }
            if (p < n && depth == 0) {
                size_t n0 = i + 4, n1 = (comma != std::string::npos ? comma : p);
                while (n0 < n1 && isspace((unsigned char)in[n0])) n0++;
                while (n1 > n0 && isspace((unsigned char)in[n1 - 1])) n1--;
                std::string vn = in.substr(n0, n1 - n0);
                auto it = vars.find(vn);
                if (it != vars.end()) {
                    out += it->second;
                } else if (comma != std::string::npos) {
                    size_t f0 = comma + 1, f1 = p;
                    while (f0 < f1 && isspace((unsigned char)in[f0])) f0++;
                    while (f1 > f0 && isspace((unsigned char)in[f1 - 1])) f1--;
                    out.append(in, f0, f1 - f0);
                } else {
                    out += "inherit";
                }
                i = p + 1;
                continue;
            }
        }
        if (i + 12 < n && (in[i] == 'd' || in[i] == 'D') && strncasecmp(in.c_str() + i, "display", 7) == 0) {
            size_t p = i + 7;
            while (p < n && isspace((unsigned char)in[p])) p++;
            if (p < n && in[p] == ':') {
                p++;
                while (p < n && isspace((unsigned char)in[p])) p++;
                if (p + 4 <= n && strncasecmp(in.c_str() + p, "grid", 4) == 0 &&
                    (p + 4 == n || !isalnum((unsigned char)in[p + 4]))) {
                    out += "display:flex;flex-wrap:wrap";
                    i = p + 4;
                    continue;
                }
                if (p + 11 <= n && strncasecmp(in.c_str() + p, "inline-grid", 11) == 0 &&
                    (p + 11 == n || !isalnum((unsigned char)in[p + 11]))) {
                    out += "display:inline-flex;flex-wrap:wrap";
                    i = p + 11;
                    continue;
                }
            }
        }
        out.push_back(in[i++]);
    }
    return out;
}

class LiteWebApp {
public:
    const cravg_api *api;
    FontPack fp;
    CravgContainer container;
    litehtml::document::ptr doc;
    FormControlEl *focused_input = nullptr;

    int win_w = 780;
    int win_h = 540;
    static const int TAB_H = 24;
    static const int TH = 32;
    static const int TOP_H = TAB_H + TH;
    static const int BH = 22;
    static const int SB = 12;

    /* Офскрин-кэш отрендеренного документа (убирает фризы при загрузке и наведении мыши!) */
    int doc_surf = -1;
    int doc_surf_w = 0;
    int doc_surf_h = 0;
    bool doc_dirty = true;
    cravg_u32 last_hover_ms = 0;
    cravg_u32 last_prog_ms = 0;

    /* Вкладки (как в Cravgoser) + LRU-кэш страниц */
    std::vector<TabState> tabs;
    int active_tab = 0;
    std::vector<TabHit> tab_hits;
    int plus_tab_x = 0;
    std::vector<PageCacheEntry> page_cache;
    std::map<std::string, std::string> css_vars;

    std::string cur_url;
    std::string url_buf;
    bool url_focus = false;
    bool url_sel_all = false;
    std::string status_msg = "ready";
    std::string page_status_msg = "ready";
    int scroll_y = 0;
    int doc_h = 0;

    enum FetchKind { FETCH_NONE = 0, FETCH_PAGE = 1, FETCH_CSS = 2, FETCH_IMG = 3 };
    bool use_async = false;
    FetchKind fetch_kind = FETCH_NONE;
    std::string fetch_url;
    std::string fetch_phase;
    cravg_u32 fetch_rx = 0;
    int fetch_anim = 0;
    std::string last_html;
    bool css_updated = false;
    int sub_done = 0, sub_total = 0;

    /* Отложенный парсинг крупных HTML на следующий тик, чтобы UI успел показать "Rendering..." */
    bool has_pending_parse = false;
    std::string pending_parse_html;
    std::string pending_parse_url;
    std::string pending_parse_status;

    /* Поиск по странице (Ctrl+F) и закладки */
    bool find_open = false;
    std::string find_buf;
    int find_matches = 0;
    int find_idx = 0;

    std::vector<std::string> hist;
    int hist_idx = -1;
    std::vector<BtnHit> btns;
    int url_x = 0, url_w = 200;

    explicit LiteWebApp(const cravg_api *a) : api(a), container(a, this, &fp) {
        fp.load(api, "/share/fonts.cfp");
        tabs.push_back(TabState{});
        active_tab = 0;
    }

    ~LiteWebApp() {
        cancel_fetch();
        if (doc_surf > 0 && api && api->gfx_free) { api->gfx_free(doc_surf); doc_surf = -1; }
        doc.reset();
        container.clear_images();
        fp.unload(api);
    }

    void cancel_fetch() {
        if (fetch_kind != FETCH_NONE && api && api->http_async_cancel) {
            api->http_async_cancel();
        }
        fetch_kind = FETCH_NONE;
        fetch_url.clear();
        fetch_phase.clear();
        fetch_rx = 0;
        has_pending_parse = false;
        pending_parse_html.clear();
        pending_parse_url.clear();
        container.pending_imgs.clear();
        container.pending_css.clear();
        sub_done = sub_total = 0;
        css_updated = false;
    }

    void sync_tab_from_cur() {
        if (active_tab < 0 || active_tab >= (int)tabs.size()) return;
        TabState &t = tabs[(size_t)active_tab];
        t.url = cur_url;
        t.title = container.page_title.empty() ? cur_url : container.page_title;
        if (t.title.empty()) t.title = "New Tab";
        t.status = page_status_msg;
        t.hist = hist;
        t.hist_idx = hist_idx;
        t.scroll_y = scroll_y;
    }

    void switch_tab(int idx) {
        if (idx < 0 || idx >= (int)tabs.size() || idx == active_tab) return;
        cancel_fetch();
        sync_tab_from_cur();
        active_tab = idx;
        TabState t = tabs[(size_t)idx];
        hist = t.hist;
        hist_idx = t.hist_idx;
        int want_scroll = t.scroll_y;
        navigate(t.url.empty() ? "about:start" : t.url, false, false);
        scroll_y = want_scroll;
        clamp_scroll();
        doc_dirty = true;
    }

    void new_tab(const std::string &u = "about:start") {
        if (tabs.size() >= 6) return;
        cancel_fetch();
        sync_tab_from_cur();
        TabState nt; nt.url = u; nt.title = "New Tab";
        tabs.push_back(nt);
        active_tab = (int)tabs.size() - 1;
        hist.clear(); hist_idx = -1; scroll_y = 0;
        navigate(u, true, false);
    }

    void close_tab(int idx) {
        if (idx < 0 || idx >= (int)tabs.size()) return;
        if (tabs.size() <= 1) { navigate("about:start", true, false); return; }
        cancel_fetch();
        bool was_cur = (idx == active_tab);
        tabs.erase(tabs.begin() + idx);
        if (active_tab >= (int)tabs.size()) active_tab = (int)tabs.size() - 1;
        else if (idx < active_tab) active_tab--;
        if (was_cur) {
            TabState t = tabs[(size_t)active_tab];
            hist = t.hist; hist_idx = t.hist_idx;
            int ws = t.scroll_y;
            navigate(t.url.empty() ? "about:start" : t.url, false, false);
            scroll_y = ws; clamp_scroll(); doc_dirty = true;
        }
    }

    const PageCacheEntry *cache_find(const std::string &u) const {
        for (const auto &e : page_cache) {
            if (e.url == u || e.final_url == u) return &e;
        }
        return nullptr;
    }

    void cache_put(const std::string &u, const std::string &fu, int st, const std::string &ct, const std::string &body) {
        if (body.empty() || body.size() > 768u * 1024u) return;
        for (size_t i = 0; i < page_cache.size(); i++) {
            if (page_cache[i].url == u || page_cache[i].final_url == fu) {
                page_cache.erase(page_cache.begin() + (ptrdiff_t)i);
                break;
            }
        }
        size_t tot = body.size();
        for (const auto &e : page_cache) tot += e.body.size();
        while (!page_cache.empty() && (page_cache.size() >= 8 || tot > 4u * 1024u * 1024u)) {
            tot -= page_cache.front().body.size();
            page_cache.erase(page_cache.begin());
        }
        page_cache.push_back({u, fu, ct, body, st});
    }

    static std::string html_escape(const std::string &s) {
        std::string r;
        r.reserve(s.size());
        for (char c : s) {
            if (c == '&') r += "&amp;";
            else if (c == '<') r += "&lt;";
            else if (c == '>') r += "&gt;";
            else r.push_back(c);
        }
        return r;
    }

    std::string strip_heavy_tags(const std::string &in) {
        std::string out;
        const size_t MAX_HTML = 196608; /* 192 KiB: держит DOM компактным и быстрым даже на огромных статьях */
        out.reserve(in.size() < MAX_HTML ? in.size() : MAX_HTML);
        size_t i = 0, n = in.size();
        auto match_ci = [&](size_t pos, const char *kw) -> bool {
            for (size_t k = 0; kw[k]; k++) {
                if (pos + k >= n || tolower((unsigned char)in[pos + k]) != kw[k]) return false;
            }
            return true;
        };
        auto skip_until = [&](const char *end_tag) {
            size_t el = strlen(end_tag);
            while (i < n) {
                if (in[i] == '<' && match_ci(i, end_tag)) {
                    i += el;
                    while (i < n && in[i] != '>') i++;
                    if (i < n) i++;
                    return;
                }
                i++;
            }
        };
        while (i < n && out.size() < MAX_HTML) {
            if (in[i] == '<') {
                if (i + 3 < n && in[i + 1] == '!' && in[i + 2] == '-' && in[i + 3] == '-') {
                    i += 4;
                    while (i + 2 < n && !(in[i] == '-' && in[i + 1] == '-' && in[i + 2] == '>')) i++;
                    i = (i + 2 < n) ? (i + 3) : n;
                    continue;
                }
                if (match_ci(i, "<script")) { skip_until("</script"); continue; }
                if (match_ci(i, "<svg")) { skip_until("</svg"); continue; }
                if (match_ci(i, "<noscript")) { skip_until("</noscript"); continue; }
                if (match_ci(i, "<template")) { skip_until("</template"); continue; }
                if (match_ci(i, "<style")) {
                    size_t gt = in.find('>', i);
                    if (gt != std::string::npos) {
                        size_t s0 = gt + 1, s1 = s0;
                        while (s1 < n && !(in[s1] == '<' && match_ci(s1, "</style"))) s1++;
                        out.append(in, i, s0 - i);
                        if (s1 > s0 && s1 - s0 <= 49152) {
                            out += preprocess_css(in.substr(s0, s1 - s0), css_vars);
                        }
                        out += "</style>";
                        size_t end_gt = in.find('>', s1);
                        i = (end_gt != std::string::npos) ? (end_gt + 1) : n;
                        continue;
                    }
                }
            }
            out.push_back(in[i++]);
        }
        return out;
    }

    void set_html(const std::string &html, const std::string &url, bool keep_images = false) {
        focused_input = nullptr;
        if (!keep_images) {
            container.clear_images();
            container.pending_imgs.clear();
            container.pending_css.clear();
            css_vars.clear();
        }
        container.net_css_fetched = 0;
        container.defer_net_subres = use_async;
        container.base_url = url;
        container.page_title.clear();
        container.view_w = win_w - SB;
        container.view_h = win_h - TOP_H - BH;
        std::string clean = keep_images ? html : strip_heavy_tags(html);
        last_html = clean;
        doc.reset();
        doc = litehtml::document::createFromString(clean.c_str(), &container, MASTER_CSS);
        container.defer_net_subres = false;
        if (doc) {
            doc->render((litehtml::pixel_t)(win_w - SB));
            doc_h = (int)doc->height();
        } else {
            doc_h = 0;
        }
        if (!keep_images) scroll_y = 0;
        else clamp_scroll();
        doc_dirty = true;
        sub_done = 0;
        sub_total = (int)(container.pending_css.size() + container.pending_imgs.size());
        sync_tab_from_cur();
    }

    void show_net_error(const std::string &url, int st, const char *detail) {
        std::string msg = (detail && *detail) ? detail : ("Network unreachable or TLS/HTTP error (status " + std::to_string(st) + ").");
        std::string errp = "<!DOCTYPE html><html><head><title>Connection Error</title></head><body>"
                           "<h2>Cannot open URL</h2><p><code>" + html_escape(url) + "</code></p>"
                           "<p>" + html_escape(msg) + (st ? (" (HTTP " + std::to_string(st) + ")") : "") + "</p>"
                           "<p><a href=\"about:start\">Return to Start Page</a> &bull; <a href=\"about:demo\">Offline CSS3 Demo</a></p></body></html>";
        set_html(errp, url);
        page_status_msg = status_msg = msg;
    }

    static bool is_img_ext(const std::string &s) {
        auto ew = [&](const char *suf) { size_t l = strlen(suf); return s.size() >= l && strcasecmp(s.c_str() + s.size() - l, suf) == 0; };
        return ew(".png") || ew(".jpg") || ew(".jpeg") || ew(".gif") || ew(".webp") || ew(".bmp");
    }
    static bool is_media_ext(const std::string &s) {
        auto ew = [&](const char *suf) { size_t l = strlen(suf); return s.size() >= l && strcasecmp(s.c_str() + s.size() - l, suf) == 0; };
        return ew(".mp3") || ew(".wav") || ew(".ogg") || ew(".mpg") || ew(".mpeg") || ew(".cva");
    }
    static std::string sanitize_fname(const std::string &url, const std::string &ctype) {
        std::string u = url;
        size_t q = u.find_first_of("?#");
        if (q != std::string::npos) u = u.substr(0, q);
        size_t slash = u.rfind('/');
        std::string raw = (slash != std::string::npos && slash + 1 < u.size()) ? u.substr(slash + 1) : "download";
        std::string fn;
        for (char c : raw) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_') fn.push_back(c);
            else if (fn.empty() || fn.back() != '_') fn.push_back('_');
        }
        while (!fn.empty() && fn[0] == '.') fn.erase(fn.begin());
        if (fn.empty()) fn = "download";
        if (fn.find('.') == std::string::npos) {
            if (ctype.find("png") != std::string::npos) fn += ".png";
            else if (ctype.find("jpeg") != std::string::npos || ctype.find("jpg") != std::string::npos) fn += ".jpg";
            else if (ctype.find("webp") != std::string::npos) fn += ".webp";
            else if (ctype.find("gif") != std::string::npos) fn += ".gif";
            else if (ctype.find("bmp") != std::string::npos) fn += ".bmp";
            else if (ctype.find("mpeg") != std::string::npos && ctype.find("audio") != std::string::npos) fn += ".mp3";
            else if (ctype.find("video/mpeg") != std::string::npos) fn += ".mpg";
            else if (ctype.find("ogg") != std::string::npos) fn += ".ogg";
            else if (ctype.find("wav") != std::string::npos) fn += ".wav";
            else fn += ".bin";
        }
        if (fn.size() > 44) {
            size_t dot = fn.rfind('.');
            std::string ext = (dot != std::string::npos && fn.size() - dot <= 6) ? fn.substr(dot) : "";
            fn = fn.substr(0, 44 - ext.size()) + ext;
        }
        return fn;
    }

    bool is_bookmarked(const std::string &u) {
        if (!api->fs_read_alloc || !api->fs_exists("/etc/liteweb.bm")) return false;
        cravg_u32 sz = 0;
        cravg_u8 *d = api->fs_read_alloc("/etc/liteweb.bm", &sz);
        if (!d) return false;
        std::string s((const char *)d, sz);
        api->free(d);
        return s.find("|" + u + "\n") != std::string::npos;
    }

    void toggle_bookmark() {
        if (cur_url.empty()) return;
        if (!api->fs_exists("/etc")) api->fs_mkdir("/etc");
        std::string cur;
        if (api->fs_read_alloc && api->fs_exists("/etc/liteweb.bm")) {
            cravg_u32 sz = 0;
            cravg_u8 *d = api->fs_read_alloc("/etc/liteweb.bm", &sz);
            if (d) { cur.assign((const char *)d, sz); api->free(d); }
        }
        std::string needle = "|" + cur_url + "\n";
        size_t pos = cur.find(needle);
        if (pos != std::string::npos) {
            size_t ls = cur.rfind('\n', pos);
            ls = (ls == std::string::npos) ? 0 : ls + 1;
            cur.erase(ls, pos + needle.size() - ls);
            api->fs_write("/etc/liteweb.bm", cur.data(), (int)cur.size(), 0);
            status_msg = "Bookmark removed";
        } else {
            std::string ttl = container.page_title.empty() ? cur_url : container.page_title;
            for (char &c : ttl) if (c == '|' || c == '\n' || c == '\r') c = ' ';
            cur += ttl + "|" + cur_url + "\n";
            api->fs_write("/etc/liteweb.bm", cur.data(), (int)cur.size(), 0);
            status_msg = "Bookmarked: " + ttl;
        }
    }

    std::string build_downloads_html() {
        std::string h = "<!DOCTYPE html><html><head><title>Downloads</title><style>"
                        "body{font-family:sans-serif;margin:14px;background:#f8fafc;color:#0f172a;}"
                        "table{width:100%;border-collapse:collapse;background:#fff;}"
                        "th{background:#1e293b;color:#fff;padding:6px;text-align:left;}"
                        "td{border-bottom:1px solid #cbd5e1;padding:6px;font-size:14px;}"
                        ".btn{display:inline-block;padding:2px 8px;background:#2563eb;color:#fff;text-decoration:none;margin-right:4px;}"
                        ".del{background:#dc2626;}</style></head><body>"
                        "<h2>Downloads (/downloads)</h2>"
                        "<p><a href=\"about:start\">&larr; Start</a> &bull; <a href=\"about:bookmarks\">Bookmarks</a></p>";
        if (api->fs_list_dir) {
            char lbuf[2048];
            int cnt = api->fs_list_dir("/downloads", lbuf, (int)sizeof lbuf);
            if (cnt > 0) {
                h += "<table><tr><th>File</th><th>Actions</th></tr>";
                const char *p = lbuf;
                while (*p) {
                    std::string nm;
                    while (*p && *p != '\n') nm.push_back(*p++);
                    if (*p == '\n') p++;
                    if (nm.empty() || nm.back() == '/') continue;
                    std::string full = "/downloads/" + nm;
                    h += "<tr><td><b>" + html_escape(nm) + "</b></td><td>";
                    if (is_img_ext(nm)) {
                        h += "<a class=\"btn\" href=\"cravg://open?app=cravgview&path=" + html_escape(full) + "\">Open in CravgView</a>";
                    } else if (is_media_ext(nm)) {
                        h += "<a class=\"btn\" href=\"cravg://open?app=cravgmedia&path=" + html_escape(full) + "\">Play in CravgMedia</a>";
                    } else {
                        h += "<a class=\"btn\" href=\"file://" + html_escape(full) + "\">View</a>";
                    }
                    h += "<a class=\"btn del\" href=\"cravg://del?path=" + html_escape(full) + "\">Delete</a></td></tr>";
                }
                h += "</table>";
            } else {
                h += "<p><i>No downloaded files yet. Click any image/MP3/OGG/MPEG-1/STP link or right-click an image to save!</i></p>";
            }
        }
        h += "</body></html>";
        return h;
    }

    std::string build_bookmarks_html() {
        std::string h = "<!DOCTYPE html><html><head><title>Bookmarks</title><style>"
                        "body{font-family:sans-serif;margin:14px;background:#f8fafc;color:#0f172a;}"
                        "li{margin:6px 0;font-size:15px;}.del{color:#dc2626;margin-left:8px;font-size:12px;}</style></head><body>"
                        "<h2>Bookmarks (/etc/liteweb.bm)</h2>"
                        "<p><a href=\"about:start\">&larr; Start</a> &bull; <a href=\"about:downloads\">Downloads</a></p><ul>";
        int cnt = 0;
        if (api->fs_read_alloc && api->fs_exists("/etc/liteweb.bm")) {
            cravg_u32 sz = 0;
            cravg_u8 *d = api->fs_read_alloc("/etc/liteweb.bm", &sz);
            if (d) {
                std::string s((const char *)d, sz);
                api->free(d);
                size_t p = 0;
                while (p < s.size()) {
                    size_t nl = s.find('\n', p);
                    if (nl == std::string::npos) nl = s.size();
                    std::string line = s.substr(p, nl - p);
                    p = nl + 1;
                    size_t bar = line.find('|');
                    if (bar != std::string::npos && bar + 1 < line.size()) {
                        std::string ttl = line.substr(0, bar);
                        std::string u = line.substr(bar + 1);
                        h += "<li><a href=\"" + html_escape(u) + "\">" + html_escape(ttl) + "</a> "
                             "<small>(" + html_escape(u) + ")</small>"
                             "<a class=\"del\" href=\"cravg://bmdel?idx=" + std::to_string(cnt) + "\">[remove]</a></li>";
                        cnt++;
                    }
                }
            }
        }
        if (cnt == 0) h += "<li><i>No bookmarks yet. Click the [*] button in the toolbar to bookmark any page!</i></li>";
        h += "</ul></body></html>";
        return h;
    }

    void run_find(bool next_match) {
        if (find_buf.empty() || last_html.empty()) { find_matches = 0; find_idx = 0; return; }
        std::string hay = last_html, ndl = find_buf;
        for (char &c : hay) c = (char)tolower((unsigned char)c);
        for (char &c : ndl) c = (char)tolower((unsigned char)c);
        /* Считаем вхождения вне HTML-тегов */
        std::vector<size_t> hits;
        bool in_tag = false;
        for (size_t i = 0; i < hay.size(); i++) {
            if (hay[i] == '<') { in_tag = true; continue; }
            if (hay[i] == '>') { in_tag = false; continue; }
            if (!in_tag && i + ndl.size() <= hay.size() && hay.compare(i, ndl.size(), ndl) == 0) {
                hits.push_back(i);
                i += ndl.size() - 1;
            }
        }
        find_matches = (int)hits.size();
        if (find_matches == 0) { find_idx = 0; status_msg = "Find: 0 matches for '" + find_buf + "'"; return; }
        if (next_match) find_idx = (find_idx + 1) % find_matches;
        else if (find_idx >= find_matches) find_idx = 0;
        int vh = win_h - TOP_H - BH;
        if (doc_h > vh && !hay.empty()) {
            scroll_y = (int)((long long)hits[(size_t)find_idx] * (doc_h - vh) / (long long)hay.size());
            clamp_scroll();
            doc_dirty = true;
        }
        status_msg = "Find '" + find_buf + "': match " + std::to_string(find_idx + 1) + "/" + std::to_string(find_matches);
    }

    void finish_http_page(const std::string &url, const cravg_u8 *body, cravg_u32 sz, int st, const char *ct, bool from_cache = false) {
        if (!body || sz == 0) {
            show_net_error(url, st, nullptr);
            return;
        }
        std::string ctype = ct ? ct : "";
        for (char &ch : ctype) ch = (char)tolower((unsigned char)ch);
        bool is_img = (ctype.find("image/") != std::string::npos) || is_img_ext(url);
        bool is_med = (ctype.find("audio/") != std::string::npos) || (ctype.find("video/") != std::string::npos) || is_media_ext(url);
        auto ends_with = [&](const char *suf) {
            size_t sl = strlen(suf);
            return url.size() >= sl && strcasecmp(url.c_str() + url.size() - sl, suf) == 0;
        };
        bool is_bin = is_img || is_med || ends_with(".stp") || ends_with(".elf") || ends_with(".zip") ||
                      ends_with(".bin") || ctype.find("application/octet-stream") != std::string::npos;

        if (is_bin) {
            std::string fn = sanitize_fname(url, ctype);
            std::string dst = "/downloads/" + fn;
            if (!api->fs_exists("/downloads")) api->fs_mkdir("/downloads");
            bool saved = (api->fs_write(dst.c_str(), body, (int)sz, 0) == (int)sz);
            std::string sz_str = (sz >= 1024u * 1024u)
                ? (std::to_string(sz / (1024u * 1024u)) + "." + std::to_string((sz % (1024u * 1024u)) * 10u / (1024u * 1024u)) + " MiB")
                : (sz >= 1024u ? (std::to_string(sz / 1024u) + " KiB") : (std::to_string(sz) + " B"));
            std::string dlp = "<!DOCTYPE html><html><head><title>Downloaded: " + html_escape(fn) + "</title><style>"
                              "body{font-family:sans-serif;margin:16px;background:#f8fafc;color:#0f172a;}"
                              ".btn{display:inline-block;padding:6px 12px;background:#2563eb;color:#fff;text-decoration:none;margin-right:6px;}"
                              ".ok{color:#15803d;font-weight:bold;}</style></head><body>"
                              "<h2>Downloaded File</h2>"
                              "<p><b>Name:</b> " + html_escape(fn) + " (" + sz_str + " / " + std::to_string(sz) + " B)</p>"
                              "<p><b>Type:</b> " + html_escape(ctype.empty() ? "binary" : ctype) + "</p>"
                              "<p><b>Status:</b> " + (saved ? ("<span class=\"ok\">Saved to</span> <code>" + html_escape(dst) + "</code>") : "Out of memory writing RAMFS") + "</p>";
            if (saved && is_img) {
                dlp += "<p><a class=\"btn\" href=\"cravg://open?app=cravgview&path=" + html_escape(dst) + "\">Open in CravgView</a>"
                       "<a class=\"btn\" href=\"about:downloads\">All Downloads</a></p>"
                       "<p><img src=\"file://" + html_escape(dst) + "\" /></p>";
            } else if (saved && is_med) {
                dlp += "<p><a class=\"btn\" href=\"cravg://open?app=cravgmedia&path=" + html_escape(dst) + "\">Play in CravgMedia</a>"
                       "<a class=\"btn\" href=\"about:downloads\">All Downloads</a></p>";
            } else {
                dlp += "<p><a class=\"btn\" href=\"about:downloads\">All Downloads</a> <a href=\"about:start\">&larr; Start</a></p>";
            }
            dlp += "</body></html>";
            set_html(dlp, url);
        } else if (ctype.find("text/plain") != std::string::npos) {
            set_html("<html><head><title>" + html_escape(url) + "</title></head><body><pre>" +
                     html_escape(std::string((const char *)body, sz)) + "</pre></body></html>", url);
        } else {
            std::string hstr((const char *)body, sz);
            if (!from_cache) cache_put(fetch_url.empty() ? url : fetch_url, url, st, ctype, hstr);
            std::string st_txt = "HTTP " + std::to_string(st) + " (" + std::to_string(sz) + " B" + (from_cache ? ", cache" : "") + ")";
            if (use_async && !from_cache && sz > 32768u) {
                pending_parse_html = std::move(hstr);
                pending_parse_url = url;
                pending_parse_status = st_txt;
                has_pending_parse = true;
                status_msg = "Rendering page (" + std::to_string(sz / 1024u) + " KB)...";
                return;
            }
            set_html(hstr, url);
        }
        page_status_msg = status_msg = "HTTP " + std::to_string(st) + " (" + std::to_string(sz) + " B" + (from_cache ? ", cache" : "") + ")";
    }

    void navigate(std::string url, bool push_hist = true, bool bypass_cache = false) {
        cancel_fetch();
        /* убираем пробелы по краям */
        while (!url.empty() && isspace((unsigned char)url.front())) url.erase(url.begin());
        while (!url.empty() && isspace((unsigned char)url.back())) url.pop_back();
        if (url.empty()) url = "about:start";
        if (url.find("://") == std::string::npos && url.compare(0, 6, "about:") != 0) {
            url = (url[0] == '/' ? "file://" : "https://") + url;
        }

        if (url.compare(0, 8, "cravg://") == 0) {
            auto get_param = [&](const char *key) -> std::string {
                std::string k = std::string(key) + "=";
                size_t p = url.find(k);
                if (p == std::string::npos) return "";
                p += k.size();
                size_t e = url.find('&', p);
                return litehtml::url::decode(e == std::string::npos ? url.substr(p) : url.substr(p, e - p));
            };
            if (url.compare(0, 12, "cravg://open") == 0 && api->wm_launch) {
                std::string appn = get_param("app");
                std::string pth = get_param("path");
                std::string cmd = pth.empty() ? appn : (appn + " " + pth);
                if (!cmd.empty()) {
                    api->wm_launch(cmd.c_str());
                    status_msg = "Launched: " + cmd;
                }
            } else if (url.compare(0, 11, "cravg://del") == 0) {
                std::string pth = get_param("path");
                if (!pth.empty()) api->fs_remove(pth.c_str());
                navigate("about:downloads", false, true);
            } else if (url.compare(0, 13, "cravg://bmdel") == 0) {
                int del_i = atoi(get_param("idx").c_str());
                if (api->fs_read_alloc && api->fs_exists("/etc/liteweb.bm")) {
                    cravg_u32 sz = 0;
                    cravg_u8 *d = api->fs_read_alloc("/etc/liteweb.bm", &sz);
                    if (d) {
                        std::string s((const char *)d, sz), out_s;
                        api->free(d);
                        size_t p = 0; int idx = 0;
                        while (p < s.size()) {
                            size_t nl = s.find('\n', p);
                            if (nl == std::string::npos) nl = s.size();
                            std::string line = s.substr(p, nl - p);
                            p = nl + 1;
                            if (line.find('|') != std::string::npos) {
                                if (idx != del_i) out_s += line + "\n";
                                idx++;
                            }
                        }
                        api->fs_write("/etc/liteweb.bm", out_s.data(), (int)out_s.size(), 0);
                    }
                }
                navigate("about:bookmarks", false, true);
            }
            return;
        }

        cur_url = url;
        url_buf = url;
        url_focus = false;
        url_sel_all = false;
        if (push_hist) {
            if (hist_idx + 1 < (int)hist.size()) hist.resize((size_t)(hist_idx + 1));
            hist.push_back(url);
            hist_idx = (int)hist.size() - 1;
        }
        sync_tab_from_cur();

        if (url == "about:start") {
            set_html(ABOUT_START_HTML, url);
            page_status_msg = status_msg = "Start Page (CravgOS 0.13.0)";
            return;
        }
        if (url == "about:downloads") {
            set_html(build_downloads_html(), url);
            page_status_msg = status_msg = "Downloads (/downloads)";
            return;
        }
        if (url == "about:bookmarks") {
            set_html(build_bookmarks_html(), url);
            page_status_msg = status_msg = "Bookmarks (/etc/liteweb.bm)";
            return;
        }
        if (url == "about:demo") {
            set_html(ABOUT_DEMO_HTML, url);
            page_status_msg = status_msg = "CSS3 & Cyrillic Showcase";
            return;
        }
        if (url.compare(0, 10, "about:echo") == 0) {
            std::string q = url.size() > 11 ? litehtml::url::decode(url.substr(11)) : "";
            std::string page = "<!DOCTYPE html><html><head><title>Form Echo</title></head><body>"
                               "<h2>Form Submitted!</h2><p>Query string: <code>" + html_escape(q) + "</code></p>"
                               "<p><a href=\"about:demo\">&larr; Back to CSS3 Demo</a> | <a href=\"about:start\">Start Page</a></p></body></html>";
            set_html(page, url);
            page_status_msg = status_msg = "Form submitted";
            return;
        }
        if (url.compare(0, 6, "iso://") == 0) {
            std::string path = url.substr(6);
            cravg_u32 sz = 0;
            cravg_u8 *d = api->iso_read_alloc(path.c_str(), &sz);
            if (!d) {
                set_html("<html><body><h2>ISO9660 File Not Found</h2><p>" + html_escape(path) + "</p><p><a href=\"about:start\">Start</a></p></body></html>", url);
                page_status_msg = status_msg = "ISO file not found";
                return;
            }
            bool is_html = path.size() > 5 && (strcasecmp(path.c_str() + path.size() - 5, ".html") == 0 ||
                                               strcasecmp(path.c_str() + path.size() - 4, ".htm") == 0);
            std::string content((const char *)d, sz);
            api->free(d);
            if (is_html) set_html(content, url);
            else set_html("<html><head><title>" + html_escape(path) + "</title></head><body><h3>ISO9660: " + html_escape(path) +
                          "</h3><pre>" + html_escape(content) + "</pre><p><a href=\"about:start\">Start</a></p></body></html>", url);
            page_status_msg = status_msg = "ISO9660 loaded (" + std::to_string(sz) + " B)";
            return;
        }
        if (url.compare(0, 7, "file://") == 0) {
            std::string path = url.substr(7);
            static char fbuf[8193];
            int n = api->fs_read(path.c_str(), fbuf, 8192);
            if (n < 0) {
                set_html("<html><body><h2>File Not Found</h2><p>" + html_escape(path) + "</p><p><a href=\"about:start\">Start</a></p></body></html>", url);
                page_status_msg = status_msg = "File not found";
                return;
            }
            fbuf[n] = 0;
            bool is_html = path.size() > 5 && (strcasecmp(path.c_str() + path.size() - 5, ".html") == 0 ||
                                               strcasecmp(path.c_str() + path.size() - 4, ".htm") == 0);
            if (is_html) set_html(std::string(fbuf, (size_t)n), url);
            else set_html("<html><head><title>" + html_escape(path) + "</title></head><body><h3>File: " + html_escape(path) +
                          "</h3><pre>" + html_escape(std::string(fbuf, (size_t)n)) + "</pre><p><a href=\"about:start\">Start</a></p></body></html>", url);
            page_status_msg = status_msg = "Local file (" + std::to_string(n) + " B)";
            return;
        }

        /* Мгновенный LRU-кэш страниц (идея из Cravgoser: Назад/Вперёд и переключение вкладок за 0 мс сети!) */
        if (!bypass_cache) {
            const PageCacheEntry *ce = cache_find(url);
            if (ce) {
                cur_url = ce->final_url.empty() ? url : ce->final_url;
                url_buf = cur_url;
                finish_http_page(cur_url, (const cravg_u8 *)ce->body.data(), (cravg_u32)ce->body.size(), ce->status, ce->ctype.c_str(), true);
                return;
            }
        }

        /* Неблокирующий HTTP/HTTPS в WM-режиме (без фризов мыши и часов!) */
        if (use_async && api->http_async_start && api->http_async_step) {
            int ar = api->http_async_start(url.c_str());
            if (ar > 0) {
                fetch_kind = FETCH_PAGE;
                fetch_url = url;
                fetch_phase = "connecting";
                fetch_rx = 0;
                fetch_anim = 0;
                last_prog_ms = 0;
                status_msg = "Loading [connecting]  (Esc / Stop)";
                return;
            }
            show_net_error(url, 0, "Network adapter unavailable (check e1000 NAT)");
            return;
        }

        /* Синхронный HTTP/HTTPS (для CLI self-test или окружений без async API) */
        cravg_u32 sz = 0; int st = 0; char ct[64]; ct[0] = 0;
        cravg_u8 *body = api->http_get(url.c_str(), &sz, &st, ct, sizeof ct);
        finish_http_page(url, body, sz, st, ct, false);
        if (body) api->free(body);
    }

    int tick(cravg_u32) {
        if (!use_async || !api->http_async_step) return 0;
        if (has_pending_parse) {
            has_pending_parse = false;
            std::string h = std::move(pending_parse_html);
            std::string u = std::move(pending_parse_url);
            std::string s = std::move(pending_parse_status);
            set_html(h, u);
            page_status_msg = status_msg = s;
            return 1;
        }
        if (fetch_kind == FETCH_NONE) {
            if (!container.pending_css.empty()) {
                std::string u = container.pending_css.front();
                container.pending_css.erase(container.pending_css.begin());
                if (api->http_async_start(u.c_str()) > 0) {
                    fetch_kind = FETCH_CSS; fetch_url = u; fetch_phase = "css"; fetch_rx = 0;
                    return 1;
                }
                sub_done++;
                return 0;
            }
            if (css_updated) {
                css_updated = false;
                if (!last_html.empty()) set_html(last_html, cur_url, true);
                return 1;
            }
            if (!container.pending_imgs.empty()) {
                std::string u = container.pending_imgs.front();
                container.pending_imgs.erase(container.pending_imgs.begin());
                if (api->http_async_start(u.c_str()) > 0) {
                    fetch_kind = FETCH_IMG; fetch_url = u; fetch_phase = "img"; fetch_rx = 0;
                    return 1;
                }
                sub_done++;
                return 0;
            }
            return 0;
        }

        cravg_u8 *body = nullptr; cravg_u32 sz = 0, rx = 0; int st = 0;
        char ct[64], furl[512], ph[96];
        ct[0] = 0; furl[0] = 0; ph[0] = 0;
        int r = api->http_async_step(&body, &sz, &st, ct, sizeof ct, furl, sizeof furl, ph, sizeof ph, &rx);
        if (r > 0) {
            std::string new_ph = ph[0] ? ph : "net";
            bool ph_changed = (new_ph != fetch_phase);
            fetch_phase = new_ph;
            fetch_rx = rx;
            cravg_u32 now = api->now_ms ? api->now_ms() : 0;
            if (!ph_changed && last_prog_ms != 0 && (now - last_prog_ms) < 90u) {
                return 0; /* троттлинг UI-прогресса до ~11 Гц: 0 лишних перерисовок! */
            }
            last_prog_ms = now;
            fetch_anim = (fetch_anim + 45) % 1000;
            if (fetch_kind == FETCH_PAGE) {
                status_msg = "Loading [" + fetch_phase + "]" +
                             (rx > 0 ? (" " + std::to_string(rx / 1024u) + " KB") : "") + "  (Esc / Stop)";
            } else {
                status_msg = page_status_msg + "  |  " + (fetch_kind == FETCH_CSS ? "CSS " : "Img ") +
                             std::to_string(sub_done + 1) + "/" + std::to_string(sub_total > 0 ? sub_total : 1);
            }
            return 1; /* doc_dirty == false -> перерисуется только панель и статус-бар за <0.3 мс! */
        }

        FetchKind done_kind = fetch_kind;
        std::string done_url = fetch_url;
        fetch_kind = FETCH_NONE;
        fetch_phase.clear();
        fetch_rx = 0;

        if (r == 0) {
            if (done_kind == FETCH_PAGE) {
                if (furl[0]) {
                    cur_url = furl;
                    if (!url_focus) url_buf = cur_url;
                    if (hist_idx >= 0 && hist_idx < (int)hist.size()) hist[(size_t)hist_idx] = cur_url;
                }
                finish_http_page(cur_url, body, sz, st, ct, false);
                fetch_url.clear();
            } else if (done_kind == FETCH_CSS) {
                fetch_url.clear();
                sub_done++;
                if (body && st == 200 && sz > 0 && sz <= 48u * 1024u) {
                    container.css_cache[done_url] = preprocess_css(std::string((const char *)body, sz), css_vars);
                    css_updated = true;
                }
                if (container.pending_css.empty() && container.pending_imgs.empty()) status_msg = page_status_msg;
            } else if (done_kind == FETCH_IMG) {
                fetch_url.clear();
                sub_done++;
                if (body && st == 200 && sz > 0) {
                    CachedImg ci; ci.tried = true;
                    int sf = decode_any_img(api, body, sz, &ci.w, &ci.h);
                    if (sf > 0) {
                        ci.surf = sf;
                        auto it = container.img_cache.find(done_url);
                        if (it != container.img_cache.end() && it->second.surf > 0) api->gfx_free(it->second.surf);
                        container.img_cache[done_url] = ci;
                        if (doc) {
                            doc->render((litehtml::pixel_t)(win_w - SB));
                            doc_h = (int)doc->height();
                            clamp_scroll();
                            doc_dirty = true;
                        }
                    }
                }
                if (container.pending_imgs.empty()) status_msg = page_status_msg;
            }
            if (body) api->free(body);
        } else {
            fetch_url.clear();
            if (body) api->free(body);
            if (done_kind == FETCH_PAGE) {
                if (furl[0]) { cur_url = furl; if (!url_focus) url_buf = cur_url; }
                show_net_error(cur_url, st, ph[0] ? ph : "Connection failed");
            } else {
                sub_done++;
                if (container.pending_css.empty() && container.pending_imgs.empty()) status_msg = page_status_msg;
            }
        }
        return 1;
    }

    std::string build_form_url(const litehtml::element::ptr &trigger_el) {
        if (!trigger_el) return "";
        litehtml::element::ptr form = trigger_el->parent();
        while (form && strcasecmp(form->get_tagName(), "form") != 0) form = form->parent();
        std::string action = form ? (form->get_attr("action") ? form->get_attr("action") : "") : "";
        if (action.empty()) action = cur_url;
        std::string base_act = container.resolve_url(action.c_str(), container.base_url.c_str());
        std::string query;
        if (form) {
            for (const auto &ch : form->children()) {
                if (ch && (strcasecmp(ch->get_tagName(), "input") == 0)) {
                    FormControlEl *fc = static_cast<FormControlEl *>(ch.get());
                    if (fc->kind == "text" && !fc->field_name.empty()) {
                        if (!query.empty()) query += "&";
                        query += litehtml::url::encode(fc->field_name) + "=" + litehtml::url::encode(fc->value);
                    }
                }
            }
        } else if (strcasecmp(trigger_el->get_tagName(), "input") == 0) {
            FormControlEl *fc = static_cast<FormControlEl *>(trigger_el.get());
            if (fc->kind == "text" && !fc->field_name.empty()) {
                query = litehtml::url::encode(fc->field_name) + "=" + litehtml::url::encode(fc->value);
            }
        }
        return base_act + (base_act.find('?') == std::string::npos ? "?" : "&") + query;
    }

    void submit_form(FormControlEl *trigger) {
        if (!trigger) return;
        std::string target = build_form_url(trigger->shared_from_this());
        if (!target.empty()) navigate(target, true);
    }

    void clamp_scroll() {
        int maxs = doc_h - (win_h - TOP_H - BH);
        if (maxs < 0) maxs = 0;
        if (scroll_y < 0) scroll_y = 0;
        if (scroll_y > maxs) scroll_y = maxs;
    }

    void resize(int w, int h) {
        if (w == win_w && h == win_h) return;
        win_w = w; win_h = h;
        container.view_w = w - SB;
        container.view_h = h - TOP_H - BH;
        if (doc) {
            doc->render((litehtml::pixel_t)(w - SB));
            doc_h = (int)doc->height();
        }
        clamp_scroll();
        doc_dirty = true;
    }

    void draw(int surf, int w, int h) {
        if (w != win_w || h != win_h) resize(w, h);
        int sw = 0, sh = 0;
        cravg_u32 *px = api->gfx_pixels(surf, &sw, &sh);
        if (!px) return;

        DrawCtx dc;
        dc.px = px; dc.surf = surf; dc.sw = sw; dc.sh = sh;
        dc.ox = 0; dc.oy = TOP_H; dc.scroll_y = scroll_y;
        dc.clips.push_back({0, 0, sw, sh});

        int ui_f = fp.pick_face(0, 0, 14);
        int tab_f = fp.pick_face(0, 0, 12);

        /* 0. Панель вкладок (TAB_H = 24px, идея из Cravgoser) */
        dc.fill_rect(0, 0, w, TAB_H, 0x0B1120, 255);
        tab_hits.clear();
        int ntabs = (int)tabs.size();
        int avail_tw = w - 34;
        int tw_each = ntabs > 0 ? (avail_tw / ntabs) : 140;
        if (tw_each > 180) tw_each = 180;
        if (tw_each < 72) tw_each = 72;
        int tx = 4;
        for (int i = 0; i < ntabs; i++) {
            bool act = (i == active_tab);
            dc.fill_rect(tx, 2, tw_each - 2, TAB_H - 2, act ? 0x1E293B : 0x131C2E, 255);
            if (act) dc.fill_rect(tx, 2, tw_each - 2, 2, 0x38BDF8, 255);
            std::string ttl = act ? (container.page_title.empty() ? cur_url : container.page_title) : tabs[(size_t)i].title;
            if (ttl.empty()) ttl = "New Tab";
            int cx = (ntabs > 1) ? (tx + tw_each - 18) : -1;
            int txt_r = (cx > 0 ? cx - 2 : tx + tw_each - 6);
            if (fp.hdr && tab_f >= 0) {
                fp.draw_text(px, sw, sh, tx + 6, 4, txt_r, TAB_H - 1, tab_f, tx + 6, 6, ttl.c_str(), act ? 0xF8FAFC : 0x94A3B8);
                if (cx > 0) fp.draw_text(px, sw, sh, cx, 4, tx + tw_each - 4, TAB_H - 1, tab_f, cx + 3, 6, "x", 0x94A3B8);
            }
            tab_hits.push_back({tx, tw_each - 2, i, cx});
            tx += tw_each;
        }
        plus_tab_x = tx + 2;
        if (ntabs < 6 && plus_tab_x + 22 < w) {
            dc.fill_rect(plus_tab_x, 3, 22, TAB_H - 5, 0x1E293B, 255);
            if (fp.hdr && ui_f >= 0) fp.draw_text(px, sw, sh, plus_tab_x, 3, plus_tab_x + 22, TAB_H - 1, ui_f, plus_tab_x + 6, 3, "+", 0xCBD5E1);
        }

        /* 1. Панель инструментов (y = TAB_H .. TOP_H) */
        dc.fill_rect(0, TAB_H, w, TH, 0x1E293B, 255);
        dc.fill_rect(0, TOP_H - 1, w, 1, 0x334155, 255);
        btns.clear();
        int bx = 6;
        int by = TAB_H + 5;
        auto add_btn = [&](const char *lbl, cravg_u32 bg, int act) {
            int bw = (int)strlen(lbl) * 8 + 12;
            btns.push_back({bx, by, bw, 22, lbl, bg, act});
            dc.fill_rect(bx, by, bw, 22, bg, 255);
            if (fp.hdr && ui_f >= 0) {
                int tw = fp.text_width(ui_f, lbl);
                fp.draw_text(px, sw, sh, bx, by, bx + bw, by + 22, ui_f, bx + (bw - tw) / 2, by + 2, lbl, 0xFFFFFF);
            } else {
                api->gfx_target(surf); api->gfx_clip(0, 0, w, h);
                api->gfx_text(bx + 6, by + 3, lbl, (int)strlen(lbl), 0xFFFFFF, 1);
            }
            bx += bw + 4;
        };
        add_btn("<", hist_idx > 0 ? 0x334155 : 0x1E293B, 1);
        add_btn(">", hist_idx + 1 < (int)hist.size() ? 0x334155 : 0x1E293B, 2);
        if (fetch_kind != FETCH_NONE || has_pending_parse) add_btn("X", 0xDC2626, 7);
        else add_btn("R", 0x334155, 3);
        add_btn("Home", 0x334155, 4);
        add_btn("DL", 0x0F766E, 8);
        add_btn("*", is_bookmarked(cur_url) ? 0xCA8A04 : 0x334155, 9);

        int gw = 34, gx = w - gw - 6;
        btns.push_back({gx, by, gw, 22, "Go", 0x2563EB, 6});
        dc.fill_rect(gx, by, gw, 22, 0x2563EB, 255);
        if (fp.hdr && ui_f >= 0) fp.draw_text(px, sw, sh, gx, by, gx + gw, by + 22, ui_f, gx + 8, by + 2, "Go", 0xFFFFFF);

        url_x = bx; url_w = gx - bx - 6;
        if (url_w < 60) url_w = 60;
        dc.fill_rect(url_x, by, url_w, 22, url_focus ? 0x38BDF8 : 0x475569, 255);
        dc.fill_rect(url_x + 1, by + 1, url_w - 2, 20, 0x0F172A, 255);
        std::string udisp = (url_focus && !url_sel_all) ? (url_buf + "_") : url_buf;
        if (fp.hdr && ui_f >= 0) {
            if (url_focus && url_sel_all && !url_buf.empty()) {
                int sw_txt = fp.text_width(ui_f, url_buf.c_str()) + 4;
                if (sw_txt > url_w - 8) sw_txt = url_w - 8;
                dc.fill_rect(url_x + 4, by + 2, sw_txt, 18, 0x2563EB, 255);
            }
            fp.draw_text(px, sw, sh, url_x + 4, by + 1, url_x + url_w - 4, by + 21, ui_f, url_x + 6, by + 2, udisp.c_str(),
                         (url_focus && url_sel_all) ? 0xFFFFFF : 0xE2E8F0);
        }
        if (fetch_kind != FETCH_NONE || has_pending_parse) {
            int bar_w = w / 4;
            if (bar_w < 60) bar_w = 60;
            int bar_x = ((w + bar_w) * fetch_anim) / 1000 - bar_w;
            dc.fill_rect(0, TOP_H - 3, w, 3, 0x0F172A, 255);
            dc.fill_rect(bar_x, TOP_H - 3, bar_w, 3, 0x38BDF8, 255);
        }

        /* 2. Область документа litehtml через кэш-поверхность doc_surf (0.2 мс blit вместо 250 мс doc->draw!) */
        int vw = w - SB, vh = h - TOP_H - BH;
        if (vw > 0 && vh > 0) {
            if (doc_surf <= 0 || doc_surf_w != vw || doc_surf_h != vh) {
                if (doc_surf > 0) api->gfx_free(doc_surf);
                doc_surf = api->gfx_surface(vw, vh);
                doc_surf_w = vw; doc_surf_h = vh;
                doc_dirty = true;
            }
            int dsw = 0, dsh = 0;
            cravg_u32 *dpx = (doc_surf > 0) ? api->gfx_pixels(doc_surf, &dsw, &dsh) : nullptr;
            if (dpx && dsw == vw && dsh == vh) {
                if (doc_dirty) {
                    DrawCtx ddc;
                    ddc.px = dpx; ddc.surf = doc_surf; ddc.sw = dsw; ddc.sh = dsh;
                    ddc.ox = 0; ddc.oy = 0; ddc.scroll_y = scroll_y;
                    ddc.clips.push_back({0, 0, dsw, dsh});
                    ddc.fill_rect(0, 0, vw, vh, 0xFFFFFF, 255);
                    if (doc) {
                        litehtml::position clip_pos(0, (litehtml::pixel_t)scroll_y, (litehtml::pixel_t)vw, (litehtml::pixel_t)vh);
                        doc->draw((litehtml::uint_ptr)&ddc, 0, 0, &clip_pos);
                    }
                    doc_dirty = false;
                }
                int cw = vw < sw ? vw : sw;
                int ch = (TOP_H + vh <= sh) ? vh : (sh - TOP_H);
                for (int y = 0; y < ch; y++) {
                    memcpy(px + (TOP_H + y) * sw, dpx + y * dsw, (size_t)cw * 4u);
                }
            } else {
                dc.fill_rect(0, TOP_H, vw, vh, 0xFFFFFF, 255);
                dc.push_clip(0, TOP_H, vw, vh);
                if (doc) {
                    litehtml::position clip_pos(0, (litehtml::pixel_t)scroll_y, (litehtml::pixel_t)vw, (litehtml::pixel_t)vh);
                    doc->draw((litehtml::uint_ptr)&dc, 0, 0, &clip_pos);
                }
                dc.pop_clip();
            }
        }

        /* 3. Полоса прокрутки */
        dc.fill_rect(vw, TOP_H, SB, vh, 0x1E293B, 255);
        if (doc_h > vh && vh > 24) {
            int th = (vh * vh) / doc_h;
            if (th < 20) th = 20;
            int ty = TOP_H + (int)((long long)(vh - th) * scroll_y / (doc_h - vh));
            dc.fill_rect(vw + 2, ty, SB - 4, th, 0x38BDF8, 255);
        }

        /* 4. Строка состояния (или панель поиска Ctrl+F) */
        dc.fill_rect(0, h - BH, w, BH, 0x1E293B, 255);
        dc.fill_rect(0, h - BH, w, 1, 0x334155, 255);
        std::string st;
        if (find_open) {
            st = "Find (Enter=next, Esc=close): " + find_buf + "_";
            if (!find_buf.empty()) st += "   [" + std::to_string(find_matches) + " matches]";
        } else {
            st = !container.hover_url.empty() ? container.hover_url
                 : ((container.page_title.empty() ? cur_url : container.page_title) + "  |  " + status_msg);
        }
        if (fp.hdr && tab_f >= 0) {
            fp.draw_text(px, sw, sh, 6, h - BH + 2, w - 6, h - 1, tab_f, 8, h - BH + 4, st.c_str(),
                         find_open ? 0xFACC15 : (container.hover_url.empty() ? 0xCBD5E1 : 0x38BDF8));
        }
    }

    int mouse(int ev, int x, int y, int btn, int wheel) {
        if (ev == CRAVG_MEV_WHEEL) {
            int prev = scroll_y;
            scroll_y += (wheel > 0 ? -48 : 48);
            clamp_scroll();
            if (scroll_y != prev) { doc_dirty = true; return 1; }
            return 0;
        }
        if (ev == CRAVG_MEV_MOVE) {
            if (doc && y >= TOP_H && y < win_h - BH && x < win_w - SB) {
                cravg_u32 now = api->now_ms ? api->now_ms() : 0;
                if (last_hover_ms != 0 && (now - last_hover_ms) < 50u) return 0;
                last_hover_ms = now;
                litehtml::position::vector redraw;
                std::string prev = container.hover_url;
                doc->on_mouse_over((litehtml::pixel_t)x, (litehtml::pixel_t)(y - TOP_H + scroll_y),
                                   (litehtml::pixel_t)x, (litehtml::pixel_t)(y - TOP_H), redraw);
                /* Меняется только URL в статус-баре (doc_dirty остаётся false -> 0.2 мс вместо 250 мс!) */
                return (prev != container.hover_url) ? 1 : 0;
            }
            if (!container.hover_url.empty()) { container.hover_url.clear(); return 1; }
            return 0;
        }
        if (ev == CRAVG_MEV_DOWN && btn == 1) {
            /* Клики по панели вкладок */
            if (y < TAB_H) {
                url_focus = false; url_sel_all = false; focused_input = nullptr;
                for (const auto &th : tab_hits) {
                    if (x >= th.x && x < th.x + th.w) {
                        if (th.close_x > 0 && x >= th.close_x) close_tab(th.idx);
                        else switch_tab(th.idx);
                        return 1;
                    }
                }
                if (tabs.size() < 6 && x >= plus_tab_x && x < plus_tab_x + 24) {
                    new_tab("about:start");
                    return 1;
                }
                return 0;
            }
            /* Клики по панели инструментов */
            if (y < TOP_H) {
                focused_input = nullptr;
                for (const auto &b : btns) {
                    if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                        url_focus = false;
                        if (b.act == 1 && hist_idx > 0) navigate(hist[(size_t)--hist_idx], false, false);
                        else if (b.act == 2 && hist_idx + 1 < (int)hist.size()) navigate(hist[(size_t)++hist_idx], false, false);
                        else if (b.act == 3) navigate(cur_url, false, true); /* Reload минуя кэш */
                        else if (b.act == 4) navigate("about:start", true, false);
                        else if (b.act == 5) navigate("about:demo", true, false);
                        else if (b.act == 6) navigate(url_buf, true, false);
                        else if (b.act == 7) { cancel_fetch(); status_msg = "Cancelled"; }
                        else if (b.act == 8) navigate("about:downloads", true, false);
                        else if (b.act == 9) toggle_bookmark();
                        return 1;
                    }
                }
                if (x >= url_x && x < url_x + url_w) { url_sel_all = !url_focus; url_focus = true; return 1; }
                url_focus = false; url_sel_all = false;
                return 1;
            }
            /* Клик по полосе прокрутки */
            if (x >= win_w - SB && y >= TOP_H && y < win_h - BH) {
                int vh = win_h - TOP_H - BH;
                if (doc_h > vh && vh > 0) {
                    scroll_y = (int)((long long)(y - TOP_H) * (doc_h - vh) / vh);
                    clamp_scroll();
                    doc_dirty = true;
                }
                return 1;
            }
            /* Клик по документу */
            url_focus = false;
            FormControlEl *prev_foc = focused_input;
            focused_input = nullptr;
            if (doc && y >= TOP_H && y < win_h - BH) {
                litehtml::position::vector redraw;
                int dx = x, dy = y - TOP_H + scroll_y;
                container.pending_nav.clear();
                doc->on_lbutton_down((litehtml::pixel_t)dx, (litehtml::pixel_t)dy, (litehtml::pixel_t)dx, (litehtml::pixel_t)(y - TOP_H), redraw);
                doc->on_lbutton_up((litehtml::pixel_t)dx, (litehtml::pixel_t)dy, (litehtml::pixel_t)dx, (litehtml::pixel_t)(y - TOP_H), redraw);
                if (focused_input != prev_foc) doc_dirty = true;
                if (!container.pending_nav.empty()) {
                    std::string u = container.pending_nav;
                    container.pending_nav.clear();
                    navigate(u, true, false);
                }
                return 1;
            }
        }
        /* Правый клик по ссылке/картинке -> скачать напрямую в /downloads */
        if (ev == CRAVG_MEV_DOWN && (btn & 2) && y >= TOP_H && y < win_h - BH) {
            if (!container.hover_url.empty()) {
                navigate(container.hover_url, true, false);
                return 1;
            }
            if (!container.img_cache.empty()) {
                for (const auto &kv : container.img_cache) {
                    if (kv.second.surf > 0 && (kv.first.compare(0, 7, "http://") == 0 || kv.first.compare(0, 8, "https://") == 0)) {
                        navigate(kv.first, true, false);
                        return 1;
                    }
                }
            }
        }
        return 0;
    }

    int key(int k, int mods, int base) {
        int b = base ? base : k;
        if (b >= 'A' && b <= 'Z') b += 32;
        if ((mods & 2) && b == 'l') { find_open = false; url_focus = true; url_sel_all = true; focused_input = nullptr; return 1; }
        if ((mods & 2) && b == 'f') { find_open = true; url_focus = false; focused_input = nullptr; return 1; }
        if ((mods & 2) && b == 'd') { toggle_bookmark(); return 1; }
        if ((mods & 2) && b == 't') { new_tab("about:start"); return 1; }
        if ((mods & 2) && b == 'w') { close_tab(active_tab); return 1; }
        if ((mods & 2) && b == 'a' && url_focus) { url_sel_all = true; return 1; }
        if ((mods & 2) && b == 'c' && url_focus && api->clip_set) {
            api->clip_set(url_buf.c_str(), (int)url_buf.size()); return 1;
        }
        if ((mods & 2) && b == 'v' && api->clip_get) {
            const char *cl = api->clip_get();
            if (cl && *cl) {
                if (url_focus) {
                    if (url_sel_all) { url_buf.clear(); url_sel_all = false; }
                    url_buf += cl; return 1;
                }
                if (find_open) { find_buf += cl; run_find(false); return 1; }
                if (focused_input) { focused_input->value += cl; doc_dirty = true; return 1; }
            }
        }
        if (find_open) {
            if (k == 27) { find_open = false; status_msg = page_status_msg; return 1; }
            if (k == 10 || k == 13) { run_find(true); return 1; }
            if (k == 8) { pop_utf8_char(find_buf); run_find(false); return 1; }
            if (k >= 32 && k < 256) { append_key_utf8(find_buf, k); run_find(false); return 1; }
            return 0;
        }
        if (url_focus) {
            if (k == 27) { url_focus = false; url_sel_all = false; url_buf = cur_url; return 1; }
            if (k == 10 || k == 13) { url_sel_all = false; navigate(url_buf, true, false); return 1; }
            if (k == 8) {
                if (url_sel_all) { url_buf.clear(); url_sel_all = false; }
                else pop_utf8_char(url_buf);
                return 1;
            }
            if (k >= 32 && k < 256) {
                if (url_sel_all) { url_buf.clear(); url_sel_all = false; }
                append_key_utf8(url_buf, k); return 1;
            }
            return 0;
        }
        if (focused_input) {
            if (k == 27) { focused_input = nullptr; doc_dirty = true; return 1; }
            if (k == 10 || k == 13) { submit_form(focused_input); return 1; }
            if (k == 8) { if (!focused_input->value.empty()) { pop_utf8_char(focused_input->value); doc_dirty = true; } return 1; }
            if (k >= 32 && k < 256) { append_key_utf8(focused_input->value, k); doc_dirty = true; return 1; }
            return 0;
        }
        int pg = (win_h - TOP_H - BH) - 32;
        if (pg < 64) pg = 64;
        int prev_s = scroll_y;
        if (k == CRAVG_KEY_UP) { scroll_y -= 32; clamp_scroll(); if (scroll_y != prev_s) { doc_dirty = true; return 1; } return 0; }
        if (k == CRAVG_KEY_DOWN) { scroll_y += 32; clamp_scroll(); if (scroll_y != prev_s) { doc_dirty = true; return 1; } return 0; }
        if (k == CRAVG_KEY_PGUP) { scroll_y -= pg; clamp_scroll(); if (scroll_y != prev_s) { doc_dirty = true; return 1; } return 0; }
        if (k == CRAVG_KEY_PGDN || k == ' ') { scroll_y += pg; clamp_scroll(); if (scroll_y != prev_s) { doc_dirty = true; return 1; } return 0; }
        if (k == CRAVG_KEY_HOME) { scroll_y = 0; if (scroll_y != prev_s) { doc_dirty = true; return 1; } return 0; }
        if (k == CRAVG_KEY_END) { scroll_y = doc_h; clamp_scroll(); if (scroll_y != prev_s) { doc_dirty = true; return 1; } return 0; }
        if (k == 27 && (fetch_kind != FETCH_NONE || has_pending_parse)) { cancel_fetch(); status_msg = "Cancelled"; return 1; }
        if (k == 8 && hist_idx > 0) { navigate(hist[(size_t)--hist_idx], false, false); return 1; }
        return 0;
    }
};

void FormControlEl::draw(litehtml::uint_ptr hdc, litehtml::pixel_t x, litehtml::pixel_t y,
                         const litehtml::position *, const std::shared_ptr<litehtml::render_item> &ri) {
    if (kind == "hidden") return;
    DrawCtx *dc = reinterpret_cast<DrawCtx *>(hdc);
    if (!dc || !app) return;
    litehtml::position pos = ri->pos();
    int dx = dc->ox + (int)(x + pos.x);
    int dy = dc->oy + (int)(y + pos.y) - dc->scroll_y;
    int dw = (int)pos.width > 0 ? (int)pos.width : box_w;
    int dh = (int)pos.height > 0 ? (int)pos.height : box_h;
    bool foc = (app->focused_input == this);
    int fi = app->fp.pick_face(0, kind == "submit" ? 1 : 0, 14);
    if (kind == "check") {
        dc->fill_rect(dx, dy, dw, dh, 0x94A3B8, 255);
        dc->fill_rect(dx + 1, dy + 1, dw - 2, dh - 2, 0xFFFFFF, 255);
    } else if (kind == "submit") {
        dc->fill_rect(dx, dy, dw, dh, 0x1D4ED8, 255);
        dc->fill_rect(dx + 1, dy + 1, dw - 2, dh - 2, 0x2563EB, 255);
        if (app->fp.hdr && fi >= 0) {
            int tw = app->fp.text_width(fi, value.c_str());
            Rect cl = dc->cur_clip();
            app->fp.draw_text(dc->px, dc->sw, dc->sh, cl.x0, cl.y0, cl.x1, cl.y1, fi,
                              dx + (dw - tw) / 2, dy + 4, value.c_str(), 0xFFFFFF);
        }
    } else {
        dc->fill_rect(dx, dy, dw, dh, foc ? 0x2563EB : 0x94A3B8, 255);
        dc->fill_rect(dx + 1, dy + 1, dw - 2, dh - 2, 0xFFFFFF, 255);
        std::string txt = foc ? (value + "|") : value;
        if (app->fp.hdr && fi >= 0) {
            Rect cl = dc->cur_clip();
            int cx0 = dx + 4 > cl.x0 ? dx + 4 : cl.x0;
            int cx1 = dx + dw - 4 < cl.x1 ? dx + dw - 4 : cl.x1;
            app->fp.draw_text(dc->px, dc->sw, dc->sh, cx0, cl.y0, cx1, cl.y1, fi,
                              dx + 6, dy + 4, txt.c_str(), 0x0F172A);
        }
    }
}

bool CravgContainer::on_element_click(const litehtml::element::ptr &el) {
    if (!el || !app) return false;
    auto cur = el;
    while (cur) {
        const char *tag = cur->get_tagName();
        if (tag && strcasecmp(tag, "input") == 0) {
            FormControlEl *fc = static_cast<FormControlEl *>(cur.get());
            if (fc->kind == "text") { app->focused_input = fc; return true; }
            if (fc->kind == "submit") { pending_nav = app->build_form_url(cur); return true; }
            return false;
        }
        if (tag && strcasecmp(tag, "button") == 0) {
            const char *tp = cur->get_attr("type");
            if (!tp || strcasecmp(tp, "submit") == 0) {
                pending_nav = app->build_form_url(cur);
                return true;
            }
            return false;
        }
        cur = cur->parent();
    }
    return false;
}

void cb_draw(void *st, int s, int w, int h) { static_cast<LiteWebApp *>(st)->draw(s, w, h); }
int  cb_tick(void *st, cravg_u32 dt) { return static_cast<LiteWebApp *>(st)->tick(dt); }
int  cb_key(void *st, int k, int m, int b) { return static_cast<LiteWebApp *>(st)->key(k, m, b); }
int  cb_mouse(void *st, int ev, int x, int y, int btn, int wh, int) { return static_cast<LiteWebApp *>(st)->mouse(ev, x, y, btn, wh); }
void cb_resize(void *st, int w, int h) { static_cast<LiteWebApp *>(st)->resize(w, h); }
void cb_close(void *st) { delete static_cast<LiteWebApp *>(st); cravg_run_dtors(); }

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    if (mode == CRAVG_MODE_CLI) {
        LiteWebApp *app = new LiteWebApp(api);
        app->use_async = false;
        app->navigate((args && *args) ? args : "about:demo", false);
        char msg[192];
        int nfaces = app->fp.hdr ? (int)app->fp.hdr->nfaces : 0;
        int dh = app->doc ? (int)app->doc->height() : 0;
        int dw = app->doc ? (int)app->doc->width() : 0;
        snprintf(msg, sizeof msg,
                 "liteweb ELF64 OK | engine=litehtml-0.10 | fonts=%d faces | page='%s' | layout=%dx%d\n",
                 nfaces, app->container.page_title.c_str(), dw, dh);
        api->puts(msg);
        bool ok = (app->doc != nullptr && dh > 100 && nfaces >= 10);
        delete app;
        cravg_run_dtors();
        return ok ? 0 : 1;
    }

    LiteWebApp *app = new LiteWebApp(api);
    if (!app) return -1;
    app->use_async = (api->http_async_start && api->http_async_step);
    app->navigate((args && *args) ? args : "about:start", true);
    strcpy(out->title, "CravgOS Web - litehtml");
    strcpy(out->class_name, "liteweb");
    out->init_w = 780; out->init_h = 540;
    out->min_w = 420; out->min_h = 280;
    out->state = app;
    out->on_draw = cb_draw;
    out->on_tick = cb_tick;
    out->on_key = cb_key;
    out->on_mouse = cb_mouse;
    out->on_resize = cb_resize;
    out->on_close = cb_close;
    return 0;
}
