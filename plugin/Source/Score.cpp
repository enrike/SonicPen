// SPDX-License-Identifier: GPL-3.0-or-later
#include "Score.h"

#include <climits>

namespace sonicpen
{
using namespace juce;

const std::vector<ScaleDef>& scales()
{
    static const std::vector<ScaleDef> s = {
        { "free", "Free, no snapping", {} },
        { "chromatic", "Chromatic", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
        { "major", "Major", { 0, 2, 4, 5, 7, 9, 11 } },
        { "minor", "Minor", { 0, 2, 3, 5, 7, 8, 10 } },
        { "dorian", "Dorian", { 0, 2, 3, 5, 7, 9, 10 } },
        { "lydian", "Lydian", { 0, 2, 4, 6, 7, 9, 11 } },
        { "penta", "Pentatonic", { 0, 2, 4, 7, 9 } },
        { "minpenta", "Minor pentatonic", { 0, 3, 5, 7, 10 } },
        { "hirajoshi", "Hirajoshi", { 0, 2, 3, 7, 8 } },
        { "whole", "Whole tone", { 0, 2, 4, 6, 8, 10 } },
    };
    return s;
}

String pitchClassName (int m)
{
    static const char* names[] = { "C", "C\xe2\x99\xaf", "D", "E\xe2\x99\xad", "E", "F", "F\xe2\x99\xaf", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
    return String::fromUTF8 (names[((m % 12) + 12) % 12]);
}

String noteName (int m) { return pitchClassName (m) + String ((int) std::floor (m / 12.0) - 1); }

static const std::vector<int>& stepsOf (const ReadSettings& s)
{
    const auto& sc = scales();
    return sc[(size_t) jlimit (0, (int) sc.size() - 1, s.scale)].steps;
}

bool inScale (int m, const ReadSettings& s)
{
    const auto& st = stepsOf (s);
    const int pc = (((m - s.root) % 12) + 12) % 12;
    return std::find (st.begin(), st.end(), pc) != st.end();
}

static int snap (double m, const ReadSettings& s)
{
    const int r = (int) std::round (m);
    for (int k = 0; k < 12; ++k)
    {
        int best = INT_MIN;
        for (int c : { r + k, r - k })
            if (inScale (c, s) && (best == INT_MIN || std::abs (c - m) < std::abs (best - m))) best = c;
        if (best != INT_MIN) return best;
    }
    return r;
}

double posToFreq (double pos, const ReadSettings& s)
{
    double m = s.low + pos * 12 * s.oct;
    if (! stepsOf (s).empty()) m = snap (m, s);
    return mtof (m);
}

static float weight (double f) { return (float) ((f > 250 ? std::pow (f / 250, -0.35) : 1.0) * (f < 45 ? 0.7 : 1.0)); }

Reading readImage (const Image& img, const ReadSettings& s)
{
    constexpr int A = ANA;
    Reading r;
    r.a.assign (A * A, 0.0f); r.p.assign (A * A, 0.0f); r.t.assign (A * A, 0.0f);
    const Image::BitmapData bd (img, Image::BitmapData::readOnly);
    std::vector<uint8> px ((size_t) A * A * 3);
    for (int y = 0; y < A; ++y)
        for (int x = 0; x < A; ++x)
        {
            const auto c = bd.getPixelColour (std::min (x, bd.width - 1), std::min (y, bd.height - 1));
            auto* q = &px[(size_t) (y * A + x) * 3];
            q[0] = c.getRed(); q[1] = c.getGreen(); q[2] = c.getBlue();
        }
    int ref[3] = { s.paper.getRed(), s.paper.getGreen(), s.paper.getBlue() };
    if (s.hasImage)
    {
        // the image's own background: per-channel median
        for (int ch = 0; ch < 3; ++ch)
        {
            uint32 h[256] = {};
            for (size_t i = 0; i < (size_t) A * A; ++i) h[px[i * 3 + (size_t) ch]]++;
            uint32 c = 0;
            ref[ch] = 0;
            for (int v = 0; v < 256; ++v) { c += h[v]; if (c >= (uint32) (A * A / 2)) { ref[ch] = v; break; } }
        }
    }
    const float th = s.th, cu = s.curve;
    for (int j = 0; j < A * A; ++j)
    {
        const int R = px[(size_t) j * 3], G = px[(size_t) j * 3 + 1], B = px[(size_t) j * 3 + 2];
        float v;
        if (s.read == Read::Ink)
        {
            const float dr = (float) (R - ref[0]), dg = (float) (G - ref[1]), db = (float) (B - ref[2]);
            v = std::sqrt (dr * dr + dg * dg + db * db) / 255.0f;
        }
        else
        {
            const float l = (0.2126f * R + 0.7152f * G + 0.0722f * B) / 255.0f;
            v = s.read == Read::Light ? l : 1 - l;
        }
        v = std::min (v, 1.0f);
        r.a[(size_t) j] = v <= th ? 0.0f : std::pow ((v - th) / (1 - th), cu);
        const int mx = std::max ({ R, G, B }), mn = std::min ({ R, G, B });
        const float c = (float) (mx - mn) / 255.0f;
        float pan = 0;
        if (c > 0.05f && s.colSpace)
        {
            const float dd = (float) (mx - mn);
            float h;
            if (mx == R) h = std::fmod ((G - B) / dd + 6.0f, 6.0f);
            else if (mx == G) h = (B - R) / dd + 2;
            else h = (R - G) / dd + 4;
            pan = -std::cos (h / 6.0f * MathConstants<float>::twoPi) * std::min (1.0f, c * 1.5f);
        }
        r.p[(size_t) j] = pan;
        r.t[(size_t) j] = s.colTimbre ? std::min (1.0f, c * 1.3f) : 0.0f;
    }
    return r;
}

std::unique_ptr<ScoreData> buildScore (const Reading& G, const ReadSettings& s)
{
    constexpr int A = ANA, V = ScoreData::V;
    const bool stc = s.mode == Mode::All, tb = s.mode == Mode::Down;
    auto idx = [tb] (int t, int k) { return (size_t) (tb ? t * ANA + k : (ANA - 1 - k) * ANA + t); };
    const double lo = mtof (s.low), hi = lo * std::pow (2.0, s.oct);
    const bool hasScale = ! stepsOf (s).empty();
    std::vector<double> fs;
    if (s.grid == Grid::Harmonic) { for (int h = 1; lo * h <= hi * 1.001 && fs.size() < 180; ++h) fs.push_back (lo * h); }
    else if (s.grid == Grid::Scale && hasScale) { for (int m = s.low; m <= s.low + 12 * s.oct; ++m) if (inScale (m, s)) fs.push_back (mtof (m)); }
    if (fs.empty()) for (int i = 0; i < 128; ++i) fs.push_back (lo * std::pow (2.0, s.oct * (i + 0.5) / 128));
    if (fs.size() > (size_t) SonicEngine::MAX_BANDS) fs.resize ((size_t) SonicEngine::MAX_BANDS);

    auto d = std::make_unique<ScoreData>();
    const int B = (int) fs.size();
    std::vector<double> kp ((size_t) B);
    for (int b = 0; b < B; ++b) kp[(size_t) b] = std::log2 (fs[(size_t) b] / lo) / s.oct * A;
    std::vector<int> k0 ((size_t) B), k1 ((size_t) B);
    std::vector<float> w ((size_t) B);
    d->bw.resize ((size_t) B);
    for (int b = 0; b < B; ++b)
    {
        const size_t bi = (size_t) b;
        w[bi] = weight (fs[bi]);
        const double half = B > 1 ? (b < B - 1 ? kp[bi + 1] - kp[bi] : kp[bi] - kp[bi - 1]) / 2 : A / 2.0;
        const double pr = b > 0 ? (kp[bi - 1] + kp[bi]) / 2 : kp[bi] - half;
        const double nx = b < B - 1 ? (kp[bi] + kp[bi + 1]) / 2 : kp[bi] + half;
        k0[bi] = std::max (0, std::min (A - 1, (int) std::floor (pr)));
        k1[bi] = std::max (k0[bi] + 1, std::min (A, (int) std::ceil (nx)));
        d->bw[bi] = B > 1 ? (float) ((b < B - 1 ? fs[bi + 1] / fs[bi] : fs[bi] / fs[bi - 1]) - 1) : 0.05f;
    }
    const int T = stc ? 1 : A;
    std::vector<float> ca (A), cp (A), ct (A);
    if (stc)
        for (int k = 0; k < A; ++k)
        {
            double sa = 0, sp = 0, stt = 0;
            for (int t = 0; t < A; ++t) { const auto i = idx (t, k); const double a = G.a[i]; sa += a; sp += a * G.p[i]; stt += a * G.t[i]; }
            ca[(size_t) k] = (float) std::sqrt (sa / A);
            cp[(size_t) k] = sa > 0 ? (float) (sp / sa) : 0.0f;
            ct[(size_t) k] = sa > 0 ? (float) (stt / sa) : 0.0f;
        }
    d->T = T; d->B = B;
    d->amp.assign ((size_t) (T * B), 0.0f); d->pan.assign ((size_t) (T * B), 0.0f); d->tim.assign ((size_t) (T * B), 0.0f);
    for (auto* v : { &d->vf, &d->va, &d->vp, &d->vt, &d->vk }) v->assign ((size_t) (T * V), 0.0f);
    d->onI.assign ((size_t) T + 1, 0);
    std::vector<float> onL;
    bool pOn[V] = {};
    float pK[V] = {}, pF[V];
    std::fill (pF, pF + V, (float) lo);
    const float thr = stc ? 0.05f : 0.1f;
    struct Peak { float k, a, p, t; };
    std::vector<Peak> pk;
    pk.reserve (A);
    for (int t = 0; t < T; ++t)
    {
        if (! stc)
            for (int k = 0; k < A; ++k) { const auto i = idx (t, k); ca[(size_t) k] = G.a[i]; cp[(size_t) k] = G.p[i]; ct[(size_t) k] = G.t[i]; }
        for (int b = 0; b < B; ++b)
        {
            float mx = 0, sw = 0, sp = 0, stt = 0;
            for (int k = k0[(size_t) b]; k < k1[(size_t) b]; ++k)
            {
                const float a = ca[(size_t) k];
                mx = std::max (mx, a); sw += a; sp += a * cp[(size_t) k]; stt += a * ct[(size_t) k];
            }
            const size_t j = (size_t) (t * B + b);
            d->amp[j] = mx * w[(size_t) b];
            if (sw > 0) { d->pan[j] = sp / sw; d->tim[j] = stt / sw; }
        }
        // peaks along the pitch axis -> up to V gliding voices, matched to the previous step's voices
        pk.clear();
        for (int k = 0; k < A;)
        {
            if (ca[(size_t) k] > thr)
            {
                float sw = 0, sk = 0, mx = 0, sp = 0, stt = 0;
                while (k < A && ca[(size_t) k] > thr)
                {
                    const float a = ca[(size_t) k];
                    sw += a; sk += a * k; sp += a * cp[(size_t) k]; stt += a * ct[(size_t) k]; mx = std::max (mx, a);
                    ++k;
                }
                pk.push_back ({ sk / sw, mx, sp / sw, stt / sw });
            }
            else ++k;
        }
        std::stable_sort (pk.begin(), pk.end(), [] (const Peak& x, const Peak& y) { return y.a < x.a; });
        if (pk.size() > (size_t) V) pk.resize ((size_t) V);
        bool used[V] = {};
        d->onI[(size_t) t] = (int) (onL.size() / 5);
        for (const auto& q : pk)
        {
            int best = -1;
            float bd = 1e9f;
            for (int v = 0; v < V; ++v)
                if (! used[v] && pOn[v]) { const float dd = std::abs (pK[v] - q.k); if (dd < 14 && dd < bd) { bd = dd; best = v; } }
            const float f = (float) posToFreq ((q.k + 0.5) / A, s);
            if (best < 0)
            {
                for (int v = 0; v < V; ++v) if (! used[v] && ! pOn[v]) { best = v; break; }
                if (best < 0) continue;
                onL.insert (onL.end(), { f, q.a, q.p, q.t, (q.k + 0.5f) / A });
            }
            used[best] = true;
            const size_t j = (size_t) (t * V + best);
            d->vf[j] = f; d->va[j] = q.a * weight (f); d->vp[j] = q.p; d->vt[j] = q.t; d->vk[j] = (q.k + 0.5f) / A;
            pK[best] = q.k; pF[best] = f;
        }
        for (int v = 0; v < V; ++v)
        {
            if (! used[v]) { const size_t j = (size_t) (t * V + v); d->vf[j] = pF[v]; d->vk[j] = pK[v] / A; }
            pOn[v] = used[v];
        }
    }
    d->onI[(size_t) T] = (int) (onL.size() / 5);
    d->onD = std::move (onL);
    d->f.resize ((size_t) B); d->kb.resize ((size_t) B);
    for (int b = 0; b < B; ++b) { d->f[(size_t) b] = (float) fs[(size_t) b]; d->kb[(size_t) b] = (float) (kp[(size_t) b] / A); }
    return d;
}

} // namespace sonicpen
