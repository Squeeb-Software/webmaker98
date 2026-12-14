// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
#include "imageio.h"

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <webp/demux.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <unordered_map>

namespace wm {

static bool readFile(const std::string& path, std::string& out, std::string* err) {
    gchar* data = nullptr;
    gsize len = 0;
    GError* e = nullptr;
    if (!g_file_get_contents(path.c_str(), &data, &len, &e)) {
        if (err) *err = e ? e->message : "can't read the file";
        if (e) g_error_free(e);
        return false;
    }
    out.assign(data, len);
    g_free(data);
    return true;
}

static void setErr(std::string* err, const std::string& msg) {
    if (err) *err = msg;
}

// ------------------------------------------------------------------ GdkPixbuf bridges
static Image fromPixbuf(GdkPixbuf* pb) {
    int w = gdk_pixbuf_get_width(pb), h = gdk_pixbuf_get_height(pb);
    int nc = gdk_pixbuf_get_n_channels(pb), stride = gdk_pixbuf_get_rowstride(pb);
    bool alpha = gdk_pixbuf_get_has_alpha(pb);
    const guchar* src = gdk_pixbuf_read_pixels(pb);
    Image out(Mode::RGBA, w, h);
    for (int y = 0; y < h; y++) {
        const guchar* row = src + (size_t)y * stride;
        uint8_t* d = out.p(0, y);
        for (int x = 0; x < w; x++) {
            const guchar* s = row + x * nc;
            d[0] = s[0];
            d[1] = s[1];
            d[2] = s[2];
            d[3] = alpha ? s[3] : 255;
            d += 4;
        }
    }
    return out;
}

static GdkPixbuf* toPixbuf(const Image& im0, bool keepAlpha) {
    Image im = im0.mode == Mode::L ? im0.convert(Mode::RGB) : im0;
    GdkPixbuf* pb = gdk_pixbuf_new(GDK_COLORSPACE_RGB, keepAlpha, 8, std::max(1, im.w), std::max(1, im.h));
    int nc = gdk_pixbuf_get_n_channels(pb), stride = gdk_pixbuf_get_rowstride(pb);
    guchar* dst = gdk_pixbuf_get_pixels(pb);
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            const uint8_t* s = im.p(x, y);
            guchar* d = dst + (size_t)y * stride + x * nc;
            d[0] = s[0];
            d[1] = s[1];
            d[2] = s[2];
            if (keepAlpha) d[3] = s[3];
        }
    return pb;
}

static bool pixbufFromData(const std::string& data, GdkPixbuf** out, GdkPixbufAnimation** anim, std::string* err) {
    GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
    GError* e = nullptr;
    bool ok = gdk_pixbuf_loader_write(loader, (const guchar*)data.data(), data.size(), &e);
    if (ok) ok = gdk_pixbuf_loader_close(loader, &e);
    else
        gdk_pixbuf_loader_close(loader, nullptr);
    if (ok) {
        GdkPixbuf* pb = gdk_pixbuf_loader_get_pixbuf(loader);
        if (pb && out) *out = (GdkPixbuf*)g_object_ref(pb);
        GdkPixbufAnimation* a = gdk_pixbuf_loader_get_animation(loader);
        if (a && anim) *anim = (GdkPixbufAnimation*)g_object_ref(a);
        ok = pb != nullptr;
    }
    if (!ok) setErr(err, e ? e->message : "cannot identify image file");
    if (e) g_error_free(e);
    g_object_unref(loader);
    return ok;
}

