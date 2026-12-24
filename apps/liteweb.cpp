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

extern "C" {
int cravg_vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int strncasecmp(const char *a, const char *b, size_t n);
int strcasecmp(const char *a, const char *b);
}

namespace {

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
img { display: inline-block; }
small { font-size: 13px; }
center { display: block; text-align: center; }
input, button { display: inline-block; }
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
  <h1>CravgOS 0.12.0 &mdash; litehtml Web Browser</h1>
  <p>Native C++ ELF64 engine: HTML5 (gumbo) &bull; CSS3 Flexbox &amp; Tables &bull; Proportional UTF-8 Fonts &bull; HTTPS TLS 1.2</p>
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
      <h3>Popular Sites (HTTPS / HTTP)</h3>
      <ul>
        <li><a href="https://en.wikipedia.org/wiki/Main_Page">Wikipedia (English)</a></li>
        <li><a href="https://ru.wikipedia.org/wiki/%D0%97%D0%B0%D0%B3%D0%BB%D0%B0%D0%B2%D0%BD%D0%B0%D1%8F_%D1%81%D1%82%D1%80%D0%B0%D0%BD%D0%B8%D1%86%D0%B0">Википедия (Русская)</a></li>
        <li><a href="http://example.com">example.com (HTTP)</a></li>
        <li><a href="https://example.com">example.com (HTTPS)</a></li>
        <li><a href="http://info.cern.ch">info.cern.ch (First Website)</a></li>
      </ul>
    </div>
    <div class="card">
      <h3>Local &amp; Offline Pages</h3>
      <ul>
        <li><a href="about:demo">CSS3, Flexbox &amp; Кириллица Showcase</a></li>
        <li><a href="iso:///share/v011.txt">ISO9660: /share/v011.txt</a></li>
        <li><a href="file:///etc/fstab">System: /etc/fstab</a></li>
        <li><a href="file:///etc/cravgwm/rc.xml">WM Config: /etc/cravgwm/rc.xml</a></li>
      </ul>
    </div>
  </div>
  <div class="note">
    <span class="badge">TIP</span> Ctrl+L &mdash; адресная строка, колесо мыши / PgUp / PgDn &mdash; прокрутка, Backspace &mdash; назад.
    Работает на движке <b>litehtml 0.10</b> в нативной куче <code>kheap</code>.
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
<div class="bar"><b>CravgOS 0.12.0 CSS3 Engine Test</b> <a href="about:start">&larr; Back to Start</a></div>
<h1>Заголовок H1 &mdash; Кириллица и Латиница</h1>
<p>Браузер <b>litehtml</b> в CravgOS 0.12.0 рендерит HTML5-дерево (парсер <code>gumbo</code>), каскадные таблицы стилей <b>CSS3</b>,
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
            static cravg_u8 fbuf[8192];
            int n = api->fs_read(p.c_str(), fbuf, sizeof fbuf);
            if (n > 0) {
                int sf = api->img_decode_surf(fbuf, (cravg_u32)n, &ci.w, &ci.h);
                if (sf <= 0) {
                    sf = api->gfx_load_bmp(fbuf, n);
                    if (sf > 0) api->gfx_pixels(sf, &ci.w, &ci.h);
                }
                if (sf > 0) ci.surf = sf;
            }
        } else if (full.compare(0, 6, "iso://") == 0) {
            cravg_u32 sz = 0;
            cravg_u8 *d = api->iso_read_alloc(full.substr(6).c_str(), &sz);
            if (d) {
                int sf = api->img_decode_surf(d, sz, &ci.w, &ci.h);
                if (sf <= 0) { sf = api->gfx_load_bmp(d, (int)sz); if (sf > 0) api->gfx_pixels(sf, &ci.w, &ci.h); }
                if (sf > 0) ci.surf = sf;
                api->free(d);
            }
        } else if ((full.compare(0, 7, "http://") == 0 || full.compare(0, 8, "https://") == 0) && net_img_fetched < 6) {
            /* пропускаем SVG/ICO — декодируем только PNG/JPEG/GIF/BMP */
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
                        int sf = api->img_decode_surf(d, sz, &ci.w, &ci.h);
                        if (sf <= 0) { sf = api->gfx_load_bmp(d, (int)sz); if (sf > 0) api->gfx_pixels(sf, &ci.w, &ci.h); }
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

class LiteWebApp {
public:
    const cravg_api *api;
    FontPack fp;
    CravgContainer container;
    litehtml::document::ptr doc;
    FormControlEl *focused_input = nullptr;

    int win_w = 780;
    int win_h = 540;
    static const int TH = 32;
    static const int BH = 22;
    static const int SB = 12;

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

    std::vector<std::string> hist;
    int hist_idx = -1;
    std::vector<BtnHit> btns;
    int url_x = 0, url_w = 200;

    explicit LiteWebApp(const cravg_api *a) : api(a), container(a, this, &fp) {
        fp.load(api, "/share/fonts.cfp");
    }

    ~LiteWebApp() {
        cancel_fetch();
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
        container.pending_imgs.clear();
        container.pending_css.clear();
        sub_done = sub_total = 0;
        css_updated = false;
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

    static std::string strip_heavy_tags(const std::string &in) {
        if (in.size() < 4096) return in;
        std::string out;
        out.reserve(in.size() < 262144 ? in.size() : 262144);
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
        while (i < n && out.size() < 262144) {
            if (in[i] == '<') {
                if (match_ci(i, "<script")) { skip_until("</script"); continue; }
                if (match_ci(i, "<svg")) { skip_until("</svg"); continue; }
                if (match_ci(i, "<noscript")) { skip_until("</noscript"); continue; }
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
        }
        container.net_css_fetched = 0;
        container.defer_net_subres = use_async;
        container.base_url = url;
        container.page_title.clear();
        container.view_w = win_w - SB;
        container.view_h = win_h - TH - BH;
        std::string clean = strip_heavy_tags(html);
        last_html = clean;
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
        sub_done = 0;
        sub_total = (int)(container.pending_css.size() + container.pending_imgs.size());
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

    void finish_http_page(const std::string &url, const cravg_u8 *body, cravg_u32 sz, int st, const char *ct) {
        if (!body || sz == 0) {
            show_net_error(url, st, nullptr);
            return;
        }
        std::string ctype = ct ? ct : "";
        for (char &ch : ctype) ch = (char)tolower((unsigned char)ch);
        auto ends_with = [&](const char *suf) {
            size_t sl = strlen(suf);
            return url.size() >= sl && strcasecmp(url.c_str() + url.size() - sl, suf) == 0;
        };
        if (ends_with(".stp") || ends_with(".wav") || ends_with(".cva") || ends_with(".bmp") ||
            ctype.find("application/octet-stream") != std::string::npos) {
            size_t slash = url.rfind('/');
            std::string fn = (slash != std::string::npos && slash + 1 < url.size()) ? url.substr(slash + 1) : "download.bin";
            if (fn.size() > 15) fn = fn.substr(0, 15);
            std::string dst = "/downloads/" + fn;
            bool saved = false;
            if (sz <= 8192) {
                if (!api->fs_exists("/downloads")) api->fs_mkdir("/downloads");
                saved = (api->fs_write(dst.c_str(), body, (int)sz, 0) == (int)sz);
            }
            std::string dlp = "<!DOCTYPE html><html><head><title>Download: " + html_escape(fn) + "</title></head><body>"
                              "<h2>Downloaded File</h2><p><b>Name:</b> " + html_escape(fn) + " (" + std::to_string(sz) + " B)</p>"
                              "<p><b>Type:</b> " + html_escape(ctype.empty() ? "binary" : ctype) + "</p>"
                              "<p><b>Status:</b> " + (saved ? ("Saved to <code>" + html_escape(dst) + "</code>") : "Too large for 8 KiB RAMFS") + "</p>"
                              "<p><a href=\"about:start\">&larr; Back to Start</a></p></body></html>";
            set_html(dlp, url);
        } else if (ctype.find("text/plain") != std::string::npos) {
            set_html("<html><head><title>" + html_escape(url) + "</title></head><body><pre>" +
                     html_escape(std::string((const char *)body, sz)) + "</pre></body></html>", url);
        } else {
            set_html(std::string((const char *)body, sz), url);
        }
        page_status_msg = status_msg = "HTTP " + std::to_string(st) + " (" + std::to_string(sz) + " B)";
    }

    void navigate(std::string url, bool push_hist = true) {
        cancel_fetch();
        /* убираем пробелы по краям */
        while (!url.empty() && isspace((unsigned char)url.front())) url.erase(url.begin());
        while (!url.empty() && isspace((unsigned char)url.back())) url.pop_back();
        if (url.empty()) url = "about:start";
        if (url.find("://") == std::string::npos && url.compare(0, 6, "about:") != 0) {
            url = (url[0] == '/' ? "file://" : "https://") + url;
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

        if (url == "about:start") {
            set_html(ABOUT_START_HTML, url);
            page_status_msg = status_msg = "Start Page (litehtml 0.10)";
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

        /* Неблокирующий HTTP/HTTPS в WM-режиме (без фризов мыши и часов!) */
        if (use_async && api->http_async_start && api->http_async_step) {
            int ar = api->http_async_start(url.c_str());
            if (ar > 0) {
                fetch_kind = FETCH_PAGE;
                fetch_url = url;
                fetch_phase = "connecting";
                fetch_rx = 0;
                fetch_anim = 0;
                status_msg = "Loading [connecting]  (Esc / Stop)";
                return;
            }
            show_net_error(url, 0, "Network adapter unavailable (check e1000 NAT)");
            return;
        }

        /* Синхронный HTTP/HTTPS (для CLI self-test или окружений без async API) */
        cravg_u32 sz = 0; int st = 0; char ct[64]; ct[0] = 0;
        cravg_u8 *body = api->http_get(url.c_str(), &sz, &st, ct, sizeof ct);
        finish_http_page(url, body, sz, st, ct);
        if (body) api->free(body);
    }

    int tick(cravg_u32) {
        if (!use_async || !api->http_async_step) return 0;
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
            fetch_phase = ph[0] ? ph : "net";
            fetch_rx = rx;
            fetch_anim = (fetch_anim + 18) % 1000;
            if (fetch_kind == FETCH_PAGE) {
                status_msg = "Loading [" + fetch_phase + "]" +
                             (rx > 0 ? (" " + std::to_string(rx / 1024u) + " KB") : "") + "  (Esc / Stop)";
            } else {
                status_msg = page_status_msg + "  |  " + (fetch_kind == FETCH_CSS ? "CSS " : "Img ") +
                             std::to_string(sub_done + 1) + "/" + std::to_string(sub_total > 0 ? sub_total : 1);
            }
            return 1;
        }

        FetchKind done_kind = fetch_kind;
        std::string done_url = fetch_url;
        fetch_kind = FETCH_NONE;
        fetch_url.clear();
        fetch_phase.clear();
        fetch_rx = 0;

        if (r == 0) {
            if (done_kind == FETCH_PAGE) {
                if (furl[0]) {
                    cur_url = furl;
                    if (!url_focus) url_buf = cur_url;
                    if (hist_idx >= 0 && hist_idx < (int)hist.size()) hist[(size_t)hist_idx] = cur_url;
                }
                finish_http_page(cur_url, body, sz, st, ct);
            } else if (done_kind == FETCH_CSS) {
                sub_done++;
                if (body && st == 200 && sz > 0 && sz <= 48u * 1024u) {
                    container.css_cache[done_url] = std::string((const char *)body, sz);
                    css_updated = true;
                }
                if (container.pending_css.empty() && container.pending_imgs.empty()) status_msg = page_status_msg;
            } else if (done_kind == FETCH_IMG) {
                sub_done++;
                if (body && st == 200 && sz > 0) {
                    CachedImg ci; ci.tried = true;
                    int sf = api->img_decode_surf(body, sz, &ci.w, &ci.h);
                    if (sf <= 0) { sf = api->gfx_load_bmp(body, (int)sz); if (sf > 0) api->gfx_pixels(sf, &ci.w, &ci.h); }
                    if (sf > 0) {
                        ci.surf = sf;
                        auto it = container.img_cache.find(done_url);
                        if (it != container.img_cache.end() && it->second.surf > 0) api->gfx_free(it->second.surf);
                        container.img_cache[done_url] = ci;
                        if (doc) {
                            doc->render((litehtml::pixel_t)(win_w - SB));
                            doc_h = (int)doc->height();
                            clamp_scroll();
                        }
                    }
                }
                if (container.pending_imgs.empty()) status_msg = page_status_msg;
            }
            if (body) api->free(body);
        } else {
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
        int maxs = doc_h - (win_h - TH - BH);
        if (maxs < 0) maxs = 0;
        if (scroll_y < 0) scroll_y = 0;
        if (scroll_y > maxs) scroll_y = maxs;
    }

    void resize(int w, int h) {
        if (w == win_w && h == win_h) return;
        win_w = w; win_h = h;
        container.view_w = w - SB;
        container.view_h = h - TH - BH;
        if (doc) {
            doc->render((litehtml::pixel_t)(w - SB));
            doc_h = (int)doc->height();
        }
        clamp_scroll();
    }

    void draw(int surf, int w, int h) {
        if (w != win_w || h != win_h) resize(w, h);
        int sw = 0, sh = 0;
        cravg_u32 *px = api->gfx_pixels(surf, &sw, &sh);
        if (!px) return;

        DrawCtx dc;
        dc.px = px; dc.surf = surf; dc.sw = sw; dc.sh = sh;
        dc.ox = 0; dc.oy = TH; dc.scroll_y = scroll_y;
        dc.clips.push_back({0, 0, sw, sh});

        /* 1. Панель инструментов */
        dc.fill_rect(0, 0, w, TH, 0x1E293B, 255);
        dc.fill_rect(0, TH - 1, w, 1, 0x334155, 255);
        btns.clear();
        int bx = 6;
        auto add_btn = [&](const char *lbl, cravg_u32 bg, int act) {
            int bw = (int)strlen(lbl) * 8 + 12;
            btns.push_back({bx, 5, bw, 22, lbl, bg, act});
            dc.fill_rect(bx, 5, bw, 22, bg, 255);
            int ui_f = fp.pick_face(0, 0, 14);
            if (fp.hdr && ui_f >= 0) {
                int tw = fp.text_width(ui_f, lbl);
                fp.draw_text(px, sw, sh, bx, 5, bx + bw, 27, ui_f, bx + (bw - tw) / 2, 7, lbl, 0xFFFFFF);
            } else {
                api->gfx_target(surf); api->gfx_clip(0, 0, w, h);
                api->gfx_text(bx + 6, 8, lbl, (int)strlen(lbl), 0xFFFFFF, 1);
            }
            bx += bw + 4;
        };
        add_btn("<", hist_idx > 0 ? 0x334155 : 0x1E293B, 1);
        add_btn(">", hist_idx + 1 < (int)hist.size() ? 0x334155 : 0x1E293B, 2);
        if (fetch_kind != FETCH_NONE) add_btn("X", 0xDC2626, 7);
        else add_btn("R", 0x334155, 3);
        add_btn("Home", 0x334155, 4);
        add_btn("Demo", 0x0F766E, 5);

        int gw = 34, gx = w - gw - 6;
        btns.push_back({gx, 5, gw, 22, "Go", 0x2563EB, 6});
        dc.fill_rect(gx, 5, gw, 22, 0x2563EB, 255);
        int ui_f = fp.pick_face(0, 0, 14);
        if (fp.hdr && ui_f >= 0) fp.draw_text(px, sw, sh, gx, 5, gx + gw, 27, ui_f, gx + 8, 7, "Go", 0xFFFFFF);

        url_x = bx; url_w = gx - bx - 6;
        if (url_w < 60) url_w = 60;
        dc.fill_rect(url_x, 5, url_w, 22, url_focus ? 0x38BDF8 : 0x475569, 255);
        dc.fill_rect(url_x + 1, 6, url_w - 2, 20, 0x0F172A, 255);
        std::string udisp = (url_focus && !url_sel_all) ? (url_buf + "_") : url_buf;
        if (fp.hdr && ui_f >= 0) {
            if (url_focus && url_sel_all && !url_buf.empty()) {
                int sw_txt = fp.text_width(ui_f, url_buf.c_str()) + 4;
                if (sw_txt > url_w - 8) sw_txt = url_w - 8;
                dc.fill_rect(url_x + 4, 7, sw_txt, 18, 0x2563EB, 255);
            }
            fp.draw_text(px, sw, sh, url_x + 4, 6, url_x + url_w - 4, 26, ui_f, url_x + 6, 7, udisp.c_str(),
                         (url_focus && url_sel_all) ? 0xFFFFFF : 0xE2E8F0);
        }
        if (fetch_kind != FETCH_NONE) {
            int bar_w = w / 4;
            if (bar_w < 60) bar_w = 60;
            int bar_x = ((w + bar_w) * fetch_anim) / 1000 - bar_w;
            dc.fill_rect(0, TH - 3, w, 3, 0x0F172A, 255);
            dc.fill_rect(bar_x, TH - 3, bar_w, 3, 0x38BDF8, 255);
        }

        /* 2. Область документа litehtml */
        int vw = w - SB, vh = h - TH - BH;
        dc.fill_rect(0, TH, vw, vh, 0xFFFFFF, 255);
        dc.push_clip(0, TH, vw, vh);
        if (doc) {
            litehtml::position clip_pos(0, (litehtml::pixel_t)scroll_y, (litehtml::pixel_t)vw, (litehtml::pixel_t)vh);
            doc->draw((litehtml::uint_ptr)&dc, 0, 0, &clip_pos);
        }
        dc.pop_clip();

        /* 3. Полоса прокрутки */
        dc.fill_rect(vw, TH, SB, vh, 0x1E293B, 255);
        if (doc_h > vh && vh > 24) {
            int th = (vh * vh) / doc_h;
            if (th < 20) th = 20;
            int ty = TH + (int)((long long)(vh - th) * scroll_y / (doc_h - vh));
            dc.fill_rect(vw + 2, ty, SB - 4, th, 0x38BDF8, 255);
        }

        /* 4. Строка состояния */
        dc.fill_rect(0, h - BH, w, BH, 0x1E293B, 255);
        dc.fill_rect(0, h - BH, w, 1, 0x334155, 255);
        std::string st = !container.hover_url.empty() ? container.hover_url
                         : ((container.page_title.empty() ? cur_url : container.page_title) + "  |  " + status_msg);
        int st_f = fp.pick_face(0, 0, 12);
        if (fp.hdr && st_f >= 0) {
            fp.draw_text(px, sw, sh, 6, h - BH + 2, w - 6, h - 1, st_f, 8, h - BH + 4, st.c_str(),
                         container.hover_url.empty() ? 0xCBD5E1 : 0x38BDF8);
        }
    }

    int mouse(int ev, int x, int y, int btn, int wheel) {
        if (ev == CRAVG_MEV_WHEEL) {
            scroll_y += (wheel > 0 ? -48 : 48);
            clamp_scroll();
            return 1;
        }
        if (ev == CRAVG_MEV_MOVE) {
            if (doc && y >= TH && y < win_h - BH && x < win_w - SB) {
                litehtml::position::vector redraw;
                std::string prev = container.hover_url;
                doc->on_mouse_over((litehtml::pixel_t)x, (litehtml::pixel_t)(y - TH + scroll_y),
                                   (litehtml::pixel_t)x, (litehtml::pixel_t)(y - TH), redraw);
                return (prev != container.hover_url || !redraw.empty()) ? 1 : 0;
            }
            return 0;
        }
        if (ev == CRAVG_MEV_DOWN && btn == 1) {
            /* Клики по панели инструментов */
            if (y < TH) {
                focused_input = nullptr;
                for (const auto &b : btns) {
                    if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                        url_focus = false;
                        if (b.act == 1 && hist_idx > 0) navigate(hist[(size_t)--hist_idx], false);
                        else if (b.act == 2 && hist_idx + 1 < (int)hist.size()) navigate(hist[(size_t)++hist_idx], false);
                        else if (b.act == 3) navigate(cur_url, false);
                        else if (b.act == 4) navigate("about:start", true);
                        else if (b.act == 5) navigate("about:demo", true);
                        else if (b.act == 6) navigate(url_buf, true);
                        else if (b.act == 7) { cancel_fetch(); status_msg = "Cancelled"; }
                        return 1;
                    }
                }
                if (x >= url_x && x < url_x + url_w) { url_sel_all = !url_focus; url_focus = true; return 1; }
                url_focus = false; url_sel_all = false;
                return 1;
            }
            /* Клик по полосе прокрутки */
            if (x >= win_w - SB && y >= TH && y < win_h - BH) {
                int vh = win_h - TH - BH;
                if (doc_h > vh && vh > 0) {
                    scroll_y = (int)((long long)(y - TH) * (doc_h - vh) / vh);
                    clamp_scroll();
                }
                return 1;
            }
            /* Клик по документу */
            url_focus = false;
            focused_input = nullptr;
            if (doc && y >= TH && y < win_h - BH) {
                litehtml::position::vector redraw;
                int dx = x, dy = y - TH + scroll_y;
                container.pending_nav.clear();
                doc->on_lbutton_down((litehtml::pixel_t)dx, (litehtml::pixel_t)dy, (litehtml::pixel_t)dx, (litehtml::pixel_t)(y - TH), redraw);
                doc->on_lbutton_up((litehtml::pixel_t)dx, (litehtml::pixel_t)dy, (litehtml::pixel_t)dx, (litehtml::pixel_t)(y - TH), redraw);
                if (!container.pending_nav.empty()) {
                    std::string u = container.pending_nav;
                    container.pending_nav.clear();
                    navigate(u, true);
                }
                return 1;
            }
        }
        return 0;
    }

    int key(int k, int mods, int base) {
        int b = base ? base : k;
        if (b >= 'A' && b <= 'Z') b += 32;
        if ((mods & 2) && b == 'l') { url_focus = true; url_sel_all = true; focused_input = nullptr; return 1; }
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
                if (focused_input) { focused_input->value += cl; return 1; }
            }
        }
        if (url_focus) {
            if (k == 27) { url_focus = false; url_sel_all = false; url_buf = cur_url; return 1; }
            if (k == 10 || k == 13) { url_sel_all = false; navigate(url_buf, true); return 1; }
            if (k == 8) {
                if (url_sel_all) { url_buf.clear(); url_sel_all = false; }
                else if (!url_buf.empty()) url_buf.pop_back();
                return 1;
            }
            if (k >= 32 && k < 127) {
                if (url_sel_all) { url_buf.clear(); url_sel_all = false; }
                url_buf.push_back((char)k); return 1;
            }
            return 0;
        }
        if (focused_input) {
            if (k == 27) { focused_input = nullptr; return 1; }
            if (k == 10 || k == 13) { submit_form(focused_input); return 1; }
            if (k == 8) { if (!focused_input->value.empty()) focused_input->value.pop_back(); return 1; }
            if (k >= 32 && k < 127) { focused_input->value.push_back((char)k); return 1; }
            return 0;
        }
        int pg = (win_h - TH - BH) - 32;
        if (pg < 64) pg = 64;
        if (k == CRAVG_KEY_UP) { scroll_y -= 32; clamp_scroll(); return 1; }
        if (k == CRAVG_KEY_DOWN) { scroll_y += 32; clamp_scroll(); return 1; }
        if (k == CRAVG_KEY_PGUP) { scroll_y -= pg; clamp_scroll(); return 1; }
        if (k == CRAVG_KEY_PGDN || k == ' ') { scroll_y += pg; clamp_scroll(); return 1; }
        if (k == CRAVG_KEY_HOME) { scroll_y = 0; return 1; }
        if (k == CRAVG_KEY_END) { scroll_y = doc_h; clamp_scroll(); return 1; }
        if (k == 27 && fetch_kind != FETCH_NONE) { cancel_fetch(); status_msg = "Cancelled"; return 1; }
        if (k == 8 && hist_idx > 0) { navigate(hist[(size_t)--hist_idx], false); return 1; }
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
    app->use_async = (api->struct_size >= sizeof(struct cravg_api) && api->http_async_start && api->http_async_step);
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
