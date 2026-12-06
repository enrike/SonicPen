// SPDX-License-Identifier: GPL-3.0-or-later
#include "SonicEngine.h"

#include <algorithm>
#include <cmath>

namespace sonicpen
{

static constexpr double TWO_PI = 6.283185307179586;

SonicEngine::SonicEngine()
{
    float mx = 0;
    for (int i = 0; i <= TN; ++i)
    {
        const double x = (double) i / TN * TWO_PI;
        sinT[(size_t) i] = (float) std::sin (x);
        double v = 0;
        for (int h = 1; h <= 9; ++h) v += std::sin (x * h) / std::pow ((double) h, 1.15) * (h % 2 ? 1.0 : 0.55);
        richT[(size_t) i] = (float) v;
        mx = std::max (mx, (float) std::abs (v));
    }
    for (auto& v : richT) v /= mx;
    prepare (44100);
}

float SonicEngine::rnd()
{
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (float) ((double) seed / 4294967295.0) * 2.0f - 1.0f;
}

void SonicEngine::prepare (double sampleRate)
{
    sr = sampleRate > 0 ? sampleRate : 44100;
    for (int b = 0; b < MAX_BANDS; ++b)
    {
        lph[(size_t) b] = (rnd() * 0.5f + 0.5f) * 6.283f;
        lr[(size_t) b] = (float) ((0.12 + (rnd() * 0.5 + 0.5) * 0.8) * 6.283 / sr);
        ph[(size_t) b] = rnd() * 0.5 + 0.5;
        aL[(size_t) b] = aR[(size_t) b] = 0;
    }
    vL.fill (0); vR.fill (0); vf.fill (220);
    for (auto& s : str) { s.on = false; s.b.fill (0); }
    numPend = 0;
}

void SonicEngine::sync (double p)
{
    last = d != nullptr && d->T > 1 ? std::min (d->T - 1, (int) std::floor (p * d->T)) - 1 : -1;
}

void SonicEngine::setScore (const ScoreData* s)
{
    d = s;
    if (d != nullptr && last >= d->T) last = d->T - 1;
    numPend = 0;
}

void SonicEngine::play()
{
    playing = true;
    ended = false;
    if (pos >= 1) pos = 0;
    sync (pos);
}

void SonicEngine::stop() { playing = false; }

void SonicEngine::seek (double p)
{
    pos = std::clamp (p, 0.0, 1.0);
    sync (pos);
}

void SonicEngine::scrub (bool on, double p)
{
    if (on && ! scrubbing) { pos = p; sync (p); }
    scrubbing = on;
    st = p;
}

void SonicEngine::allNotesOff()
{
    for (auto& s : str) { s.on = false; s.b.fill (0); s.z = 0; }
    numPend = 0;
}

void SonicEngine::process (float* L, float* R, int n, const EngineParams& p)
{
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);
    if (d == nullptr) return;
    cur = p;
    for (int o = 0; o < n; o += 32) block (L, R, o, std::min (32, n - o), p);
    for (int i = 0; i < n; ++i) { L[i] = std::tanh (L[i]); R[i] = std::tanh (R[i]); }
}

void SonicEngine::block (float* L, float* R, int o, int m, const EngineParams& p)
{
    const int T = d->T;
    const bool act = playing || scrubbing;
    wrap = false;
    if (act)
    {
        if (scrubbing) pos += (st - pos) * 0.06;
        else
        {
            pos += m / (sr * std::max (0.1f, p.dur));
            if (pos >= 1)
            {
                if (p.loop || T == 1) { pos -= 1; wrap = true; }
                else { pos = 1; playing = false; ended = true; }
            }
        }
        trig (p);
    }
    for (int i = numPend - 1; i >= 0; --i)
    {
        auto& q = pend[(size_t) i];
        q.wait -= (float) m;
        if (q.wait <= 0)
        {
            if (q.note * 5 + 3 < (int) d->onD.size()) note (q.note * 5, p);
            pend[(size_t) i] = pend[(size_t) (numPend - 1)];
            --numPend;
        }
    }
    int t0 = 0, t1 = 0;
    float fr = 0;
    if (T > 1)
    {
        double x = pos * T - 0.5;
        x = std::clamp (x, 0.0, (double) (T - 1));
        t0 = (int) x;
        t1 = std::min (T - 1, t0 + 1);
        fr = (float) (x - t0);
    }
    // 30 ms fade-out when stopping (2 ms fade-in): the voices keep their last reading while the gate closes
    const bool sound = act || gate > 0;
    if (p.src == 0) lines (L, R, o, m, t0, t1, fr, sound, p);
    else { vL.fill (0); vR.fill (0); }
    if (p.src == 1 || p.src == 2) spec (L, R, o, m, t0, t1, fr, sound, p.src == 2, p);
    else { aL.fill (0); aR.fill (0); }
    if (sound)
    {
        const float up = (float) (1.0 / (0.002 * sr)), down = (float) (1.0 / (0.03 * sr));
        for (int i = 0; i < m; ++i)
        {
            gate = act ? std::min (1.0f, gate + up) : std::max (0.0f, gate - down);
            L[o + i] *= gate; R[o + i] *= gate;
        }
        // closed: forget the voices' levels, or the next block would ramp them down again unattenuated
        if (! act && gate <= 0) { vL.fill (0); vR.fill (0); aL.fill (0); aR.fill (0); }
    }
    pluck (L, R, o, m);
}

