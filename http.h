/* http.h - HTTP/1.0 клиент поверх TCP из net.h: URL, редиректы, chunked. Чистый C. */
#ifndef HTTP_H
#define HTTP_H
#ifndef XBSS
#define XBSS
#endif
#include "version.h"
#define HE_URL     -1
#define HE_HTTPS   -2
#define HE_DNS     -3
#define HE_CONNECT -4
#define HE_SEND    -5
#define HE_NORESP  -6
#define HE_ABORT   -7
#define HE_LOOP    -8
#define HE_TLS     -9

static int (*http_abort)(void);
static void (*http_progress)(int got, int total);
static int http_aborted;
static const char *http_accept = "text/html, text/plain";
static int http_doh_on = 1;            /* запасной DNS через HTTPS, если обычный не дал адрес */
static int dns_via_doh, doh_last_err;
static u32 http_resolve(const char *name);
static u8 *http_buf;
static int http_max;
static u8 *http_raw;                  /* сырой TCP-поток для https (если NULL - https недоступен) */
static int http_rawmax;
static void (*http_rand)(u8 *, int);

struct hres {
    int status, html, body_off, body_len, truncated;   /* html: 1 - HTML, 0 - текст, -1 - бинарные данные */
    char loc[512], url[512], ctype[48];
};