// ------------------------------------------------------------------ GIF
namespace {
struct Reader {
    const uint8_t* p;
    size_t n, i = 0;
    bool ok() const { return i <= n; }
    int u8() { return i < n ? p[i++] : (i++, 0); }
    int u16() {
        int a = u8();
        return a | (u8() << 8);
    }
    bool has(size_t k) const { return i + k <= n; }
};

bool lzwDecode(const std::string& data, int minCode, std::vector<uint8_t>& out, size_t want) {
    if (minCode < 2 || minCode > 11) minCode = std::clamp(minCode, 2, 11);
    int clear = 1 << minCode, eoi = clear + 1;
    int codeSize = minCode + 1, next = eoi + 1;
    std::vector<uint16_t> prefix(4096);
    std::vector<uint8_t> suffix(4096), stack(4097);
    for (int c = 0; c < clear; c++) {
        prefix[c] = 0xffff;
        suffix[c] = (uint8_t)c;
    }
    int old = -1;
    uint8_t first = 0;
    uint32_t bits = 0;
    int nbits = 0;
    size_t pos = 0;
    out.clear();
    out.reserve(want);
    while (out.size() < want) {
        while (nbits < codeSize) {
            if (pos >= data.size()) return !out.empty();
            bits |= (uint32_t)(uint8_t)data[pos++] << nbits;
            nbits += 8;
        }
        int code = bits & ((1 << codeSize) - 1);
        bits >>= codeSize;
        nbits -= codeSize;
        if (code == clear) {
            codeSize = minCode + 1;
            next = eoi + 1;
            old = -1;
            continue;
        }
        if (code == eoi) break;
        if (old < 0) {
            if (code >= clear) return !out.empty();
            out.push_back((uint8_t)code);
            first = (uint8_t)code;
            old = code;
            continue;
        }
        int in = code, sp = 0;
        if (code >= next) {
            if (code > next) return !out.empty();
            stack[sp++] = first;
            code = old;
        }
        while (code >= clear) {
            if (sp >= 4096) return !out.empty();
            stack[sp++] = suffix[code];
            code = prefix[code];
        }
        first = suffix[code];
        stack[sp++] = first;
        while (sp) out.push_back(stack[--sp]);
        if (next < 4096) {
            prefix[next] = (uint16_t)old;
            suffix[next] = first;
            next++;
            if (next == (1 << codeSize) && codeSize < 12) codeSize++;
        }
        old = in;
    }
    if (out.size() > want) out.resize(want);
    return true;
}

bool decodeGif(const std::string& data, Frames& out, std::string* err, int maxFrames) {
    Reader r{(const uint8_t*)data.data(), data.size()};
    if (data.size() < 13 || (data.compare(0, 6, "GIF87a") != 0 && data.compare(0, 6, "GIF89a") != 0)) {
        setErr(err, "not a GIF file");
        return false;
    }
    r.i = 6;
    int W = r.u16(), H = r.u16(), flags = r.u8(), bgIndex = r.u8();
    r.u8();
    std::vector<RGBA> global;
    if (flags & 0x80) {
        int n = 2 << (flags & 7);
        for (int k = 0; k < n; k++) {
            int cr = r.u8(), cg = r.u8(), cb = r.u8();
            global.push_back(rgb(cr, cg, cb));
        }
    }
    if (W <= 0 || H <= 0) {
        setErr(err, "bad GIF size");
        return false;
    }
    out.w = W;
    out.h = H;
    int gceDisposal = 0, gceDelay = -1, gceTransp = -1;
    bool sawGce = false;
    int fileTransp = -1;  // Pillow's info["transparency"] from the first frame
    Image canvas;
    Image previous;  // for disposal 3
    int prevDisposal = 0, px0 = 0, py0 = 0, px1 = 0, py1 = 0, prevTransp = -1;
    std::vector<RGBA> prevPal;
    int frameNo = 0;
    while (r.has(1)) {
        int b = r.u8();
        if (b == 0x3B) break;
        if (b == 0x21) {
            int label = r.u8();
            if (label == 0xF9) {
                int len = r.u8();
                size_t start = r.i;
                if (len >= 4) {
                    int pf = r.u8();
                    int delay = r.u16();
                    int ti = r.u8();
                    gceDisposal = (pf >> 2) & 7;
                    gceDelay = delay * 10;
                    gceTransp = (pf & 1) ? ti : -1;
                    sawGce = true;
                }
                r.i = start + len;
            }
            // skip (remaining) sub-blocks
            while (r.has(1)) {
                int len = r.u8();
                if (!len) break;
                r.i += len;
            }
            continue;
        }
        if (b != 0x2C) break;  // junk: stop like a lenient decoder
        int fx = r.u16(), fy = r.u16(), fw = r.u16(), fh = r.u16(), ff = r.u8();
        std::vector<RGBA> pal = global;
        if (ff & 0x80) {
            pal.clear();
            int n = 2 << (ff & 7);
            for (int k = 0; k < n; k++) {
                int cr = r.u8(), cg = r.u8(), cb = r.u8();
                pal.push_back(rgb(cr, cg, cb));
            }
        }
        bool interlaced = ff & 0x40;
        int minCode = r.u8();
        std::string lzw;
        while (r.has(1)) {
            int len = r.u8();
            if (!len) break;
            if (!r.has(len)) {
                lzw.append((const char*)r.p + r.i, r.n - r.i);
                r.i = r.n;
                break;
            }
            lzw.append((const char*)r.p + r.i, len);
            r.i += len;
        }
        std::vector<uint8_t> idx;
        size_t want = (size_t)fw * fh;
        if (!lzwDecode(lzw, minCode, idx, want) && frameNo == 0) {
            setErr(err, "broken GIF data");
            return false;
        }
        idx.resize(want, 0);
        if (interlaced && fh > 0) {
            std::vector<uint8_t> fixed(want);
            int row = 0;
            static const int starts[4] = {0, 4, 2, 1}, steps[4] = {8, 8, 4, 2};
            for (int pass = 0; pass < 4; pass++)
                for (int y = starts[pass]; y < fh; y += steps[pass]) {
                    memcpy(&fixed[(size_t)y * fw], &idx[(size_t)row * fw], fw);
                    row++;
                }
            idx.swap(fixed);
        }
        if (frameNo == 0) {
            out.duration = (sawGce && gceDelay > 0) ? gceDelay : 100;
            fileTransp = gceTransp;
            RGBA fill = rgb(0, 0, 0, 0);
            if (gceTransp < 0 && bgIndex < (int)pal.size()) fill = pal[bgIndex];
            if (gceTransp >= 0 && gceTransp < (int)pal.size()) {
                fill = pal[gceTransp];
                fill.a = 0;
            }
            canvas = Image(Mode::RGBA, W, H, fill);
        } else {
            // dispose of the previous frame
            if (prevDisposal == 2) {
                int t = fileTransp >= 0 ? fileTransp : prevTransp;
                RGBA fill;
                if (t >= 0) {
                    fill = t < (int)prevPal.size() ? prevPal[t] : rgb(0, 0, 0);
                    fill.a = 0;
                } else {
                    fill = bgIndex < (int)global.size() ? global[bgIndex] : rgb(0, 0, 0);
                }
                canvas.pasteColor(fill, px0, py0, px1, py1);
            } else if (prevDisposal == 3 && previous.valid()) {
                canvas = previous;
            }
        }
        if (gceDisposal == 3) previous = canvas;
        for (int y = 0; y < fh; y++) {
            int cy = fy + y;
            if (cy < 0 || cy >= H) continue;
            for (int x = 0; x < fw; x++) {
                int cx = fx + x;
                if (cx < 0 || cx >= W) continue;
                int v = idx[(size_t)y * fw + x];
                if (v == gceTransp) continue;
                RGBA c = v < (int)pal.size() ? pal[v] : rgb(0, 0, 0);
                canvas.put(cx, cy, c);
            }
        }
        out.frames.push_back(canvas);
        prevDisposal = gceDisposal;
        prevTransp = gceTransp;
        prevPal = pal;
        px0 = std::max(0, fx);
        py0 = std::max(0, fy);
        px1 = std::min(W, fx + fw);
        py1 = std::min(H, fy + fh);
        gceDisposal = 0;
        gceDelay = -1;
        gceTransp = -1;
        sawGce = false;
        frameNo++;
        if ((int)out.frames.size() >= maxFrames) break;
    }
    if (out.frames.empty()) {
        setErr(err, "GIF file has no pictures");
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ APNG (split into plain PNGs)
uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
void put32(std::string& s, uint32_t v) {
    s += (char)(v >> 24);
    s += (char)(v >> 16);
    s += (char)(v >> 8);
    s += (char)v;
}
void chunk(std::string& s, const char* type, const std::string& body) {
    put32(s, (uint32_t)body.size());
    std::string tb = std::string(type, 4) + body;
    s += tb;
    uint32_t crc = 0;
    // CRC-32 (PNG polynomial)
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t n = 0; n < 256; n++) {
            uint32_t c = n;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xedb88320U ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        init = true;
    }
    uint32_t c = 0xffffffffU;
    for (unsigned char ch : tb) c = table[(c ^ ch) & 0xff] ^ (c >> 8);
    crc = c ^ 0xffffffffU;
    put32(s, (uint32_t)crc);
}

bool decodeApng(const std::string& data, Frames& out, std::string* err, int maxFrames) {
    const uint8_t* p = (const uint8_t*)data.data();
    size_t n = data.size(), i = 8;
    std::string ihdr, shared;
    struct Fc {
        uint32_t w, h, x, y;
        int delayNum, delayDen, dispose, blend;
        std::string idat;
        bool isDefault = false;
    };
    std::vector<Fc> frames;
    std::string defaultIdat;
    bool fcBeforeIdat = false, seenIdat = false;
    Fc* cur = nullptr;
    while (i + 8 <= n) {
        uint32_t len = be32(p + i);
        std::string type((const char*)p + i + 4, 4);
        if (i + 12 + len > n) break;
        std::string body((const char*)p + i + 8, len);
        i += 12 + len;
        if (type == "IHDR") {
            ihdr = body;
        } else if (type == "fcTL" && len >= 26) {
            const uint8_t* b = (const uint8_t*)body.data();
            Fc f;
            f.w = be32(b + 4);
            f.h = be32(b + 8);
            f.x = be32(b + 12);
            f.y = be32(b + 16);
            f.delayNum = b[20] << 8 | b[21];
            f.delayDen = b[22] << 8 | b[23];
            f.dispose = b[24];
            f.blend = b[25];
            if (!seenIdat) fcBeforeIdat = true;
            frames.push_back(f);
            cur = &frames.back();
        } else if (type == "IDAT") {
            seenIdat = true;
            defaultIdat += body;
            if (fcBeforeIdat && cur) cur->idat += body;
        } else if (type == "fdAT" && len >= 4) {
            if (cur) cur->idat += body.substr(4);
        } else if (type == "IEND") {
            break;
        } else if (type == "PLTE" || type == "tRNS" || type == "gAMA" || type == "cHRM" || type == "sRGB" ||
                   type == "iCCP" || type == "sBIT") {
            if (!seenIdat) {
                std::string c;
                chunk(c, type.c_str(), body);
                shared += c;
            }
        }
    }
    if (ihdr.size() < 13) {
        setErr(err, "broken PNG");
        return false;
    }
    uint32_t W = be32((const uint8_t*)ihdr.data()), H = be32((const uint8_t*)ihdr.data() + 4);
    out.w = (int)W;
    out.h = (int)H;
    auto decodePart = [&](uint32_t w, uint32_t h, const std::string& idat, Image& im) {
        std::string png("\x89PNG\r\n\x1a\n", 8);
        std::string hd = ihdr;
        hd[0] = (char)(w >> 24);
        hd[1] = (char)(w >> 16);
        hd[2] = (char)(w >> 8);
        hd[3] = (char)w;
        hd[4] = (char)(h >> 24);
        hd[5] = (char)(h >> 16);
        hd[6] = (char)(h >> 8);
        hd[7] = (char)h;
        chunk(png, "IHDR", hd);
        png += shared;
        chunk(png, "IDAT", idat);
        chunk(png, "IEND", "");
        GdkPixbuf* pb = nullptr;
        if (!pixbufFromData(png, &pb, nullptr, nullptr) || !pb) return false;
        im = fromPixbuf(pb);
        g_object_unref(pb);
        return true;
    };
    Image canvas(Mode::RGBA, (int)W, (int)H);
    if (!fcBeforeIdat) {  // the default image isn't part of the animation; Pillow still shows it first
        Image im;
        if (decodePart(W, H, defaultIdat, im)) out.frames.push_back(im);
    }
    bool first = true;
    for (auto& f : frames) {
        if ((int)out.frames.size() >= maxFrames) break;
        Image part;
        if (!decodePart(f.w, f.h, f.idat, part)) break;
        if (first) {
            int dn = f.delayDen ? f.delayDen : 100;
            int ms = (int)std::lround(f.delayNum * 1000.0 / dn);
            if (out.frames.empty()) out.duration = ms > 0 ? ms : 100;
        }
        Image before = canvas;
        if (f.blend == 0) {
            Image clear(Mode::RGBA, (int)f.w, (int)f.h);
            canvas.paste(clear, (int)f.x, (int)f.y);
            canvas.paste(part, (int)f.x, (int)f.y);
        } else {
            canvas.alphaComposite(part, (int)f.x, (int)f.y);
        }
        out.frames.push_back(canvas);
        int dispose = f.dispose;
        if (first && dispose == 2) dispose = 1;
        if (dispose == 1)
            canvas.pasteColor(rgb(0, 0, 0, 0), (int)f.x, (int)f.y, (int)(f.x + f.w), (int)(f.y + f.h));
        else if (dispose == 2)
            canvas = before;
        first = false;
    }
    if (out.frames.empty()) {
        setErr(err, "broken PNG");
        return false;
    }
    return true;
}

bool isApng(const std::string& data) {
    if (data.size() < 8 || data.compare(0, 8, std::string("\x89PNG\r\n\x1a\n", 8)) != 0) return false;
    size_t i = 8;
    const uint8_t* p = (const uint8_t*)data.data();
    while (i + 8 <= data.size()) {
        uint32_t len = be32(p + i);
        if (data.compare(i + 4, 4, "acTL") == 0) return true;
        if (data.compare(i + 4, 4, "IDAT") == 0) return false;
        i += 12 + (size_t)len;
    }
    return false;
}

// ------------------------------------------------------------------ WebP
bool decodeWebp(const std::string& data, Frames& out, std::string* err, int maxFrames) {
    WebPData wd{(const uint8_t*)data.data(), data.size()};
    WebPAnimDecoderOptions opt;
    WebPAnimDecoderOptionsInit(&opt);
    opt.color_mode = MODE_RGBA;
    opt.use_threads = 0;
    WebPAnimDecoder* dec = WebPAnimDecoderNew(&wd, &opt);
    if (!dec) {
        setErr(err, "broken WebP");
        return false;
    }
    WebPAnimInfo info;
    WebPAnimDecoderGetInfo(dec, &info);
    out.w = (int)info.canvas_width;
    out.h = (int)info.canvas_height;
    int prevTs = 0;
    while (WebPAnimDecoderHasMoreFrames(dec) && (int)out.frames.size() < maxFrames) {
        uint8_t* buf = nullptr;
        int ts = 0;
        if (!WebPAnimDecoderGetNext(dec, &buf, &ts)) break;
        Image im(Mode::RGBA, out.w, out.h);
        memcpy(im.px.data(), buf, im.px.size());
        if (out.frames.empty()) out.duration = ts - prevTs > 0 ? ts - prevTs : 100;
        prevTs = ts;
        out.frames.push_back(std::move(im));
    }
    WebPAnimDecoderDelete(dec);
    if (out.frames.empty()) {
        setErr(err, "broken WebP");
        return false;
    }
    return true;
}
}  // namespace

bool loadFramesFromData(const std::string& data, Frames& out, std::string* err, int maxFrames) {
    out = Frames();
    maxFrames = std::max(1, maxFrames);
    if (data.size() >= 6 && (data.compare(0, 6, "GIF87a") == 0 || data.compare(0, 6, "GIF89a") == 0))
        return decodeGif(data, out, err, maxFrames);
    if (isApng(data) && decodeApng(data, out, nullptr, maxFrames)) return true;
    if (data.size() >= 12 && data.compare(0, 4, "RIFF") == 0 && data.compare(8, 4, "WEBP") == 0) {
        Frames tmp;
        if (decodeWebp(data, tmp, err, maxFrames)) {
            out = std::move(tmp);
            return true;
        }
    }
    GdkPixbuf* pb = nullptr;
    if (!pixbufFromData(data, &pb, nullptr, err)) {
        if (err && err->empty()) *err = "cannot identify image file";
        return false;
    }
    out.frames.push_back(fromPixbuf(pb));
    out.w = out.frames[0].w;
    out.h = out.frames[0].h;
    g_object_unref(pb);
    return true;
}

bool loadFrames(const std::string& path, Frames& out, std::string* err, int maxFrames) {
    std::string data;
    if (!readFile(path, data, err)) return false;
    return loadFramesFromData(data, out, err, maxFrames);
}

bool loadImage(const std::string& path, Image& out, std::string* err) {
    Frames f;
    if (!loadFrames(path, f, err, 1)) return false;
    out = std::move(f.frames[0]);
    return true;
}

bool imageSize(const std::string& path, int& w, int& h) {
    std::string data;
    if (!readFile(path, data, nullptr)) return false;
    if (data.size() >= 10 && (data.compare(0, 6, "GIF87a") == 0 || data.compare(0, 6, "GIF89a") == 0)) {
        w = (uint8_t)data[6] | (uint8_t)data[7] << 8;
        h = (uint8_t)data[8] | (uint8_t)data[9] << 8;
        return w > 0 && h > 0;
    }
    if (data.size() >= 24 && data.compare(0, 8, std::string("\x89PNG\r\n\x1a\n", 8)) == 0 &&
        data.compare(12, 4, "IHDR") == 0) {
        w = (int)be32((const uint8_t*)data.data() + 16);
        h = (int)be32((const uint8_t*)data.data() + 20);
        return w > 0 && h > 0;
    }
    int fw = 0, fh = 0;
    GdkPixbufFormat* fmt = gdk_pixbuf_get_file_info(path.c_str(), &fw, &fh);
    if (fmt && fw > 0 && fh > 0) {
        w = fw;
        h = fh;
        return true;
    }
    Frames f;
    if (!loadFramesFromData(data, f, nullptr, 1)) return false;
    w = f.w;
    h = f.h;
    return true;
}

// ------------------------------------------------------------------ saving
bool savePng(const Image& im, const std::string& path, std::string* err) {
    GdkPixbuf* pb = toPixbuf(im, im.mode == Mode::RGBA);
    GError* e = nullptr;
    bool ok = gdk_pixbuf_save(pb, path.c_str(), "png", &e, nullptr);
    if (!ok) setErr(err, e ? e->message : "can't write the PNG");
    if (e) g_error_free(e);
    g_object_unref(pb);
    return ok;
}

Image jpegRoundTrip(const Image& im, int quality) {
    GdkPixbuf* pb = toPixbuf(im.mode == Mode::RGB ? im : im.convert(Mode::RGB), false);
    gchar* buf = nullptr;
    gsize len = 0;
    std::string q = std::to_string(std::clamp(quality, 1, 100));
    Image out = im.convert(Mode::RGB);
    if (gdk_pixbuf_save_to_buffer(pb, &buf, &len, "jpeg", nullptr, "quality", q.c_str(), nullptr)) {
        GdkPixbuf* back = nullptr;
        if (pixbufFromData(std::string(buf, len), &back, nullptr, nullptr) && back) {
            out = fromPixbuf(back).convert(Mode::RGB);
            g_object_unref(back);
        }
        g_free(buf);
    }
    g_object_unref(pb);
    return out;
}

namespace {
const int TRANSPARENT_BELOW = 100;  // alpha under this becomes the GIF's see-through colour

struct Palette {
    std::vector<RGBA> colors;
    bool transparent = false;  // index colors.size() is the clear one
};

uint32_t key(const uint8_t* s) { return (uint32_t)s[0] << 16 | (uint32_t)s[1] << 8 | s[2]; }

// Median cut down to `limit` colours, weighting by pixel counts.
std::vector<RGBA> medianCut(const std::unordered_map<uint32_t, uint32_t>& counts, int limit) {
    struct C {
        uint8_t v[3];
        uint32_t n;
    };
    std::vector<C> all;
    all.reserve(counts.size());
    for (auto& kv : counts) all.push_back(C{{(uint8_t)(kv.first >> 16), (uint8_t)(kv.first >> 8), (uint8_t)kv.first}, kv.second});
    struct Box {
        size_t a, b;  // range in `all`
    };
    std::vector<Box> boxes{{0, all.size()}};
    auto range = [&](const Box& bx, int& axis) {
        int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
        for (size_t i = bx.a; i < bx.b; i++)
            for (int k = 0; k < 3; k++) {
                lo[k] = std::min(lo[k], (int)all[i].v[k]);
                hi[k] = std::max(hi[k], (int)all[i].v[k]);
            }
        int best = -1;
        axis = 0;
        for (int k = 0; k < 3; k++)
            if (hi[k] - lo[k] > best) {
                best = hi[k] - lo[k];
                axis = k;
            }
        return best;
    };
    while ((int)boxes.size() < limit) {
        int pick = -1, bestRange = 0, axis = 0;
        for (size_t i = 0; i < boxes.size(); i++) {
            if (boxes[i].b - boxes[i].a < 2) continue;
            int ax;
            int rg = range(boxes[i], ax);
            if (rg > bestRange) {
                bestRange = rg;
                pick = (int)i;
                axis = ax;
            }
        }
        if (pick < 0) break;
        Box bx = boxes[pick];
        std::sort(all.begin() + bx.a, all.begin() + bx.b, [&](const C& x, const C& y) { return x.v[axis] < y.v[axis]; });
        uint64_t total = 0;
        for (size_t i = bx.a; i < bx.b; i++) total += all[i].n;
        uint64_t acc = 0;
        size_t mid = bx.a + 1;
        for (size_t i = bx.a; i < bx.b - 1; i++) {
            acc += all[i].n;
            mid = i + 1;
            if (acc * 2 >= total) break;
        }
        boxes[pick] = Box{bx.a, mid};
        boxes.push_back(Box{mid, bx.b});
    }
    std::vector<RGBA> pal;
    for (auto& bx : boxes) {
        double s[3] = {0, 0, 0}, n = 0;
        for (size_t i = bx.a; i < bx.b; i++) {
            for (int k = 0; k < 3; k++) s[k] += all[i].v[k] * (double)all[i].n;
            n += all[i].n;
        }
        if (n <= 0) continue;
        pal.push_back(rgb((int)std::lround(s[0] / n), (int)std::lround(s[1] / n), (int)std::lround(s[2] / n)));
    }
    return pal;
}

Palette buildPalette(const std::vector<const Image*>& frames) {
    Palette pal;
    std::unordered_map<uint32_t, uint32_t> counts;
    for (auto* f : frames)
        for (size_t i = 0; i < (size_t)f->w * f->h; i++) {
            const uint8_t* s = &f->px[i * 4];
            if (s[3] < TRANSPARENT_BELOW) {
                pal.transparent = true;
                continue;
            }
            counts[key(s)]++;
        }
    int limit = pal.transparent ? 255 : 256;
    if ((int)counts.size() <= limit) {
        std::vector<uint32_t> keys;
        for (auto& kv : counts) keys.push_back(kv.first);
        std::sort(keys.begin(), keys.end());
        for (uint32_t k : keys) pal.colors.push_back(rgb(k >> 16, (k >> 8) & 255, k & 255));
    } else {
        pal.colors = medianCut(counts, limit);
    }
    if (pal.colors.empty()) pal.colors.push_back(rgb(0, 0, 0));
    return pal;
}

std::vector<uint8_t> indexFrame(const Image& f, const Palette& pal) {
    std::unordered_map<uint32_t, uint8_t> cache;
    for (size_t i = 0; i < pal.colors.size(); i++) {
        auto& c = pal.colors[i];
        cache.emplace((uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b, (uint8_t)i);
    }
    std::vector<uint8_t> out((size_t)f.w * f.h);
    uint8_t clear = (uint8_t)pal.colors.size();
    for (size_t i = 0; i < out.size(); i++) {
        const uint8_t* s = &f.px[i * 4];
        if (s[3] < TRANSPARENT_BELOW) {
            out[i] = clear;
            continue;
        }
        uint32_t k = key(s);
        auto it = cache.find(k);
        if (it != cache.end()) {
            out[i] = it->second;
            continue;
        }
        long best = -1;
        uint8_t bi = 0;
        for (size_t j = 0; j < pal.colors.size(); j++) {
            long dr = s[0] - pal.colors[j].r, dg = s[1] - pal.colors[j].g, db = s[2] - pal.colors[j].b;
            long d = dr * dr * 30 + dg * dg * 59 + db * db * 11;
            if (best < 0 || d < best) {
                best = d;
                bi = (uint8_t)j;
            }
        }
        cache.emplace(k, bi);
        out[i] = bi;
    }
    return out;
}

void lzwEncode(const std::vector<uint8_t>& idx, int minCode, std::string& out) {
    int clear = 1 << minCode, eoi = clear + 1;
    int codeSize = minCode + 1, next = eoi + 1;
    std::unordered_map<uint32_t, int> dict;
    std::string bytes;
    uint32_t bits = 0;
    int nbits = 0;
    auto emit = [&](int code) {
        bits |= (uint32_t)code << nbits;
        nbits += codeSize;
        while (nbits >= 8) {
            bytes += (char)(bits & 0xff);
            bits >>= 8;
            nbits -= 8;
        }
    };
    emit(clear);
    int cur = -1;
    for (uint8_t v : idx) {
        if (cur < 0) {
            cur = v;
            continue;
        }
        uint32_t k = (uint32_t)cur << 8 | v;
        auto it = dict.find(k);
        if (it != dict.end()) {
            cur = it->second;
            continue;
        }
        emit(cur);
        if (next < 4096) {
            dict.emplace(k, next++);
            if (next > (1 << codeSize) && codeSize < 12) codeSize++;
        } else {
            emit(clear);
            dict.clear();
            codeSize = minCode + 1;
            next = eoi + 1;
        }
        cur = v;
    }
    if (cur >= 0) emit(cur);
    emit(eoi);
    if (nbits > 0) bytes += (char)(bits & 0xff);
    out += (char)minCode;
    for (size_t i = 0; i < bytes.size(); i += 255) {
        size_t n = std::min<size_t>(255, bytes.size() - i);
        out += (char)n;
        out.append(bytes, i, n);
    }
    out += (char)0;
}

void writeTable(std::string& out, const Palette& pal, int bits) {
    int n = 1 << bits;
    for (int i = 0; i < n; i++) {
        RGBA c = i < (int)pal.colors.size() ? pal.colors[i] : rgb(0, 0, 0);
        out += (char)c.r;
        out += (char)c.g;
        out += (char)c.b;
    }
}

int bitsFor(const Palette& pal) {
    int n = (int)pal.colors.size() + (pal.transparent ? 1 : 0), bits = 1;
    while ((1 << bits) < n) bits++;
    return bits;
}

void le16(std::string& s, int v) {
    s += (char)(v & 0xff);
    s += (char)((v >> 8) & 0xff);
}
}  // namespace

bool saveGif(const std::vector<Image>& frames0, int durationMs, const std::string& path, std::string* err) {
    if (frames0.empty()) {
        setErr(err, "no frames");
        return false;
    }
    std::vector<Image> frames;
    for (auto& f : frames0) frames.push_back(f.mode == Mode::RGBA ? f : f.convert(Mode::RGBA));
    int W = frames[0].w, H = frames[0].h;
    for (auto& f : frames)
        if (f.w != W || f.h != H) {
            Image c(Mode::RGBA, W, H);
            c.paste(f, 0, 0);
            f = c;
        }
    // like Pillow: a frame identical to the one before it just lengthens that one
    std::vector<int> delays;
    {
        std::vector<Image> merged;
        for (auto& f : frames) {
            if (!merged.empty() && merged.back().px == f.px) {
                delays.back() += durationMs;
                continue;
            }
            merged.push_back(f);
            delays.push_back(durationMs);
        }
        frames = std::move(merged);
    }
    std::vector<const Image*> all;
    for (auto& f : frames) all.push_back(&f);
    Palette global = buildPalette(all);
    // a shared table works when the colours fit without merging; otherwise each frame gets its own
    bool useGlobal = frames.size() == 1;
    if (!useGlobal) {
        std::unordered_map<uint32_t, int> uniq;
        for (auto* f : all)
            for (size_t i = 0; i < (size_t)f->w * f->h; i++)
                if (f->px[i * 4 + 3] >= TRANSPARENT_BELOW) uniq[key(&f->px[i * 4])] = 1;
        useGlobal = (int)uniq.size() <= (global.transparent ? 255 : 256);
    }
    std::string out = "GIF89a";
    le16(out, W);
    le16(out, H);
    int gbits = bitsFor(global);
    if (useGlobal) {
        out += (char)(0x80 | ((gbits - 1) << 4) | (gbits - 1));
    } else {
        out += (char)0;
    }
    out += (char)0;  // background index
    out += (char)0;  // aspect
    if (useGlobal) writeTable(out, global, gbits);
    if (frames.size() > 1) {
        out += "\x21\xff\x0bNETSCAPE2.0";
        out += (char)3;
        out += (char)1;
        le16(out, 0);
        out += (char)0;
    }
    for (size_t fi = 0; fi < frames.size(); fi++) {
        const Image& f = frames[fi];
        int delay = std::max(0, delays[fi] / 10);
        Palette pal = useGlobal ? global : buildPalette({&f});
        int bits = useGlobal ? gbits : bitsFor(pal);
        bool clear = pal.transparent;
        if (frames.size() > 1 || clear) {
            out += "\x21\xf9\x04";
            out += (char)((frames.size() > 1 ? (2 << 2) : 0) | (clear ? 1 : 0));
            le16(out, frames.size() > 1 ? delay : 0);
            out += (char)(clear ? pal.colors.size() : 0);
            out += (char)0;
        }
        out += (char)0x2C;
        le16(out, 0);
        le16(out, 0);
        le16(out, W);
        le16(out, H);
        if (useGlobal) {
            out += (char)0;
        } else {
            out += (char)(0x80 | (bits - 1));
            writeTable(out, pal, bits);
        }
        lzwEncode(indexFrame(f, pal), std::max(2, bits), out);
    }
    out += (char)0x3B;
    GError* e = nullptr;
    bool ok = g_file_set_contents(path.c_str(), out.data(), (gssize)out.size(), &e);
    if (!ok) setErr(err, e ? e->message : "can't write the GIF");
    if (e) g_error_free(e);
    return ok;
}

// ------------------------------------------------------------------ cache
double fileMtime(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return (double)st.st_mtim.tv_sec + st.st_mtim.tv_nsec * 1e-9;
}

std::shared_ptr<const Frames> cachedFrames(const std::string& path, std::string* err) {
    static std::mutex m;
    static std::map<std::pair<std::string, double>, std::shared_ptr<const Frames>> cache;
    auto k = std::make_pair(path, fileMtime(path));
    {
        std::lock_guard<std::mutex> g(m);
        auto it = cache.find(k);
        if (it != cache.end()) return it->second;
    }
    auto f = std::make_shared<Frames>();
    if (!loadFrames(path, *f, err, 80)) return nullptr;
    std::lock_guard<std::mutex> g(m);
    if (cache.size() > 20) cache.clear();
    cache[k] = f;
    return f;
}

}  // namespace wm