void SonicEngine::trig (const EngineParams& p)
{
    if (p.src != 3) return;
    const int T = d->T;
    if (T == 1)
    {
        if (last == -1 || wrap)
        {
            last = 0;
            int q = 0;
            for (int j = d->onI[0]; j < d->onI[1] && numPend < MAX_PENDING; ++j, ++q)
                pend[(size_t) numPend++] = { (float) (q * sr * 0.09), j };
        }
        return;
    }
    const int step = std::min (T - 1, (int) std::floor (pos * T));
    if (step == last) return;
    if (scrubbing)
    {
        const int dir = step > last ? 1 : -1;
        int s = last, c = 0;
        while (s != step && c < 12) { s += dir; if (s >= 0) fire (s); ++c; }
    }
    else
    {
        int s = last, c = 0;
        while (s != step && c < T) { s = (s + 1) % T; fire (s); ++c; }
    }
    last = step;
    (void) p;
}

void SonicEngine::fire (int s)
{
    if (s < 0 || s >= d->T) return;
    for (int j = d->onI[(size_t) s]; j < d->onI[(size_t) s + 1]; ++j) note (j * 5, cur);
}

void SonicEngine::note (int i, const EngineParams& p)
{
    const auto& D = d->onD;
    const float f = D[(size_t) i], a = D[(size_t) i + 1], pan = D[(size_t) i + 2], tm = D[(size_t) i + 3];
    Str* s = nullptr;
    int old = -1;
    for (auto& x : str)
    {
        if (! x.on) { s = &x; break; }
        if (x.age > old) { old = x.age; s = &x; }
    }
    const float br = std::min (1.0f, p.bright * 0.8f + tm * 0.45f);
    s->br = br;
    s->a = 0.45f + 0.53f * br;
    float Dl = (float) (sr / f) - (1 - s->a) / s->a;
    Dl = std::clamp (Dl, 2.0f, 4000.0f);
    s->D = Dl;
    const float Tr = 0.25f + p.ring * p.ring * 7.0f;
    s->dec = (float) std::pow (0.001, 1.0 / (f * Tr));
    s->b.fill (0);
    s->z = 0;
    s->exc = (int) std::ceil (Dl);
    s->amp = std::min (1.0f, a) * 0.9f;
    const float g = (pan + 1) * 0.7853982f;
    s->gl = std::cos (g); s->gr = std::sin (g);
    s->on = true; s->age = 0; s->e = 1; s->nz = 0;
}

void SonicEngine::pluck (float* L, float* R, int o, int m)
{
    for (auto& s : str)
    {
        if (! s.on) continue;
        auto& b = s.b;
        const float D = s.D, a = s.a, dec = s.dec, k = 0.15f + 0.85f * s.br;
        int w = s.w;
        float z = s.z, e = s.e, nzv = s.nz;
        for (int i = 0; i < m; ++i)
        {
            const float rp = (float) w - D;
            const int fl = (int) std::floor (rp);
            const float f = rp - (float) fl;
            const int i0 = fl & (STRING_LEN - 1);
            const float x = b[(size_t) i0] + (b[(size_t) ((i0 + 1) & (STRING_LEN - 1))] - b[(size_t) i0]) * f;
            z = a * x + (1 - a) * z;
            float inp = 0;
            if (s.exc > 0) { nzv += (rnd() - nzv) * k; inp = nzv * s.amp; s.exc--; }
            b[(size_t) w] = z * dec + inp;
            w = (w + 1) & (STRING_LEN - 1);
            L[o + i] += z * s.gl * 0.45f;
            R[o + i] += z * s.gr * 0.45f;
            const float az = std::abs (z);
            e = az > e ? az : e * 0.9996f;
        }
        s.w = w; s.z = z; s.e = e; s.nz = nzv;
        s.age += m;
        if (e < 1.5e-4f && s.exc <= 0) s.on = false;
    }
}

