// KitFile.h - reads MPC drum programs (.xpm) and drum tracks (.xtd, the form of the factory kits) and says which sample belongs to pads 1-16.
//
// SPDX-License-Identifier: MIT
//
// Two forms (Akai mpc-sdk, features/formats/programs): MPC 3 writes a gzip stream with five header lines and JSON,
// MPC 2 wrote plain XML. A track file is the same JSON with the program one level deeper, in data.program. Only what a one-shot kit needs is read: sample, tuning, level, pan, start/end, reverse, mute
// group. Of a pad with velocity layers, the layer that plays at velocity 100 is used.
// Files come from any drive, so every read is checked; a damaged file gives false, never a crash.
#pragma once

#include "mpc_resources.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace kit {

struct Pad
{
    std::string sample, file;      // the sample's name, and its file name (JSON form)
    float tune = 0.0f, gain = 1.0f, pan = 0.5f;
    double start = 0, end = 0;     // frames; end <= start = the whole sample
    int slice = 128;               // 0-127 = this slice of the sample, its place is in the WAV file; 128, 129 = start and end above
    bool reverse = false;
    int group = 0;                 // mute group, 0 = none
};

// ---- inflate (RFC 1951) ----
class Inflate
{
public:
    static bool isGzip(const std::vector<uint8_t>& d, size_t p = 0) { return p + 18 <= d.size() && d[p] == 0x1F && d[p + 1] == 0x8B && d[p + 2] == 8; }
    static bool gunzip(const std::vector<uint8_t>& d, std::vector<uint8_t>& out, size_t maxOut)
    {
        if (!isGzip(d)) return false;
        for (size_t start = 0; isGzip(d, start);)   // a file can be several gzip pieces in a row, which belong together (RFC 1952)
        {
            const int fl = d[start + 3];
            size_t p = start + 10;
            if (fl & 4) { if (p + 2 > d.size()) return false; p += 2 + (d[p] | (size_t)d[p + 1] << 8); }
            for (int bit : {8, 16})
                if (fl & bit) { while (p < d.size() && d[p]) ++p; ++p; }
            if (fl & 2) p += 2;
            if (p >= d.size()) return start > 0;
            const size_t had = out.size();
            Inflate z(d, p, out, maxOut);
            if (!z.run()) { if (start == 0) return false; out.resize(had); break; }   // what stands behind the first piece may be anything
            start = z.pos_ + 8;   // behind its check sum and length
        }
        return true;
    }
    // the same data with the short header of zlib, which the MPC reads too
    static bool isZlib(const std::vector<uint8_t>& d) { return d.size() > 8 && (d[0] & 0x0F) == 8 && d[0] <= 0x78 && !(d[1] & 0x20) && ((d[0] << 8) | d[1]) % 31 == 0; }
    static bool unzlib(const std::vector<uint8_t>& d, std::vector<uint8_t>& out, size_t maxOut) { Inflate z(d, 2, out, maxOut); return z.run(); }

private:
    struct Huff { uint16_t count[16] = {}, symbol[288] = {}; };
    Inflate(const std::vector<uint8_t>& d, size_t p, std::vector<uint8_t>& o, size_t m) : in_(d), pos_(p), out_(o), max_(m) {}