static int h_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static char h_lc(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int ci_prefix(const char *s, const char *p) {
    while (*p) { if (h_lc(*s) != h_lc(*p)) return 0; s++; p++; }
    return 1;
}
static void h_apnd(char *d, int *n, int max, const char *s) {
    while (*s && *n < max - 1) d[(*n)++] = *s++;
    d[*n] = 0;
}
static const char *http_err_str(int e) {
    switch (e) {
        case HE_URL: return "Invalid or unsupported URL";
        case HE_HTTPS: return "HTTPS is not available in this build.";
        case HE_TLS:
#ifdef HTTP_TLS
            return tls_err_str();
#else
            return "TLS error";
#endif
        case HE_DNS:
            switch (dns_why) {
                case 1: return "Cannot resolve the name: no DNS server is configured. Run 'dhcp' or 'dns 8.8.8.8'.";
                case 2: return "Cannot resolve the name: the DNS server is unreachable. Wrong network settings? Run 'dhcp' (bridged/real network) or check 'ifconfig'.";
                case 3: return "Cannot resolve the name: the DNS server did not answer. Try 'dhcp', or set another one, e.g. 'dns 8.8.8.8'.";
                case 4: return "The DNS servers say this host name does not exist (NXDOMAIN). If it surely exists, run 'netdiag'.";
                case 5: return "This name has no IPv4 address.";
                case 6: return "The DNS server returned an error (not NXDOMAIN). Run 'netdiag' to see which one.";
            }
            return "Cannot resolve the host name (DNS failed)";
        case HE_CONNECT: return "Cannot connect to the server (no route, refused or timed out)";
        case HE_SEND: return "Failed to send the request";
        case HE_NORESP: return "The server did not send a response";
        case HE_ABORT: return "Cancelled";
        case HE_LOOP: return "Too many redirects";
    }
    return "Error";
}

static int http_parse_url(const char *u, int *https, char *host, int hmax, int *port, char *path, int pmax) {
    *https = 0;
    if (ci_prefix(u, "http://")) u += 7;
    else if (ci_prefix(u, "https://")) { *https = 1; u += 8; }
    int h = 0;
    while (*u && *u != '/' && *u != ':' && *u != '?' && *u != '#') {
        if (*u == ' ' || *u == '\r' || *u == '\n' || *u == '\t' || h + 1 >= hmax) return -1;
        host[h++] = *u++;
    }
    host[h] = 0;
    if (!h) return -1;
    *port = *https ? 443 : 80;
    if (*u == ':') {
        u++;
        int p = 0;
        while (*u >= '0' && *u <= '9') { p = p * 10 + (*u - '0'); u++; if (p > 65535) return -1; }
        if (!p) return -1;
        *port = p;
    }
    int k = 0;
    if (*u != '/') path[k++] = '/';
    while (*u && *u != '#') {
        if (*u == '\r' || *u == '\n' || k + 1 >= pmax) return -1;
        path[k++] = (*u == ' ') ? '+' : *u;
        u++;
    }
    path[k] = 0;
    return 0;
}

/* ---- относительные ссылки ---- */
static int url_has_scheme(const char *h) {
    int i = 0;
    while ((h[i] >= 'a' && h[i] <= 'z') || (h[i] >= 'A' && h[i] <= 'Z') || (h[i] >= '0' && h[i] <= '9') || h[i] == '+' || h[i] == '-' || h[i] == '.') i++;
    return i > 0 && h[i] == ':';
}
static void url_norm(char *u) {                    /* убирает #фрагмент, сворачивает . и .. в пути */
    for (char *f = u; *f; f++) if (*f == '#') { *f = 0; break; }
    char *p = u;
    while (*p && !(p[0] == ':' && p[1] == '/' && p[2] == '/')) p++;
    if (!*p) return;
    p += 3;
    while (*p && *p != '/' && *p != '?') p++;
    if (*p != '/') return;
    char *ps = p, *qs = p, query[260];
    while (*qs && *qs != '?') qs++;
    int ql = 0;
    while (qs[ql] && ql < 258) { query[ql] = qs[ql]; ql++; }
    query[ql] = 0;
    *qs = 0;
    char out[300]; int on = 0, ns = 0, st[40], i = 0;
    while (ps[i]) {
        i++;
        int s = i;
        while (ps[i] && ps[i] != '/') i++;
        int L = i - s, last = !ps[i];
        if (L == 0) { if (last && on < 298) out[on++] = '/'; continue; }
        if (L == 1 && ps[s] == '.') { if (last && on < 298) out[on++] = '/'; continue; }
        if (L == 2 && ps[s] == '.' && ps[s + 1] == '.') {
            if (ns > 0) on = st[--ns];
            if (last && on < 298) out[on++] = '/';
            continue;
        }
        if (on + L + 2 >= 298) break;
        if (ns < 40) st[ns++] = on;
        out[on++] = '/';
        for (int k = 0; k < L; k++) out[on++] = ps[s + k];
    }
    if (on == 0) out[on++] = '/';
    out[on] = 0;
    int k = 0;
    for (int j = 0; out[j]; j++) ps[k++] = out[j];
    for (int j = 0; query[j]; j++) ps[k++] = query[j];
    ps[k] = 0;
}
static int url_resolve(const char *base, const char *href, char *out, int max) {
    char tmp[600]; int n = 0;
    while (*href == ' ') href++;
    if (!*href) return -1;
    tmp[0] = 0;
    if (ci_prefix(href, "http://") || ci_prefix(href, "https://") || ci_prefix(href, "file://")) {
        h_apnd(tmp, &n, sizeof tmp, href);
    } else if (url_has_scheme(href)) {
        return -1;                                   /* mailto:, javascript: и т.п. */
    } else {
        int sl;
        if (ci_prefix(base, "https://")) sl = 8; else if (ci_prefix(base, "http://")) sl = 7;
        else if (ci_prefix(base, "file://")) sl = 7; else return -1;
        int ol = sl;
        while (base[ol] && base[ol] != '/' && base[ol] != '?' && base[ol] != '#') ol++;
        if (href[0] == '/' && href[1] == '/') {
            for (int i = 0; i < sl - 2; i++) tmp[n++] = base[i];      /* "http:" */
            tmp[n] = 0; h_apnd(tmp, &n, sizeof tmp, href);
        } else if (href[0] == '/') {
            for (int i = 0; i < ol; i++) tmp[n++] = base[i];
            tmp[n] = 0; h_apnd(tmp, &n, sizeof tmp, href);
        } else if (href[0] == '#') {
            h_apnd(tmp, &n, sizeof tmp, base);
        } else if (href[0] == '?') {
            int e = ol;
            while (base[e] && base[e] != '?' && base[e] != '#') e++;
            for (int i = 0; i < e; i++) tmp[n++] = base[i];
            tmp[n] = 0; h_apnd(tmp, &n, sizeof tmp, href);
        } else {
            int e = ol, ls = -1;
            while (base[e] && base[e] != '?' && base[e] != '#') { if (base[e] == '/') ls = e; e++; }
            if (ls < 0) { for (int i = 0; i < ol; i++) tmp[n++] = base[i]; tmp[n++] = '/'; }
            else for (int i = 0; i <= ls; i++) tmp[n++] = base[i];
            tmp[n] = 0; h_apnd(tmp, &n, sizeof tmp, href);
        }
    }
    if (n >= max) return -1;
    url_norm(tmp);
    int k = 0;
    while (tmp[k]) { out[k] = tmp[k]; k++; }
    out[k] = 0;
    return 0;
}

/* ---- разбор ответа ---- */
static int http_find_hdr_end(const u8 *b, int len, int from) {
    for (int i = from; i + 3 < len; i++)
        if (b[i] == '\r' && b[i + 1] == '\n' && b[i + 2] == '\r' && b[i + 3] == '\n') return i + 4;
    return -1;
}
static int http_hdr(const u8 *b, int hdr_end, const char *name, char *out, int max) {
    int i = 0;
    while (i < hdr_end && b[i] != '\n') i++;           /* пропускаем строку статуса */
    i++;
    while (i < hdr_end) {
        int e = i;
        while (e < hdr_end && b[e] != '\n') e++;
        if (ci_prefix((const char *)b + i, name)) {
            int p = i + h_len(name);
            while (p < e && (b[p] == ' ' || b[p] == '\t')) p++;
            int k = 0;
            while (p < e && b[p] != '\r' && k < max - 1) out[k++] = b[p++];
            while (k > 0 && (out[k - 1] == ' ' || out[k - 1] == '\t')) k--;
            out[k] = 0;
            return 1;
        }
        i = e + 1;
    }
    return 0;
}
static int http_dechunk(u8 *b, int off, int len) {
    int src = off, dst = off, end = off + len;
    while (src < end) {
        u32 sz = 0; int digits = 0;
        while (src < end) {
            char c = h_lc(b[src]); int v;
            if (c >= '0' && c <= '9') v = c - '0'; else if (c >= 'a' && c <= 'f') v = c - 'a' + 10; else break;
            if (digits < 8) sz = sz * 16 + v;
            digits++; src++;
        }
        while (src < end && b[src] != '\n') src++;
        if (src >= end) break;
        src++;
        if (!digits || sz == 0) break;
        u32 avail = (u32)(end - src);
        int n = (sz > avail) ? (int)avail : (int)sz;
        for (int i = 0; i < n; i++) b[dst++] = b[src + i];
        src += n;
        if (src < end && b[src] == '\r') src++;
        if (src < end && b[src] == '\n') src++;
    }
    return dst - off;
}

static int http_tls_len(void) {
#ifdef HTTP_TLS
    return tls_plen;
#else
    return 0;
#endif
}
static int http_tls_done(void) {
#ifdef HTTP_TLS
    return tls_closed;
#else
    return 0;
#endif
}
static int http_tls_over(void) {
#ifdef HTTP_TLS
    return tls_poverflow;
#else
    return 0;
#endif
}
static void http_shutdown(int https) {
#ifdef HTTP_TLS
    if (https) tls_close_notify();
#else
    (void)https;
#endif
    tcp_close();
}
#ifdef HTTP_TLS
static void http_tls_pump(void) {
    net_poll();
    tls_rlen = tcp_blen;
    if (http_progress) http_progress(tls_rlen, 0);
}
static int http_tls_send(const u8 *d, int n) { return tcp_send(d, n); }
static int http_tls_dead(void) {
    if (http_abort && http_abort()) { http_aborted = 1; return 1; }
    return tcp_rst || tcp_fin || tcp_state == TCP_CLOSED;
}
#endif

static int (*http_gzip_fn)(const u8 *src, int src_len, u8 *dst, int dst_cap);

static int http_build_req(char *req, int max, const char *host, int port, int https, const char *path) {
    int n = 0;
    h_apnd(req, &n, max, "GET "); h_apnd(req, &n, max, path);
    h_apnd(req, &n, max, " HTTP/1.0\r\nHost: "); h_apnd(req, &n, max, host);
    if ((!https && port != 80) || (https && port != 443)) {
        char ps[12]; int pi = 0;
        ps[pi++] = ':';
        int pv = port, pdiv = 10000;
        while (pdiv > 1 && pv / pdiv == 0) pdiv /= 10;
        while (pdiv >= 1) { ps[pi++] = '0' + (pv / pdiv); pv %= pdiv; pdiv /= 10; }
        ps[pi] = 0;
        h_apnd(req, &n, max, ps);
    }
    h_apnd(req, &n, max, "\r\nUser-Agent: " CRAVGOS_USER_AGENT "\r\nAccept: ");
    h_apnd(req, &n, max, http_accept);
    if (http_gzip_fn) h_apnd(req, &n, max, "\r\nAccept-Encoding: gzip, identity");
    h_apnd(req, &n, max, "\r\nConnection: close\r\n\r\n");
    return n;
}
static int http_finish_resp(struct hres *r, int https, int hdr_end, int clen) {
    int total = https ? http_tls_len() : tcp_blen;
    r->truncated = tcp_overflow || (https && http_tls_over());
    if (hdr_end < 0) hdr_end = http_find_hdr_end(http_buf, total, 0);
    if (hdr_end < 0 || total < 12) {
#ifdef HTTP_TLS
        if (https && tls_err != TLSE_NONE) return HE_TLS;
#endif
        return HE_NORESP;
    }
    int st = 0, i = 0;
    while (i < total && http_buf[i] != ' ') i++;
    i++;
    while (i < total && http_buf[i] >= '0' && http_buf[i] <= '9') st = st * 10 + (http_buf[i++] - '0');
    r->status = st;
    http_hdr(http_buf, hdr_end, "location:", r->loc, sizeof r->loc);
    http_hdr(http_buf, hdr_end, "content-type:", r->ctype, sizeof r->ctype);
    char te[24], ce[24];
    int body_len = total - hdr_end;
    if (http_hdr(http_buf, hdr_end, "transfer-encoding:", te, sizeof te) && ci_prefix(te, "chunked"))
        body_len = http_dechunk(http_buf, hdr_end, body_len);
    else if (clen >= 0 && clen < body_len) body_len = clen;
    /* RFC 1952 gzip распаковка (использует свободный http_raw как временный буфер) */
    if (http_gzip_fn && http_raw && http_rawmax > 16 && body_len >= 18 &&
        http_hdr(http_buf, hdr_end, "content-encoding:", ce, sizeof ce) && ci_prefix(ce, "gzip")) {
        int out_cap = http_rawmax - 1;
        if (out_cap > http_max - hdr_end - 1) out_cap = http_max - hdr_end - 1;
        if (out_cap > 0) {
            int ulen = http_gzip_fn(http_buf + hdr_end, body_len, http_raw, out_cap);
            if (ulen > 0) {
                for (int k = 0; k < ulen; k++) http_buf[hdr_end + k] = http_raw[k];
                body_len = ulen;
            }
        }
    }
    r->body_off = hdr_end; r->body_len = body_len;
    http_buf[hdr_end + body_len] = 0;
    int is_html = 0, is_text = 0;
    for (int k = 0; r->ctype[k]; k++) {
        if (ci_prefix(r->ctype + k, "html")) is_html = 1;
        if (ci_prefix(r->ctype + k, "text/")) is_text = 1;
    }
    if (!r->ctype[0]) { is_text = 1; is_html = (body_len > 0 && http_buf[hdr_end] == '<'); }
    r->html = is_html ? 1 : (is_text ? 0 : -1);
    return 0;
}
static void http_parse_hdr_meta(int hdr_end, int *clen, int *is_chunked) {
    char v[24];
    if (http_hdr(http_buf, hdr_end, "content-length:", v, sizeof v)) {
        int c = 0;
        for (int i = 0; v[i] >= '0' && v[i] <= '9'; i++) if (c < 100000000) c = c * 10 + (v[i] - '0');
        *clen = c;
    }
    if (http_hdr(http_buf, hdr_end, "transfer-encoding:", v, sizeof v) && ci_prefix(v, "chunked")) *is_chunked = 1;
}
static int http_rx_done(int https, int hdr_end, int clen, int is_chunked, int rl) {
    if (tcp_fin || tcp_rst || tcp_state == TCP_CLOSED || tcp_overflow || (https && http_tls_done())) return 1;
    if (hdr_end >= 0 && clen >= 0 && rl - hdr_end >= clen) return 1;
    if (hdr_end >= 0 && is_chunked && clen < 0 && rl >= hdr_end + 5) {
        const u8 *b = http_buf + hdr_end;
        int bl = rl - hdr_end;
        if (bl == 5 && b[0] == '0' && b[1] == '\r' && b[2] == '\n' && b[3] == '\r' && b[4] == '\n') return 1;
        if (bl >= 5 && b[bl - 5] == '\r' && b[bl - 4] == '\n' && b[bl - 3] == '0' && b[bl - 2] == '\r' && b[bl - 1] == '\n') return 1;
        if (bl >= 7 && b[bl - 7] == '\r' && b[bl - 6] == '\n' && b[bl - 5] == '0' && b[bl - 4] == '\r' && b[bl - 3] == '\n' && b[bl - 2] == '\r' && b[bl - 1] == '\n') return 1;
    }
    return 0;
}

static int http_fetch_inner(const char *url, struct hres *r) {
    char host[128], path[400];
    int https, port;
    http_aborted = 0;
    r->status = 0; r->html = 0; r->body_off = r->body_len = r->truncated = 0; r->loc[0] = r->ctype[0] = 0;
#ifdef HTTP_TLS
    tls_err = TLSE_NONE; tls_alert = 0; tls_closed = 0; tls_up = 0;
    tls_plen = 0; tls_poverflow = 0; tls_rlen = 0; tls_rpos = 0;
#endif
    if (!http_buf || http_max <= 0) return HE_URL;
    if (http_parse_url(url, &https, host, sizeof host, &port, path, sizeof path) < 0) return HE_URL;
    if (https && !http_raw) return HE_HTTPS;
#ifndef HTTP_TLS
    if (https) return HE_HTTPS;
#endif
    u32 ip;
    if ((host[0] == '1' && host[1] == '2' && host[2] == '7' && host[3] == '.') ||
        (ci_prefix(host, "localhost") && (host[9] == 0 || host[9] == '.'))) {
        ip = (ngw && ((nip >> 8) == 0x0A0002u)) ? ngw : 0x7F000001u;
    } else if (!net_parse_ip(host, &ip)) {
        ip = http_resolve(host);
        if (!ip) return (http_aborted || (http_abort && http_abort())) ? HE_ABORT : HE_DNS;
    }
    tcp_buf = https ? http_raw : http_buf; tcp_bmax = https ? http_rawmax : http_max;
    if (tcp_connect(ip, (u16)port) < 0) return (http_abort && http_abort()) ? HE_ABORT : HE_CONNECT;
#ifdef HTTP_TLS
    if (https) {
        tls_raw = tcp_buf; tls_rlen = 0; tls_rpos = 0;
        tls_plain = http_buf; tls_pmax = http_max;
        tls_pump = http_tls_pump; tls_send_raw = http_tls_send; tls_dead = http_tls_dead; tls_ms = ms_now; tls_rand = http_rand;
        if (tls_handshake(host) < 0) { tcp_close(); return http_aborted ? HE_ABORT : HE_TLS; }
    }
#endif
    char req[800];
    int n = http_build_req(req, sizeof req, host, port, https, path);
#ifdef HTTP_TLS
    if (https) { if (tls_send((const u8 *)req, n) < 0) { tcp_close(); return (http_abort && http_abort()) ? HE_ABORT : HE_SEND; } }
    else
#endif
    if (tcp_send((const u8 *)req, n) < 0) { tcp_close(); return (http_abort && http_abort()) ? HE_ABORT : HE_SEND; }
    u32 t_start = ms_now(), t_last = t_start;
    int last_len = 0, hdr_end = -1, clen = -1, is_chunked = 0, scan = 0, rl = 0;
    for (;;) {
        net_poll();
#ifdef HTTP_TLS
        if (https) {
            tls_rlen = tcp_blen;
            tls_process();
            if (tls_rpos > 0) {
                int rem = tcp_blen - tls_rpos;
                if (rem < 0) rem = 0;
                for (int i = 0; i < rem; i++) tcp_buf[i] = tcp_buf[tls_rpos + i];
                tcp_blen = rem; tls_rpos = 0; tls_rlen = rem;
            }
        }
#endif
        rl = https ? http_tls_len() : tcp_blen;
        if (rl != last_len) { last_len = rl; t_last = ms_now(); }
        if (http_progress) http_progress(rl, clen);
        if (hdr_end < 0) {
            hdr_end = http_find_hdr_end(http_buf, rl, scan);
            scan = rl > 3 ? rl - 3 : 0;
            if (hdr_end >= 0) http_parse_hdr_meta(hdr_end, &clen, &is_chunked);
        }
        if (http_rx_done(https, hdr_end, clen, is_chunked, rl)) break;
        u32 now = ms_now();
        if (now - t_last > 8000 || now - t_start > 40000) break;
        if (http_abort && http_abort()) { http_shutdown(https); return HE_ABORT; }
    }
    http_shutdown(https);
    return http_finish_resp(r, https, hdr_end, clen);
}
static int http_fetch(const char *url, struct hres *r) {
    int (*prev_na)(void) = net_abort;
    net_abort = http_abort;
    int res = http_fetch_inner(url, r);
    net_abort = prev_na;
    return res;
}
static int http_get_follow(const char *url, struct hres *r) {
    char cur[512];
    int k = 0;
    if (!url || !url[0]) return HE_URL;
    if (!ci_prefix(url, "http://") && !ci_prefix(url, "https://")) {
        for (int i = 0; url[i]; i++) if (url[i] == ':' && url[i + 1] == '/' && url[i + 2] == '/') return HE_URL;
        h_apnd(cur, &k, sizeof cur, "http://");
    }
    if (k + h_len(url) >= (int)sizeof cur) return HE_URL;
    h_apnd(cur, &k, sizeof cur, url);
    for (int hop = 0; hop < 6; hop++) {
        int e = http_fetch(cur, r);
        for (k = 0; cur[k]; k++) r->url[k] = cur[k];
        r->url[k] = 0;
        if (e < 0) return e;
        if (r->status >= 300 && r->status < 400 && r->loc[0]) {
            char nx[512];
            if (url_resolve(cur, r->loc, nx, sizeof nx) < 0) return HE_URL;
            int same = 1;
            for (k = 0; cur[k] || nx[k]; k++) if (cur[k] != nx[k]) { same = 0; break; }
            if (same) return HE_LOOP;
            for (k = 0; nx[k]; k++) cur[k] = nx[k];
            cur[k] = 0;
            continue;
        }
        return 0;
    }
    return HE_LOOP;
}
/* ---- DNS через HTTPS (JSON API Cloudflare / Google) ---- */
static int json_status(const char *s, int n) {
    for (int i = 0; i + 8 < n; i++)
        if (s[i] == '"' && s[i + 1] == 'S' && s[i + 2] == 't' && s[i + 3] == 'a' && s[i + 4] == 't' && s[i + 5] == 'u' && s[i + 6] == 's' && s[i + 7] == '"') {
            int j = i + 8, v = 0;
            while (j < n && (s[j] == ' ' || s[j] == ':')) j++;
            if (j >= n || s[j] < '0' || s[j] > '9') return -1;
            while (j < n && s[j] >= '0' && s[j] <= '9') v = v * 10 + (s[j++] - '0');
            return v;
        }
    return -1;
}
static u32 json_first_ipv4(const char *s, int n) {          /* первый "data":"a.b.c.d" внутри "Answer" */
    int a = -1;
    for (int i = 0; i + 8 <= n; i++)
        if (s[i] == '"' && s[i + 1] == 'A' && s[i + 2] == 'n' && s[i + 3] == 's' && s[i + 4] == 'w' && s[i + 5] == 'e' && s[i + 6] == 'r' && s[i + 7] == '"') { a = i; break; }
    if (a < 0) return 0;
    for (int i = a; i + 6 < n; i++) {
        if (s[i] == '"' && s[i + 1] == 'd' && s[i + 2] == 'a' && s[i + 3] == 't' && s[i + 4] == 'a' && s[i + 5] == '"') {
            int j = i + 6;
            while (j < n && (s[j] == ' ' || s[j] == ':')) j++;
            if (j < n && s[j] == '"') {
                j++;
                char v[20]; int k = 0;
                while (j < n && s[j] != '"' && k < 19) v[k++] = s[j++];
                v[k] = 0;
                u32 ip;
                if (net_parse_ip(v, &ip)) return ip;          /* CNAME и AAAA отсекаются разбором IPv4 */
            }
        }
    }
    return 0;
}
static u32 http_doh_lookup(const char *name) {
#ifdef HTTP_TLS
    static const char *base[2] = { "https://8.8.8.8/resolve?type=A&name=", "https://1.1.1.1/dns-query?type=A&name=" };
    static const char *acc[2] = { "application/json", "application/dns-json" };
    static const u32 who[2] = { 0x08080808u, 0x01010101u };
    if (!http_doh_on || !http_raw || h_len(name) > 200) return 0;
    for (int k = 0; k < 2; k++) {
        char url[300]; int n = 0; url[0] = 0;
        h_apnd(url, &n, sizeof url, base[k]); h_apnd(url, &n, sizeof url, name);
        struct hres r;
        const char *old = http_accept;
        http_accept = acc[k];
        int e = http_fetch(url, &r);
        http_accept = old;
        doh_last_err = e;
        if (e == HE_ABORT) return 0;
        if (e < 0 || r.status != 200 || r.body_len <= 0) continue;
        const char *js = (const char *)http_buf + r.body_off;
        u32 ip = json_first_ipv4(js, r.body_len);
        if (ip) { dns_used = who[k]; return ip; }
        if (json_status(js, r.body_len) == 3) { dns_why = 4; return 0; }      /* и через HTTPS: такого имени нет */
    }
#else
    (void)name;
#endif
    return 0;
}
static u32 http_resolve(const char *name) {                  /* обычный DNS, затем DNS через HTTPS */
    dns_via_doh = 0;
    u32 ip = net_dns(name);
    if (ip) return ip;
    if (http_abort && http_abort()) return 0;
    if (dns_why == 1 || dns_why == 2) return 0;
    ip = http_doh_lookup(name);
    if (ip) { dns_via_doh = 1; dns_why = 0; }
    return ip;
}

/* ---- Асинхронный (шаговый, без зависаний) HTTP/HTTPS-клиент ---- */
#define HA_IDLE      0
#define HA_DNS_ARP   1
#define HA_DNS_WAIT  2
#define HA_TCP_ARP   3
#define HA_TCP_SYN   4
#define HA_TLS_HS    5
#define HA_HTTP_TX   6
#define HA_HTTP_RX   7
#define HA_DONE      8
#define HA_ERR       9

#define HA_DNS_CACHE_SZ 16
static struct {
    char host[128];
    u32 ip;
    u32 ts;
} ha_dns_cache[HA_DNS_CACHE_SZ] XBSS;
static int ha_dns_cache_next;

static u32 ha_dns_cache_get(const char *host) {
    u32 now = ms_now();
    for (int i = 0; i < HA_DNS_CACHE_SZ; i++) {
        if (ha_dns_cache[i].ip && (now - ha_dns_cache[i].ts) < 120000u) {
            int k = 0;
            while (ha_dns_cache[i].host[k] && host[k] && h_lc(ha_dns_cache[i].host[k]) == h_lc(host[k])) k++;
            if (!ha_dns_cache[i].host[k] && !host[k]) return ha_dns_cache[i].ip;
        }
    }
    return 0;
}

static void ha_dns_cache_put(const char *host, u32 ip) {
    if (!host || !host[0] || !ip) return;
    int slot = -1;
    for (int i = 0; i < HA_DNS_CACHE_SZ; i++) {
        int k = 0;
        while (ha_dns_cache[i].host[k] && host[k] && h_lc(ha_dns_cache[i].host[k]) == h_lc(host[k])) k++;
        if (!ha_dns_cache[i].host[k] && !host[k]) { slot = i; break; }
    }
    if (slot < 0) { slot = ha_dns_cache_next; ha_dns_cache_next = (ha_dns_cache_next + 1) % HA_DNS_CACHE_SZ; }
    int k = 0;
    while (host[k] && k < 127) { ha_dns_cache[slot].host[k] = host[k]; k++; }
    ha_dns_cache[slot].host[k] = 0;
    ha_dns_cache[slot].ip = ip;
    ha_dns_cache[slot].ts = ms_now();
}

static struct {
    int st, err, https, port, hop;
    u32 ip, t0, t_start, t_last;
    int arp_try, tcp_try, dns_si, dns_ns, dns_try, dns_ql;
    int dns_nx, dns_err, dns_nodata, dns_silent, dns_noarp, dns_gwnoarp;
    u32 dns_srv[6];
    u8 dns_q[300];
    int in_doh, doh_k;
    u32 doh_ip;
    const char *save_accept;
    char cur_url[512], doh_target[512], host[128], path[512], req[1024];
    int req_len, last_len, hdr_end, clen, is_chunked, scan;
    /* Неблокирующая очередь отправки TCP (убирает любые 5-сек блокировки tcp_send в TLS!) */
    u8 tx_buf[2048];
    int tx_len, tx_off, tx_inflight, tx_try;
    u32 tx_seq0, tx_t0;
    struct hres *res;
} ha XBSS;

#ifdef HTTP_TLS
static int http_tls_send_nb(const u8 *d, int n) {
    if (n <= 0) return 0;
    if (ha.tx_len + n > (int)sizeof ha.tx_buf) {
        if (ha.tx_off > 0) {
            int rem = ha.tx_len - ha.tx_off;
            for (int i = 0; i < rem; i++) ha.tx_buf[i] = ha.tx_buf[ha.tx_off + i];
            ha.tx_len = rem; ha.tx_off = 0;
        }
        if (ha.tx_len + n > (int)sizeof ha.tx_buf) return -1;
    }
    for (int i = 0; i < n; i++) ha.tx_buf[ha.tx_len + i] = d[i];
    ha.tx_len += n;
    return 0;
}
#endif

/* 1 = очередь пуста, 0 = ещё ждём ACK, -1 = ошибка */
static int ha_tx_step(void) {
    if (ha.tx_off >= ha.tx_len) { ha.tx_len = ha.tx_off = ha.tx_inflight = 0; return 1; }
    if (tcp_rst || tcp_state == TCP_CLOSED) return -1;
    u32 now = ms_now();
    if (ha.tx_inflight == 0) {
        int n = ha.tx_len - ha.tx_off;
        if (n > 1400) n = 1400;
        ha.tx_seq0 = tcp_snd_nxt;
        tcp_emit(0x18, ha.tx_buf + ha.tx_off, n);
        tcp_snd_nxt = ha.tx_seq0 + (u32)n;
        ha.tx_inflight = n;
        ha.tx_try = 1;
        ha.tx_t0 = now;
    }
    net_poll();
    if (tcp_rst || tcp_state == TCP_CLOSED) return -1;
    if ((int)(tcp_snd_una - tcp_snd_nxt) >= 0) {
        ha.tx_off += ha.tx_inflight;
        ha.tx_inflight = 0;
        if (ha.tx_off >= ha.tx_len) { ha.tx_len = ha.tx_off = 0; return 1; }
        return 0;
    }
    if (now - ha.tx_t0 >= 1000u) {
        if (++ha.tx_try > 4) { tcp_state = TCP_CLOSED; return -1; }
        tcp_snd_nxt = ha.tx_seq0;
        tcp_emit(0x18, ha.tx_buf + ha.tx_off, ha.tx_inflight);
        tcp_snd_nxt = ha.tx_seq0 + (u32)ha.tx_inflight;
        ha.tx_t0 = now;
    }
    return 0;
}

static void http_async_stop(void) {
    if (ha.st != HA_IDLE && ha.st != HA_DONE && ha.st != HA_ERR) {
#ifdef HTTP_TLS
        tls_up = 0; tls_closed = 1;
#endif
        if (tcp_state == TCP_ESTAB) tcp_emit(0x11, 0, 0);
        tcp_state = TCP_CLOSED;
        if (ha.in_doh && ha.save_accept) http_accept = ha.save_accept;
    }
    ha.st = HA_IDLE; ha.in_doh = 0; ha.doh_ip = 0;
    ha.tx_len = ha.tx_off = ha.tx_inflight = 0;
}
static int ha_start_doh(int k);
static int ha_fail(int e) {
    if (ha.in_doh) {
        int nk = ha.doh_k + 1;
        if (nk < 2 && ha_start_doh(nk)) return HA_DNS_WAIT;
        if (ha.save_accept) http_accept = ha.save_accept;
        ha.in_doh = 0;
        e = HE_DNS;
    }
    ha.err = e; ha.st = HA_ERR; return e;
}
static int ha_begin_hop(const char *url, u32 known_ip) {
    struct hres *r = ha.res;
    r->status = 0; r->html = 0; r->body_off = r->body_len = r->truncated = 0; r->loc[0] = r->ctype[0] = 0;
#ifdef HTTP_TLS
    tls_err = TLSE_NONE; tls_alert = 0; tls_closed = 0; tls_up = 0;
    tls_plen = 0; tls_poverflow = 0; tls_rlen = 0; tls_rpos = 0;
#endif
    if (!http_buf || http_max <= 0) return ha_fail(HE_URL);
    if (http_parse_url(url, &ha.https, ha.host, sizeof ha.host, &ha.port, ha.path, sizeof ha.path) < 0) return ha_fail(HE_URL);
    if (ha.https && !http_raw) return ha_fail(HE_HTTPS);
#ifndef HTTP_TLS
    if (ha.https) return ha_fail(HE_HTTPS);
#endif
    if (!ha.in_doh) {
        int k = 0;
        while (url[k] && k < (int)sizeof(r->url) - 1) { r->url[k] = url[k]; k++; }
        r->url[k] = 0;
    }
    ha.tx_len = ha.tx_off = ha.tx_inflight = 0;
    u32 ip = known_ip;
    if (!ip) {
        if ((ha.host[0] == '1' && ha.host[1] == '2' && ha.host[2] == '7' && ha.host[3] == '.') ||
            (ci_prefix(ha.host, "localhost") && (ha.host[9] == 0 || ha.host[9] == '.'))) {
            ip = (ngw && ((nip >> 8) == 0x0A0002u)) ? ngw : 0x7F000001u;
        } else if (!net_parse_ip(ha.host, &ip)) {
            ip = ha_dns_cache_get(ha.host);
        }
    }
    if (ip) {
        ha.ip = ip; ha.arp_try = 0; ha.st = HA_TCP_ARP;
        return 1;
    }
    ha.dns_ql = dns_build(ha.host, ha.dns_q);
    dns_why = 1; dns_used = 0; dns_rcode = -1;
    if (!ha.dns_ql) { dns_why = 4; return ha_fail(HE_DNS); }
    u32 cand[6] = {
        ndns, ngw,
        ((nip >> 8) == 0x0A0002u) ? 0x0A000203u : 0,
        ((ndns || ngw) && ngw) ? 0x4D580808u : 0,
        ((ndns || ngw) && ngw) ? 0x08080808u : 0,
        ((ndns || ngw) && ngw) ? 0x01010101u : 0
    };
    ha.dns_ns = 0;
    for (int c = 0; c < 6; c++) {
        int dup = 0;
        for (int k = 0; k < ha.dns_ns; k++) if (ha.dns_srv[k] == cand[c]) dup = 1;
        if (cand[c] && !dup) ha.dns_srv[ha.dns_ns++] = cand[c];
    }
    ha.dns_si = 0; ha.dns_try = 0; ha.arp_try = 0;
    ha.dns_nx = ha.dns_err = ha.dns_nodata = ha.dns_silent = ha.dns_noarp = ha.dns_gwnoarp = 0;
    ha.st = HA_DNS_ARP;
    return 1;
}
static int ha_start_doh(int k) {
#ifdef HTTP_TLS
    static const char *base[2] = { "https://8.8.8.8/resolve?type=A&name=", "https://1.1.1.1/dns-query?type=A&name=" };
    static const char *acc[2] = { "application/json", "application/dns-json" };
    if (!http_doh_on || !http_raw || h_len(ha.host) > 200 || k >= 2) return 0;
    if (!ha.in_doh) {
        int i = 0;
        while (ha.cur_url[i] && i < 255) { ha.doh_target[i] = ha.cur_url[i]; i++; }
        ha.doh_target[i] = 0;
        ha.save_accept = http_accept;
        ha.in_doh = 1;
    }
    ha.doh_k = k;
    http_accept = acc[k];
    char u[300]; int n = 0; u[0] = 0;
    h_apnd(u, &n, sizeof u, base[k]); h_apnd(u, &n, sizeof u, ha.host);
    return ha_begin_hop(u, 0) > 0;
#else
    (void)k; return 0;
#endif
}
static int http_async_start(const char *url, struct hres *r) {
    http_async_stop();
    http_aborted = 0;
    ha.res = r; ha.hop = 0; ha.err = 0; ha.in_doh = 0; ha.doh_ip = 0;
    ha.cur_url[0] = 0; r->url[0] = 0;
    if (!url || !url[0]) return ha_fail(HE_URL);
    int k = 0;
    if (!ci_prefix(url, "http://") && !ci_prefix(url, "https://")) {
        for (int i = 0; url[i]; i++) if (url[i] == ':' && url[i + 1] == '/' && url[i + 2] == '/') return ha_fail(HE_URL);
        h_apnd(ha.cur_url, &k, sizeof ha.cur_url, "http://");
    }
    if (k + h_len(url) >= (int)sizeof ha.cur_url) return ha_fail(HE_URL);
    h_apnd(ha.cur_url, &k, sizeof ha.cur_url, url);
    return ha_begin_hop(ha.cur_url, 0);
}
/* шаг <= 8 мс; возвращает >0 (в процессе), 0 (готово), <0 (ошибка HE_*) */
static int http_async_step(void) {
    if (ha.st == HA_IDLE) return 0;
    if (ha.st == HA_DONE) return 0;
    if (ha.st == HA_ERR) return ha.err;
    u32 slice_t0 = ms_now();
    for (;;) {
        if (ha.tx_len > ha.tx_off) {
            int txr = ha_tx_step();
            if (txr < 0) return ha_fail(HE_SEND);
            if (txr == 0) {
                if (ms_now() - slice_t0 >= 6) break;
                continue;
            }
        }
        if (ha.st == HA_DNS_ARP) {
            while (ha.dns_si < ha.dns_ns && ha.dns_gwnoarp && (ha.dns_srv[ha.dns_si] & nmask) != (nip & nmask)) ha.dns_si++;
            if (ha.dns_si >= ha.dns_ns) {
                dns_why = ha.dns_nodata ? 5 : ha.dns_nx ? 4 : ha.dns_err ? 6 : ha.dns_silent ? 3 : ha.dns_noarp ? 2 : 1;
                if (!ha.in_doh && dns_why != 1 && dns_why != 2 && ha_start_doh(0)) continue;
                return ha_fail(HE_DNS);
            }
            u32 srv = ha.dns_srv[ha.dns_si];
            dns_used = srv;
            const u8 *m = 0;
            int ar = net_arp_step(srv, &ha.arp_try, &ha.t0, &m);
            if (ar < 0) {
                ha.dns_noarp = 1;
                if (ngw && (srv == ngw || (srv & nmask) != (nip & nmask))) ha.dns_gwnoarp = 1;
                ha.dns_si++; ha.arp_try = 0;
                continue;
            }
            if (ar > 0) {
                dns_done = 0; dns_ip = 0;
                udp_send(m, nip, srv, dns_port, 53, ha.dns_q, ha.dns_ql);
                ha.dns_try = 1; ha.t0 = ms_now(); ha.st = HA_DNS_WAIT;
            }
        } else if (ha.st == HA_DNS_WAIT) {
            net_poll();
            if (dns_done == 1) {
                dns_why = 0; ha.ip = dns_ip; ha_dns_cache_put(ha.host, dns_ip); ha.arp_try = 0; ha.st = HA_TCP_ARP;
                continue;
            }
            if (dns_done == 2) {
                if (dns_rcode == 3) ha.dns_nx = 1; else if (dns_rcode > 0) ha.dns_err = 1; else ha.dns_nodata = 1;
                ha.dns_si++; ha.arp_try = 0; ha.st = HA_DNS_ARP;
                continue;
            }
            if (ms_now() - ha.t0 >= 700) {
                if (ha.dns_try < (ha.dns_si < 2 ? 2 : 1)) {
                    const u8 *m = arp_find(((ha.dns_srv[ha.dns_si] & nmask) == (nip & nmask)) ? ha.dns_srv[ha.dns_si] : ngw);
                    if (m) udp_send(m, nip, ha.dns_srv[ha.dns_si], dns_port, 53, ha.dns_q, ha.dns_ql);
                    ha.dns_try++; ha.t0 = ms_now();
                } else {
                    ha.dns_silent = 1; ha.dns_si++; ha.arp_try = 0; ha.st = HA_DNS_ARP;
                    continue;
                }
            }
        } else if (ha.st == HA_TCP_ARP) {
            const u8 *m = 0;
            int ar = net_arp_step(ha.ip, &ha.arp_try, &ha.t0, &m);
            if (ar < 0) return ha_fail(HE_CONNECT);
            if (ar > 0) {
                tcp_buf = ha.https ? http_raw : http_buf; tcp_bmax = ha.https ? http_rawmax : http_max;
                tcp_connect_nb_init(ha.ip, (u16)ha.port, m);
                ha.tcp_try = 0; ha.st = HA_TCP_SYN;
                continue;
            }
        } else if (ha.st == HA_TCP_SYN) {
            int cr = tcp_connect_nb_step(&ha.tcp_try, &ha.t0, 3, 1200);
            if (cr < 0) return ha_fail(HE_CONNECT);
            if (cr > 0) {
#ifdef HTTP_TLS
                if (ha.https) {
                    tls_raw = tcp_buf; tls_rlen = 0; tls_rpos = 0;
                    tls_plain = http_buf; tls_pmax = http_max;
                    tls_pump = http_tls_pump; tls_send_raw = http_tls_send_nb; tls_dead = http_tls_dead; tls_ms = ms_now; tls_rand = http_rand;
                    if (tls_hs_begin(ha.host) < 0) { tcp_state = TCP_CLOSED; return ha_fail(HE_TLS); }
                    ha.st = HA_TLS_HS;
                    return HA_TLS_HS;
                }
#endif
                ha.req_len = http_build_req(ha.req, sizeof ha.req, ha.host, ha.port, ha.https, ha.path);
                ha.tcp_try = 0; ha.st = HA_HTTP_TX;
                continue;
            }
        } else if (ha.st == HA_TLS_HS) {
#ifdef HTTP_TLS
            int tr = tls_hs_step();
            if (tr < 0) { tcp_state = TCP_CLOSED; return ha_fail(http_aborted ? HE_ABORT : HE_TLS); }
            if (tr > 0) {
                ha.req_len = http_build_req(ha.req, sizeof ha.req, ha.host, ha.port, ha.https, ha.path);
                if (tls_send((const u8 *)ha.req, ha.req_len) < 0) { tcp_state = TCP_CLOSED; return ha_fail(HE_SEND); }
                ha.t_start = ha.t_last = ms_now();
                ha.last_len = 0; ha.hdr_end = -1; ha.clen = -1; ha.is_chunked = 0; ha.scan = 0;
                ha.st = HA_HTTP_RX;
                return HA_HTTP_RX;
            }
#else
            return ha_fail(HE_HTTPS);
#endif
        } else if (ha.st == HA_HTTP_TX) {
            u32 now = ms_now();
            if (ha.tcp_try == 0 || now - ha.t0 >= 1000) {
                if (ha.tcp_try >= 4) { tcp_state = TCP_CLOSED; return ha_fail(HE_SEND); }
                u32 seq0 = tcp_snd_una;
                tcp_snd_nxt = seq0;
                tcp_emit(0x18, (const u8 *)ha.req, ha.req_len);
                tcp_snd_nxt = seq0 + (u32)ha.req_len;
                ha.t0 = now; ha.tcp_try++;
            }
            net_poll();
            if (tcp_rst || tcp_state == TCP_CLOSED) return ha_fail(HE_SEND);
            if ((int)(tcp_snd_una - tcp_snd_nxt) >= 0) {
                ha.t_start = ha.t_last = ms_now();
                ha.last_len = 0; ha.hdr_end = -1; ha.clen = -1; ha.is_chunked = 0; ha.scan = 0;
                ha.st = HA_HTTP_RX;
                continue;
            }
        } else if (ha.st == HA_HTTP_RX) {
            net_poll();
#ifdef HTTP_TLS
            if (ha.https) {
                tls_rlen = tcp_blen;
                tls_process_n(2);
                if (tls_rpos > 0) {
                    int rem = tcp_blen - tls_rpos;
                    if (rem < 0) rem = 0;
                    for (int i = 0; i < rem; i++) tcp_buf[i] = tcp_buf[tls_rpos + i];
                    tcp_blen = rem; tls_rpos = 0; tls_rlen = rem;
                }
            }
#endif
            int rl = ha.https ? http_tls_len() : tcp_blen;
            if (rl != ha.last_len) { ha.last_len = rl; ha.t_last = ms_now(); }
            if (ha.hdr_end < 0) {
                ha.hdr_end = http_find_hdr_end(http_buf, rl, ha.scan);
                ha.scan = rl > 3 ? rl - 3 : 0;
                if (ha.hdr_end >= 0) http_parse_hdr_meta(ha.hdr_end, &ha.clen, &ha.is_chunked);
            }
            u32 now = ms_now();
            if (http_rx_done(ha.https, ha.hdr_end, ha.clen, ha.is_chunked, rl) || now - ha.t_last > 8000 || now - ha.t_start > 120000) {
#ifdef HTTP_TLS
                tls_up = 0; tls_closed = 1;
#endif
                if (tcp_state == TCP_ESTAB) tcp_emit(0x11, 0, 0);
                tcp_state = TCP_CLOSED;
                ha.tx_len = ha.tx_off = ha.tx_inflight = 0;
                int e = http_finish_resp(ha.res, ha.https, ha.hdr_end, ha.clen);
                if (ha.in_doh) {
                    static const u32 who[2] = { 0x08080808u, 0x01010101u };
                    http_accept = ha.save_accept;
                    if (e == 0 && ha.res->status == 200 && ha.res->body_len > 0) {
                        const char *js = (const char *)http_buf + ha.res->body_off;
                        u32 ip = json_first_ipv4(js, ha.res->body_len);
                        if (ip) {
                            dns_used = who[ha.doh_k]; dns_via_doh = 1; dns_why = 0;
                            ha.in_doh = 0;
                            return ha_begin_hop(ha.doh_target, ip);
                        }
                        if (json_status(js, ha.res->body_len) == 3) { dns_why = 4; ha.in_doh = 0; return ha_fail(HE_DNS); }
                    }
                    if (ha_start_doh(ha.doh_k + 1)) return HA_DNS_WAIT;
                    ha.in_doh = 0;
                    return ha_fail(HE_DNS);
                }
                if (e < 0) return ha_fail(e);
                if (ha.res->status >= 300 && ha.res->status < 400 && ha.res->loc[0]) {
                    char nx[512];
                    if (url_resolve(ha.cur_url, ha.res->loc, nx, sizeof nx) < 0) return ha_fail(HE_URL);
                    int same = 1;
                    for (int k = 0; ha.cur_url[k] || nx[k]; k++) if (ha.cur_url[k] != nx[k]) { same = 0; break; }
                    if (same) return ha_fail(HE_LOOP);
                    if (++ha.hop >= 6) return ha_fail(HE_LOOP);
                    for (int k = 0; nx[k]; k++) ha.cur_url[k] = nx[k];
                    ha.cur_url[h_len(nx)] = 0;
                    return ha_begin_hop(ha.cur_url, 0);
                }
                ha.st = HA_DONE;
                return 0;
            }
        }
        if (ms_now() - slice_t0 >= 8) break;
    }
    return ha.st;
}
static const char *http_async_phase(void) {
    switch (ha.st) {
        case HA_DNS_ARP: case HA_DNS_WAIT: return "dns";
        case HA_TCP_ARP: case HA_TCP_SYN: return "tcp";
        case HA_TLS_HS: return "tls";
        case HA_HTTP_TX: case HA_HTTP_RX: return "http";
        case HA_DONE: return "done";
        case HA_ERR: return "error";
        default: return "idle";
    }
}
#endif