void SonicEngine::lines (float* L, float* R, int o, int m, int t0, int t1, float fr, bool act, const EngineParams& p)
{
    float e2 = 0;
    for (int v = 0; v < V; ++v)
    {
        const size_t i0 = (size_t) (t0 * V + v), i1 = (size_t) (t1 * V + v);
        const float a0 = d->va[i0], a1 = d->va[i1];
        const float a = act ? a0 + (a1 - a0) * fr : 0.0f;
        vtg[(size_t) v] = a0 < 0.01f ? d->vf[i1] : a1 < 0.01f ? d->vf[i0] : d->vf[i0] + (d->vf[i1] - d->vf[i0]) * fr;
        const size_t near = a0 >= a1 ? i0 : i1;
        va[(size_t) v] = a; vpn[(size_t) v] = d->vp[near]; vt[(size_t) v] = d->vt[near];
        e2 += a * a;
    }
    const float nt = 0.42f / std::sqrt (std::max (1.0f, e2));
    norm += (nt - norm) * 0.3f;
    const float coef = 0.0015f + 0.96f * std::pow (1 - p.glide, 3.0f);
    for (int v = 0; v < V; ++v)
    {
        const size_t vi = (size_t) v;
        const float g = (vpn[vi] + 1) * 0.7853982f;
        const float nl = va[vi] * norm * std::cos (g), nr = va[vi] * norm * std::sin (g);
        const float ol = vL[vi], orr = vR[vi];
        if (ol < 1e-5f && orr < 1e-5f) vf[vi] = vtg[vi];
        else vf[vi] += (vtg[vi] - vf[vi]) * coef;
        if (ol < 1e-5f && orr < 1e-5f && nl < 1e-5f && nr < 1e-5f) { vL[vi] = nl; vR[vi] = nr; continue; }
        const float fq = std::max (1.0f, vf[vi]);
        const float mix = std::min (1.0f, p.tone + vt[vi] * 0.8f) * std::min (1.0f, 2500.0f / fq);
        const double inc = fq / sr;
        double phv = vph[vi];
        float al = ol, ar = orr;
        const float dl = (nl - ol) / (float) m, dr = (nr - orr) / (float) m;
        for (int i = 0; i < m; ++i)
        {
            phv += inc; if (phv >= 1) phv -= 1;
            const double x = phv * TN;
            const int k = (int) x;
            const float u = (float) (x - k);
            const float s1 = sinT[(size_t) k] + (sinT[(size_t) k + 1] - sinT[(size_t) k]) * u;
            const float s2 = richT[(size_t) k] + (richT[(size_t) k + 1] - richT[(size_t) k]) * u;
            const float y = s1 + (s2 - s1) * mix;
            L[o + i] += y * al; R[o + i] += y * ar;
            al += dl; ar += dr;
        }
        vph[vi] = phv; vL[vi] = nl; vR[vi] = nr;
    }
}

void SonicEngine::spec (float* L, float* R, int o, int m, int t0, int t1, float fr, bool act, bool breath, const EngineParams& p)
{
    const int B = std::min (d->B, (int) MAX_BANDS);
    const size_t w0 = (size_t) (t0 * d->B), w1 = (size_t) (t1 * d->B);
    float e2 = 0;
    for (int b = 0; b < B; ++b)
    {
        const size_t bi = (size_t) b;
        float a = act ? d->amp[w0 + bi] + (d->amp[w1 + bi] - d->amp[w0 + bi]) * fr : 0.0f;
        if (a > 0 && p.shimmer > 0)
        {
            lph[bi] += lr[bi] * (float) m;
            if (lph[bi] > 6.2831853f) lph[bi] -= 6.2831853f;
            a *= 1 - p.shimmer * 0.5f * (1 + std::sin (lph[bi]));
        }
        const float pan = d->pan[w0 + bi] + (d->pan[w1 + bi] - d->pan[w0 + bi]) * fr;
        const float tm = d->tim[w0 + bi] + (d->tim[w1 + bi] - d->tim[w0 + bi]) * fr;
        jt[bi] = breath ? 1.0f : tm;
        const float g = (pan + 1) * 0.7853982f;
        tL[bi] = a * std::cos (g); tR[bi] = a * std::sin (g);
        e2 += a * a;
    }
    for (int b = B; b < MAX_BANDS; ++b) { aL[(size_t) b] = 0; aR[(size_t) b] = 0; }
    const float nt = 0.4f / std::sqrt (std::max (1.0f, e2));
    norm += (nt - norm) * 0.3f;
    const float nm = norm;
    for (int b = 0; b < B; ++b)
    {
        const size_t bi = (size_t) b;
        const float ol = aL[bi], orr = aR[bi], nl = tL[bi] * nm, nr = tR[bi] * nm;
        if (ol < 1e-5f && orr < 1e-5f && nl < 1e-5f && nr < 1e-5f) { aL[bi] = nl; aR[bi] = nr; continue; }
        double inc = d->f[bi] / sr;
        if (jt[bi] > 0.01f)
        {
            nz[bi] = nz[bi] * 0.4f + rnd();
            inc *= 1 + jt[bi] * d->bw[bi] * nz[bi] * 1.4f;
        }
        double phv = ph[bi];
        float al = ol, ar = orr;
        const float dl = (nl - ol) / (float) m, dr = (nr - orr) / (float) m;
        for (int i = 0; i < m; ++i)
        {
            phv += inc;
            if (phv >= 1) phv -= 1;
            if (phv < 0) phv += 1;
            const double x = phv * TN;
            const int k = std::clamp ((int) x, 0, TN - 1);
            const float y = sinT[(size_t) k] + (sinT[(size_t) k + 1] - sinT[(size_t) k]) * (float) (x - k);
            L[o + i] += y * al; R[o + i] += y * ar;
            al += dl; ar += dr;
        }
        ph[bi] = phv; aL[bi] = nl; aR[bi] = nr;
    }
}

} // namespace sonicpen