    int bits(int n)
    {
        while (have_ < n)
        {
            if (pos_ >= in_.size()) { bad_ = true; return 0; }
            hold_ |= (uint32_t)in_[pos_++] << have_; have_ += 8;
        }
        const int v = (int)(hold_ & ((1u << n) - 1));
        hold_ >>= n; have_ -= n;
        return v;
    }
    static bool build(Huff& h, const uint8_t* len, int n)
    {
        h = Huff();
        for (int i = 0; i < n; ++i) ++h.count[len[i]];
        h.count[0] = 0;
        int left = 1;
        for (int l = 1; l < 16; ++l) { left = (left << 1) - h.count[l]; if (left < 0) return false; }
        uint16_t offs[16] = {};
        for (int l = 1; l < 15; ++l) offs[l + 1] = (uint16_t)(offs[l] + h.count[l]);
        for (int i = 0; i < n; ++i) if (len[i]) h.symbol[offs[len[i]]++] = (uint16_t)i;
        return true;
    }
    int decode(const Huff& h)
    {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16; ++l)
        {
            code |= bits(1);
            if (bad_) return -1;
            const int c = h.count[l];
            if (code - c < first) return h.symbol[index + (code - first)];
            index += c; first = (first + c) << 1; code <<= 1;
        }
        return -1;
    }
    bool codes(const Huff& lit, const Huff& dist)
    {
        static const uint16_t lb[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
        static const uint8_t le[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
        static const uint16_t db[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
        static const uint8_t de[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
        for (;;)
        {
            int s = decode(lit);
            if (s < 0) return false;
            if (s == 256) return true;
            if (s < 256) { if (out_.size() >= max_) return false; out_.push_back((uint8_t)s); continue; }
            s -= 257;
            if (s >= 29) return false;
            const int len = lb[s] + bits(le[s]);
            const int ds = decode(dist);
            if (ds < 0 || ds >= 30) return false;
            const size_t far = (size_t)db[ds] + (size_t)bits(de[ds]);
            if (bad_ || far > out_.size() || out_.size() + (size_t)len > max_) return false;
            for (int i = 0; i < len; ++i) out_.push_back(out_[out_.size() - far]);
        }
    }
    bool run()
    {
        for (;;)
        {
            const int last = bits(1), type = bits(2);
            if (bad_) return false;
            if (type == 0)
            {
                hold_ = 0; have_ = 0;
                if (pos_ + 4 > in_.size()) return false;
                const size_t n = in_[pos_] | (size_t)in_[pos_ + 1] << 8;
                pos_ += 4;
                if (pos_ + n > in_.size() || out_.size() + n > max_) return false;
                out_.insert(out_.end(), in_.begin() + (long)pos_, in_.begin() + (long)(pos_ + n));
                pos_ += n;
            }
            else if (type == 1)
            {
                uint8_t l[288]; int i = 0;
                for (; i < 144; ++i) l[i] = 8;
                for (; i < 256; ++i) l[i] = 9;
                for (; i < 280; ++i) l[i] = 7;
                for (; i < 288; ++i) l[i] = 8;
                Huff lit, dist; build(lit, l, 288);
                for (i = 0; i < 30; ++i) l[i] = 5;
                build(dist, l, 30);
                if (!codes(lit, dist)) return false;
            }
            else if (type == 2)
            {
                static const uint8_t order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
                const int nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4;
                if (bad_ || nl > 286 || nd > 30) return false;
                uint8_t l[320] = {};
                for (int i = 0; i < nc; ++i) l[order[i]] = (uint8_t)bits(3);
                Huff lit, dist;
                if (bad_ || !build(lit, l, 19)) return false;
                std::memset(l, 0, sizeof l);
                for (int i = 0; i < nl + nd;)
                {
                    const int s = decode(lit);
                    if (s < 0) return false;
                    if (s < 16) { l[i++] = (uint8_t)s; continue; }
                    int prev = 0, rep;
                    if (s == 16) { if (i == 0) return false; prev = l[i - 1]; rep = 3 + bits(2); }
                    else if (s == 17) rep = 3 + bits(3);
                    else rep = 11 + bits(7);
                    if (bad_ || i + rep > nl + nd) return false;
                    while (rep--) l[i++] = (uint8_t)prev;
                }
                uint8_t dl[30] = {};
                std::memcpy(dl, l + nl, (size_t)nd);
                if (!build(lit, l, nl) || !build(dist, dl, nd)) return false;
                if (!codes(lit, dist)) return false;
            }
            else return false;
            if (last) return true;
        }
    }
    const std::vector<uint8_t>& in_; size_t pos_;
    std::vector<uint8_t>& out_; size_t max_;
    uint32_t hold_ = 0; int have_ = 0; bool bad_ = false;
};

// ---- one pad, while its layers are read ----
struct Layer
{
    Pad p; bool active = true, mute = false; int v0 = 0, v1 = 127;
};
struct Inst
{
    float tune = 0.0f, gain = 1.0f, pan = 0.5f; int group = 0;
    std::vector<Layer> layers;
};
inline float sane(double v, float lo, float hi, float def) { return v >= lo && v <= hi ? (float)v : def; }
constexpr double kUnityVolume = 0.707946;   // the MPC's stored pad volume at its default setting

inline Pad finish(const Inst& in)
{
    const Layer* best = nullptr;
    for (const Layer& l : in.layers)
    {
        if (l.p.sample.empty() || !l.active || l.mute) continue;
        if (l.v0 <= 100 && l.v1 >= 100) { best = &l; break; }
        if (!best) best = &l;
    }
    if (!best) return Pad();
    Pad p = best->p;
    p.tune = sane(p.tune + in.tune, -72.0f, 72.0f, 0.0f);
    p.gain *= in.gain;
    p.pan = sane(p.pan + in.pan - 0.5, 0.0f, 1.0f, p.pan + in.pan < 0.5f ? 0.0f : 1.0f);
    p.group = in.group;
    return p;
}

// ---- JSON: walks the document and hands over each value with its path ----
class JsonWalk
{
public:
    JsonWalk(const char* b, const char* e) : p_(b), e_(e) {}
    virtual ~JsonWalk() = default;
    bool run() { return value(0); }
protected:
    virtual void scalar(const std::vector<std::string>& path, const std::string& text) = 0;
private:
    void ws() { while (p_ < e_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_; }
    bool str(std::string& s)
    {
        s.clear();
        if (p_ >= e_ || *p_ != '"') return false;
        for (++p_; p_ < e_ && *p_ != '"'; ++p_)
        {
            if (*p_ != '\\') { s += *p_; continue; }
            if (++p_ >= e_) return false;
            switch (*p_)
            {
                case 'n': s += '\n'; break; case 't': s += '\t'; break; case 'r': s += '\r'; break;
                case 'b': case 'f': break;
                case 'u':
                {
                    uint32_t c = 0;
                    if (!hex4(p_ + 1, c)) return false;
                    p_ += 4;
                    uint32_t lo = 0;
                    if (c >= 0xD800 && c < 0xDC00 && e_ - p_ > 6 && p_[1] == '\\' && p_[2] == 'u' && hex4(p_ + 3, lo) && lo >= 0xDC00 && lo < 0xE000)
                    { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); p_ += 6; }
                    utf8(s, c); break;
                }
                default: s += *p_;
            }
        }
        if (p_ >= e_) return false;
        ++p_; return true;
    }
    bool hex4(const char* q, uint32_t& c) const
    {
        if (e_ - q < 4) return false;
        c = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char h = q[i];
            const int v = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
            if (v < 0) return false;
            c = c << 4 | (uint32_t)v;
        }
        return true;
    }
    static void utf8(std::string& s, uint32_t c)
    {
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    }
    bool value(int depth)
    {
        if (depth > 60) return false;
        ws();
        if (p_ >= e_) return false;
        if (*p_ == '{' || *p_ == '[')
        {
            const bool obj = *p_ == '{'; const char close = obj ? '}' : ']';
            ++p_; ws();
            if (p_ < e_ && *p_ == close) { ++p_; return true; }
            for (int i = 0;; ++i)
            {
                std::string key;
                ws();
                if (obj) { if (!str(key)) return false; ws(); if (p_ >= e_ || *p_ != ':') return false; ++p_; }
                else key = std::to_string(i);
                path_.push_back(std::move(key));
                const bool ok = value(depth + 1);
                path_.pop_back();
                if (!ok) return false;
                ws();
                if (p_ >= e_) return false;
                if (*p_ == ',') { ++p_; continue; }
                if (*p_ == close) { ++p_; return true; }
                return false;
            }
        }
        std::string s;
        if (*p_ == '"') { if (!str(s)) return false; }
        else
        {
            while (p_ < e_ && !std::strchr(",]} \n\r\t", *p_)) s += *p_++;
            if (s.empty()) return false;
        }
        scalar(path_, s);
        return true;
    }
    const char* p_; const char* e_;
    std::vector<std::string> path_;
};

class JsonKit : public JsonWalk
{
public:
    using JsonWalk::JsonWalk;
    int type = -1;
    Inst inst[16];
private:
    static int index(const std::string& s)   // "7" (array) or "value7" (fixed array)
    {
        const char* c = s.c_str();
        if (std::strncmp(c, "value", 5) == 0) c += 5;
        if (*c < '0' || *c > '9' || std::strlen(c) > 4) return -1;
        return std::atoi(c);
    }
    void scalar(const std::vector<std::string>& path, const std::string& v) override
    {
        const bool track = path.size() > 2 && path[1] == "program";
        std::vector<std::string> inner;
        if (track) { inner = path; inner.erase(inner.begin() + 1); }
        const std::vector<std::string>& k = track ? inner : path;
        if (k.size() == 2 && k[0] == "data" && k[1] == "type") { type = std::atoi(v.c_str()); return; }
        if (k.size() < 5 || k[0] != "data" || k[1] != "drum" || k[2] != "instruments") return;
        const int i = index(k[3]);
        if (i < 0 || i >= 16) return;
        Inst& in = inst[i];
        const double n = std::atof(v.c_str());
        if (k.size() == 5)
        {
            if (k[4] == "coarseTune") in.tune += sane(n, -36, 36, 0);
            else if (k[4] == "fineTune") in.tune += sane(n, -99, 99, 0) / 100.0f;
            else if (k[4] == "whichMuteGroup") in.group = (int)sane(n, 0, 128, 0);
            return;
        }
        if (k.size() == 6 && k[4] == "mixable")
        {
            if (k[5] == "volume") in.gain = sane(n / kUnityVolume, 0, 2, 1);
            else if (k[5] == "pan") in.pan = sane(n, 0, 1, 0.5f);
            return;
        }
        if (k.size() < 7 || (k[4] != "layersv" && k[4] != "layers")) return;
        const int j = index(k[5]);
        if (j < 0 || j >= 32) return;
        if ((int)in.layers.size() <= j) in.layers.resize((size_t)j + 1);
        Layer& l = in.layers[(size_t)j];
        const std::string& f = k[6];
        if (k.size() == 8)
        {
            if (f == "volume" && k[7] == "gainCoefficient") l.p.gain = sane(n, 0, 4, 1);
            else if (f == "sliceInfo" && k[7] == "Start") l.p.start = n;
            else if (f == "sliceInfo" && k[7] == "End") l.p.end = n;
            return;
        }
        if (k.size() != 7) return;
        if (f == "sampleName") l.p.sample = v;
        else if (f == "sampleFile") l.p.file = v;
        else if (f == "active") l.active = v != "false";
        else if (f == "mute") l.mute = v == "true";
        else if (f == "pan") l.p.pan = sane(n, 0, 1, 0.5f);
        else if (f == "coarseTune") l.p.tune += sane(n, -36, 36, 0);
        else if (f == "fineTune") l.p.tune += sane(n, -99, 99, 0) / 100.0f;
        else if (f == "velocityStart") l.v0 = (int)sane(n, 0, 127, 0);
        else if (f == "velocityEnd") l.v1 = (int)sane(n, 0, 127, 127);
        else if (f == "direction") l.p.reverse = n == 1;
        else if (f == "sliceIndex") l.p.slice = (int)sane(n, 0, 129, 128);
    }
};

// ---- XML (MPC 2): the format is regular, so tags are looked up as text ----
inline std::string tag(const std::string& s, const char* name)
{
    const std::string open = std::string("<") + name + ">", close = std::string("</") + name + ">";
    const size_t a = s.find(open);
    if (a == std::string::npos) return "";
    const size_t b = s.find(close, a);
    if (b == std::string::npos) return "";
    std::string v = s.substr(a + open.size(), b - a - open.size());
    static const char* const ent[5][2] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&amp;", "&"}};
    for (const auto& e : ent)
        for (size_t p = 0; (p = v.find(e[0], p)) != std::string::npos; ++p) v.replace(p, std::strlen(e[0]), e[1]);
    return v;
}
inline double num(const std::string& s, const char* name, double def)
{
    const std::string v = tag(s, name);
    return v.empty() ? def : std::atof(v.c_str());
}
inline bool isTrue(const std::string& v) { return v == "True" || v == "true" || v == "1"; }

inline bool isDrum(const std::string& x, size_t at)   // the type of a program, in capitals or not
{
    std::string v = x.substr(at, 5);
    for (char& c : v) c = (char)std::tolower((unsigned char)c);
    return v == "drum\"" || v == "clip\"";
}
inline bool parseXml(const std::string& x, Pad* pads, std::string& why)
{
    const size_t t = x.find("<Program type=\"");
    if (t == std::string::npos) { why = "NOT A PROGRAM FILE"; return false; }
    if (!isDrum(x, t + 15)) { why = "NOT A DRUM KIT"; return false; }
    for (size_t p = t; (p = x.find("<Instrument number=\"", p)) != std::string::npos;)
    {
        const size_t end = x.find("</Instrument>", p);
        if (end == std::string::npos) break;
        const int n = std::atoi(x.c_str() + p + 20);
        if (n >= 1 && n <= 16)
        {
            const std::string s = x.substr(p, end - p);
            const size_t at = s.find("<Layers>");
            const size_t atEnd = s.find("</Layers>");
            const std::string head = s.substr(0, at);
            // some files have settings after the layers too
            const std::string own = head + (atEnd == std::string::npos ? std::string() : s.substr(atEnd));
            Inst in;
            in.tune = sane(num(own, "TuneCoarse", 0) + num(own, "TuneFine", 0) / 100.0, -37, 37, 0);
            in.gain = sane(num(own, "Volume", kUnityVolume) / kUnityVolume, 0, 2, 1);
            in.pan = sane(num(own, "Pan", 0.5), 0, 1, 0.5f);
            in.group = (int)sane(num(own, "MuteGroup", 0), 0, 128, 0);
            for (size_t q = at; q != std::string::npos && (q = s.find("<Layer number=\"", q)) != std::string::npos;)
            {
                const size_t le = s.find("</Layer>", q);
                if (le == std::string::npos) break;
                const std::string l = s.substr(q, le - q);
                Layer y;
                y.p.sample = tag(l, "SampleName");
                const std::string act = tag(l, "Active");
                y.active = act.empty() || isTrue(act);
                y.mute = isTrue(tag(l, "Mute"));
                y.p.gain = sane(num(l, "Volume", 1), 0, 4, 1);
                y.p.pan = sane(num(l, "Pan", 0.5), 0, 1, 0.5f);
                y.p.tune = sane(num(l, "TuneCoarse", 0) + num(l, "TuneFine", 0) / 100.0, -37, 37, 0);
                y.v0 = (int)sane(num(l, "VelStart", 0), 0, 127, 0);
                y.v1 = (int)sane(num(l, "VelEnd", 127), 0, 127, 127);
                y.p.start = num(l, "SliceStart", 0); y.p.end = num(l, "SliceEnd", 0);
                y.p.reverse = num(l, "Direction", 0) == 1;
                y.p.slice = (int)sane(num(l, "SliceIndex", 128), 0, 129, 128);
                in.layers.push_back(y);
                q = le;
            }
            pads[n - 1] = finish(in);
        }
        p = end;
    }
    return true;
}

// ---- slices: a chopped sample keeps its cuts in the WAV file, in the chunk "atem" (JSON), older ones in "slic" (mpc-sdk, wav-metadata) ----
class AtemSlice : public JsonWalk
{
public:
    AtemSlice(const char* b, const char* e, int n) : JsonWalk(b, e), name_("Slice " + std::to_string(n)) {}
    double start = -1, end = -1;
private:
    void scalar(const std::vector<std::string>& path, const std::string& v) override
    {
        if (path.size() < 2 || path[path.size() - 2] != name_) return;
        if (path.back() == "Start") start = std::atof(v.c_str());
        else if (path.back() == "End") end = std::atof(v.c_str());
    }
    std::string name_;
};
inline bool sliceOf(const std::string& wav, int n, double& start, double& end)
{
    std::FILE* f = std::fopen(wav.c_str(), "rb");
    if (!f) return false;
    uint8_t h[12];
    double a = -1, b = -1;
    if (std::fread(h, 1, 12, f) == 12 && std::memcmp(h, "RIFF", 4) == 0 && std::memcmp(h + 8, "WAVE", 4) == 0)
        for (int chunk = 0; chunk < 64 && std::fread(h, 1, 8, f) == 8; ++chunk)
        {
            const uint32_t size = h[4] | (uint32_t)h[5] << 8 | (uint32_t)h[6] << 16 | (uint32_t)h[7] << 24;
            const long next = std::ftell(f) + (long)size + (long)(size & 1);
            const bool atem = std::memcmp(h, "atem", 4) == 0;
            if ((atem || std::memcmp(h, "slic", 4) == 0) && size >= 6 && size < (1u << 20))
            {
                std::vector<uint8_t> d(size);
                if (std::fread(d.data(), 1, size, f) != size) break;
                if (atem)
                {
                    const char* t = reinterpret_cast<const char*>(d.data());
                    AtemSlice s(t, t + size, n);
                    if (s.run() && s.end > s.start && s.start >= 0) { a = s.start; b = s.end; break; }
                }
                else if (6 + 14 * (size_t)(n + 1) <= size)
                {
                    const auto u32 = [&](size_t p) { return (double)(d[p] | (uint32_t)d[p + 1] << 8 | (uint32_t)d[p + 2] << 16 | (uint32_t)d[p + 3] << 24); };
                    const size_t p = 6 + 14 * (size_t)n;
                    if (n < u32(2) && u32(p + 4) > u32(p)) { a = u32(p); b = u32(p + 4); }
                }
            }
            if (size > 0x7FFFFFF0u || std::fseek(f, next, SEEK_SET) != 0) break;
        }
    std::fclose(f);
    if (b <= a) return false;
    start = a; end = b;
    return true;
}

// Reads the file and unpacks it. MPC 3 packs its programs with gzip but also opens them as plain text, so both are read here,
// with or without a byte order mark. `at` is where the document starts: the header lines of MPC 3 stand before the JSON.
// Expansions tied to a licence can hold their files in a wrapped form that only the MPC opens (mpc-sdk, formats/expansions).
// Steg leaves those alone. The reason names the first bytes, so that someone can report a form that is merely unknown.
enum Form { None, Xml, Json };
inline Form open(const std::string& path, std::vector<uint8_t>& text, size_t& at, std::string& why)
{
    std::vector<uint8_t> raw;
    at = 0;
    if (!mpc::readFile(path, raw)) { why = "CAN'T OPEN THE KIT'S FILE"; return None; }
    if (raw.size() < 8) { why = "THE KIT'S FILE IS EMPTY"; return None; }
    if (raw.size() > (64u << 20)) { why = "THE KIT'S FILE IS TOO BIG"; return None; }
    const char* step = "F";   // where reading ended, for the message: the file as it is, unpacked, behind the header
    for (int level = 0; level < 3; ++level)   // packed again inside: unpack that too
    {
        const bool gz = Inflate::isGzip(raw);
        if (!gz && !Inflate::isZlib(raw)) break;
        text.clear();
        if (!(gz ? Inflate::gunzip(raw, text, 128u << 20) : Inflate::unzlib(raw, text, 128u << 20)))
        {
            if (gz) { why = level ? "KIT'S INNER PART IS DAMAGED" : "THE KIT'S FILE IS DAMAGED"; return None; }
            break;   // two bytes that only looked like zlib
        }
        raw.swap(text);
        step = "U";
    }
    text.swap(raw);
    raw.clear();
    if (text.empty()) { why = "THE KIT'S FILE IS EMPTY"; return None; }
    if (text.size() > 3 && ((text[0] == 0xFF && text[1] == 0xFE) || (text[0] == 0xFE && text[1] == 0xFF)))   // text with two bytes for each letter
    {
        const size_t lo = text[0] == 0xFF ? 0 : 1;
        std::vector<uint8_t> one;
        one.reserve(text.size() / 2);
        for (size_t i = 2; i + 1 < text.size(); i += 2)
        {
            const uint32_t c = text[i + lo] | (uint32_t)text[i + 1 - lo] << 8;
            if (c < 0x80) one.push_back((uint8_t)c);
            else if (c < 0x800) { one.push_back((uint8_t)(0xC0 | c >> 6)); one.push_back((uint8_t)(0x80 | (c & 63))); }
            else { one.push_back((uint8_t)(0xE0 | c >> 12)); one.push_back((uint8_t)(0x80 | (c >> 6 & 63))); one.push_back((uint8_t)(0x80 | (c & 63))); }
        }
        text.swap(one);
    }
    size_t p = text.size() > 3 && text[0] == 0xEF && text[1] == 0xBB && text[2] == 0xBF ? 3 : 0;
    const auto blank = [&](size_t i) { return text[i] == ' ' || text[i] == '\n' || text[i] == '\r' || text[i] == '\t'; };
    // the document starts at the first line that begins with a bracket; MPC 3 has five header lines before it
    for (int line = 0; line < 12; ++line)
    {
        while (p < text.size() && blank(p)) ++p;
        if (p >= text.size()) break;
        if (text[p] == '<') { at = p; return Xml; }
        if (text[p] == '{') { at = p; return Json; }
        size_t n = 0;
        while (p < text.size() && text[p] != '\n' && text[p] != '\r' && ++n < 256 && text[p] >= 32 && text[p] < 127) ++p;
        if (p >= text.size() || (text[p] != '\n' && text[p] != '\r')) break;   // not text
    }
    p = 0;
    if (text.size() > 5 && std::memcmp(text.data(), "ACVS", 4) == 0 && blank(4))   // MPC 3's header is there, but no JSON follows
    {
        for (int word = 0; word < 5; ++word) { while (p < text.size() && !blank(p)) ++p; if (word < 4) while (p < text.size() && blank(p)) ++p; }
        if (p < text.size()) { ++p; step = "H"; }   // one line end, what follows can be anything
        else p = 0;
    }
    std::string first;   // readable text as it is, else the first bytes as numbers
    for (size_t i = p; i < text.size() && i < p + 12 && text[i] > 32 && text[i] < 127; ++i) first += (char)text[i];
    if (first.size() < 6)
    {
        first.clear();
        char hex[8];
        for (size_t i = p; i < text.size() && i < p + 4; ++i) { std::snprintf(hex, sizeof hex, i > p ? " %02X" : "%02X", text[i]); first += hex; }
    }
    why = std::string("KIT PROTECTED? ") + step + " " + first;
    return None;
}

// What a program file is, for the list: 1 = drum kit, 0 = something else (an instrument), -1 = can't be read.
inline int kindOf(const std::string& path)
{
    std::vector<uint8_t> text;
    std::string why;
    size_t at = 0;
    const Form f = open(path, text, at, why);
    if (f == None) return -1;
    const char* b = reinterpret_cast<const char*>(text.data());
    if (f == Xml)
    {
        const std::string x(b + at, b + std::min(text.size(), at + 65536));
        const size_t t = x.find("<Program type=\"");
        return t == std::string::npos ? -1 : isDrum(x, t + 15);
    }
    JsonKit j(b + at, b + text.size());
    return !j.run() || j.type < 0 ? -1 : j.type == 0;
}

// Reads the program at `path`. Pads without a sample have an empty `sample`.
inline bool load(const std::string& path, Pad* pads, std::string& why)
{
    std::vector<uint8_t> text;
    size_t at = 0;
    const Form f = open(path, text, at, why);
    if (f == None) return false;
    const char* b = reinterpret_cast<const char*>(text.data());
    if (f == Xml) return parseXml(std::string(b + at, b + text.size()), pads, why);
    JsonKit j(b + at, b + text.size());
    if (!j.run()) { why = "THE KIT'S FILE IS DAMAGED"; return false; }
    if (j.type != 0) { why = "NOT A DRUM KIT"; return false; }
    for (int i = 0; i < 16; ++i) pads[i] = finish(j.inst[i]);
    return true;
}

} // namespace kit
