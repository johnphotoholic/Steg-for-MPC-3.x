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
#include <cmath>
#include <cstdint>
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
    bool reverse = false;
    int group = 0;                 // mute group, 0 = none
};

// ---- inflate (RFC 1951) ----
class Inflate
{
public:
    static bool gunzip(const std::vector<uint8_t>& d, std::vector<uint8_t>& out, size_t maxOut)
    {
        if (d.size() < 18 || d[0] != 0x1F || d[1] != 0x8B || d[2] != 8) return false;
        const int fl = d[3];
        size_t p = 10;
        if (fl & 4) { if (p + 2 > d.size()) return false; p += 2 + (d[p] | (size_t)d[p + 1] << 8); }
        for (int bit : {8, 16})
            if (fl & bit) { while (p < d.size() && d[p]) ++p; ++p; }
        if (fl & 2) p += 2;
        if (p >= d.size()) return false;
        Inflate z(d, p, out, maxOut);
        return z.run();
    }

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

inline bool parseXml(const std::string& x, Pad* pads, std::string& why)
{
    const size_t t = x.find("<Program type=\"");
    if (t == std::string::npos) { why = "NOT A PROGRAM FILE"; return false; }
    if (x.compare(t + 15, 5, "Drum\"") != 0 && x.compare(t + 15, 5, "Clip\"") != 0) { why = "NOT A DRUM KIT"; return false; }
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
                in.layers.push_back(y);
                q = le;
            }
            pads[n - 1] = finish(in);
        }
        p = end;
    }
    return true;
}

// What a program file is, for the list: 1 = drum kit, 0 = something else (an instrument), -1 = can't be read.
inline int kindOf(const std::string& path)
{
    std::vector<uint8_t> raw, text;
    if (!mpc::readFile(path, raw) || raw.size() < 8 || raw.size() > (64u << 20)) return -1;
    if (raw[0] == '<')
    {
        const std::string x(raw.begin(), raw.begin() + (long)std::min(raw.size(), (size_t)65536));
        const size_t t = x.find("<Program type=\"");
        return t == std::string::npos ? -1 : x.compare(t + 15, 5, "Drum\"") == 0 || x.compare(t + 15, 5, "Clip\"") == 0;
    }
    if (!Inflate::gunzip(raw, text, 128u << 20)) return -1;
    size_t p = 0;
    for (int line = 0; line < 5; ++line) { while (p < text.size() && text[p] != '\n') ++p; ++p; }
    if (p >= text.size()) return -1;
    const char* b = reinterpret_cast<const char*>(text.data());
    JsonKit j(b + p, b + text.size());
    return !j.run() || j.type < 0 ? -1 : j.type == 0;
}

// Reads the program at `path`. Pads without a sample have an empty `sample`.
inline bool load(const std::string& path, Pad* pads, std::string& why)
{
    std::vector<uint8_t> raw;
    why = "CAN'T READ THIS KIT";
    if (!mpc::readFile(path, raw) || raw.size() < 8 || raw.size() > (64u << 20)) return false;
    if (raw[0] == '<') return parseXml(std::string(raw.begin(), raw.end()), pads, why);
    std::vector<uint8_t> text;
    if (!Inflate::gunzip(raw, text, 128u << 20)) return false;
    size_t p = 0;
    for (int line = 0; line < 5; ++line) { while (p < text.size() && text[p] != '\n') ++p; ++p; }
    if (p >= text.size()) return false;
    const char* b = reinterpret_cast<const char*>(text.data());
    JsonKit j(b + p, b + text.size());
    if (!j.run()) return false;
    if (j.type != 0) { why = "NOT A DRUM KIT"; return false; }
    for (int i = 0; i < 16; ++i) pads[i] = finish(j.inst[i]);
    return true;
}

} // namespace kit
