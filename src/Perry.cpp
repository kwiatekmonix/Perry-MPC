// Perry - a bass fuzz for the MPC by Ml Dean.
//
// The fuzz is a component-level model of the dual op-amp fuzz circuit of the
// late 1970s (values from a published replica schematic):
//   inverting input stage -> Sallen-Key low-pass with gain -> sustain pot ->
//   diode clipper -> passive tone stack -> volume
// Around it: clean blend, switchable crossover and a noise gate.
//
// "Auto Focus" spreads the fuzz towards the low end: two high shelves cut ahead
// of and behind the fuzz, plus a low shelf. The less Blend, the lower the fuzz
// sits; with more Blend it moves back up.

#include "mpc_plugin.h"

#include <cmath>
#include <cstring>

namespace {

enum ParamIndex { kVolume = 0, kBlend, kTone, kSustain, kGate, kHpf, kLpf, kXover, kInput, kVoice, kMids, kFocus, kNumParams };

constexpr int    kOS    = 4;
constexpr int    kTaps  = 16;
constexpr int    kFir   = kOS * kTaps;
constexpr int    kDelay = 16;                 // dry delay: the FIR pair takes 15.75 samples
constexpr int    kBlock = 64;
constexpr double kPi    = 3.14159265358979323846;
constexpr float  kRail  = 3.3f;               // op-amp swing around the 4.5 V bias, volts
constexpr float  kMidTrim = -3.6f;          // dB at Mids 10: keeps the fuzz equally loud
constexpr float  kWet   = 0.36f;              // puts the fuzz level next to the clean level

// 1.0 full scale = 1 V at the input jack.

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline float run(float x)
    {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set(double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = (float)(B0 / A0); b1 = (float)(B1 / A0); b2 = (float)(B2 / A0);
        a1 = (float)(A1 / A0); a2 = (float)(A2 / A0);
    }
    void butter(double f, double fs, bool high)          // 2nd order Butterworth
    {
        double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / std::sqrt(2.0);
        double k = high ? (1 + c) / 2 : (1 - c) / 2;
        set(k, high ? -2 * k : 2 * k, k, 1 + al, -2 * c, 1 - al);
    }
    void highpass1(double f, double fs)
    {
        double k = std::tan(kPi * f / fs);
        set(1, -1, 0, 1 + k, k - 1, 0);
    }
    void lowShelf(double f, double db, double fs)
    {
        double A = std::pow(10.0, db / 40), w = 2 * kPi * f / fs, c = std::cos(w);
        double k = 2 * std::sqrt(A) * std::sin(w) / std::sqrt(2.0);
        set(A * ((A + 1) - (A - 1) * c + k), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - k),
            (A + 1) + (A - 1) * c + k, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - k);
    }
    void peak(double f, double q, double db, double fs)
    {
        double A = std::pow(10.0, db / 40), w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void highShelf(double f, double db, double fs)
    {
        double A = std::pow(10.0, db / 40), w = 2 * kPi * f / fs, c = std::cos(w);
        double k = 2 * std::sqrt(A) * std::sin(w) / std::sqrt(2.0);
        set(A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k),
            (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
    }
    void lowpass1(double f, double fs)
    {
        double k = std::tan(kPi * f / fs);
        set(k, k, 0, 1 + k, k - 1, 0);
    }
};

// Feedback stage with diodes: v / 470k + 2 Is sinh(v / (3 n Vt)) = input current.
struct DiodeTable
{
    static constexpr int kSize = 2048;
    static constexpr float kMaxI = 1.0e-3f;
    float v[kSize + 2];
    void build()
    {
        const double Is = 2.52e-9, nvt = 3 * 1.752 * 0.02585, R = 470e3;
        for (int k = 0; k < kSize + 2; ++k)
        {
            double u = (double)k / kSize, i = u * u * u * u * kMaxI;
            double lo = 0, hi = 4;
            for (int it = 0; it < 60; ++it)
            {
                double m = 0.5 * (lo + hi);
                if (m / R + 2 * Is * std::sinh(m / nvt) > i) hi = m; else lo = m;
            }
            v[k] = (float)lo;
        }
    }
    inline float operator()(float i) const
    {
        float a = std::fabs(i);
        float y = v[kSize];
        if (a < kMaxI)
        {
            float p = std::sqrt(std::sqrt(a * (1.0f / kMaxI))) * kSize;
            int k = (int)p;
            y = v[k] + (p - k) * (v[k + 1] - v[k]);
        }
        return i < 0 ? -y : y;
    }
};

// Component values
constexpr double R4 = 10e3, R5 = 47e3;

// Parts that differ between the two voices. "Original" is the schematic;
// "Bass" moves the resonance, the tone stack and the treble roll-off down.
struct Voice
{
    double c2, c3;          // Sallen-Key capacitors: where the second stage peaks
    double clipLp;          // Hz, capacitor across the diode stage
    double r12, c9;         // tone stack
    double topLp;           // Hz, extra 2nd order low-pass after the stack (0 = none)
    double lowDb;           // dB, low shelf at 150 Hz after the stack
    float level;            // keeps both voices about equally loud
    double midDb;           // dB, broad peak at 900 Hz: attack and presence
};
constexpr Voice kOriginal{10e-9, 4.7e-9, 22600.0, 1.2e3, 0.1e-6, 0.0, 0.0, 1.0f, 0.0};
constexpr Voice kBass{18e-9, 8.2e-9, 2200.0, 2.2e3, 0.1e-6, 6500.0, 6.0, 1.08f, 0.0};
constexpr float  kGain1 = 330.0f / 56.0f;                 // R3 / R2
constexpr float  kGain2 = 1.0f + 560.0f / 62.0f;          // 1 + R6 / R7
constexpr double R8 = 47, R9 = 8.2e3, Rsus = 10e3;
constexpr double C7 = 1e-6, C8 = 0.1e-6, R11 = 5.6e3, Rtone = 10e3, Rvol = 100e3;

// The tone stack solved as a small circuit (trapezoidal capacitors).
struct ToneStack
{
    float m[4][4] = {};                       // inverse of the node matrix
    float g7 = 0, g8 = 0, g9 = 0;
    void setTone(double t, double fs, const Voice& v)   // t: 0 dark .. 1 bright
    {
        const double G7 = 2 * C7 * fs, G8 = 2 * C8 * fs, G9 = 2 * v.c9 * fs;
        const double yh = 1.0 / ((1 - t) * Rtone + 50), yl = 1.0 / (t * Rtone + 50);
        double a[4][8] = {                    // nodes: a, H, L, wiper
            {G7 + 1 / R11, 0, -1 / R11, 0},
            {0, G8 + 1 / v.r12 + yh, 0, -yh},
            {-1 / R11, 0, 1 / R11 + G9 + yl, -yl},
            {0, -yh, -yl, yh + yl + 1 / Rvol}};
        for (int r = 0; r < 4; ++r) a[r][4 + r] = 1;
        for (int c = 0; c < 4; ++c)           // Gauss-Jordan; the matrix is diagonally dominant
        {
            const double d = a[c][c];
            for (int k = 0; k < 8; ++k) a[c][k] /= d;
            for (int r = 0; r < 4; ++r)
            {
                if (r == c) continue;
                const double f = a[r][c];
                for (int k = 0; k < 8; ++k) a[r][k] -= f * a[c][k];
            }
        }
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) m[r][c] = (float)a[r][4 + c];
        g7 = (float)G7; g8 = (float)G8; g9 = (float)G9;
    }
};

struct Channel
{
    Biquad fPre, fPost, fLow, xhp, xlp, hp1, hp5, lp6, top, low, mid, mLo, mPeak, mHi;
    double sk2 = 0, sk3 = 0;                  // Sallen-Key capacitor memory
    float h7 = 0, h8 = 0, h9 = 0;             // tone stack capacitor memory
    float up[2 * kTaps] = {}, down[2 * kFir] = {}, dry[kDelay] = {};
    int upPos = 0, downPos = 0, dryPos = 0;
};

} // namespace

class Perry : public mpc::Plugin
{
public:
    Perry() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam("volume",  "Volume",  0.0f, 10.0f, 5.5f, "", 1));
        addParam(mpc::floatParam("blend",   "Blend",   0.0f, 10.0f, 2.0f, "", 1));
        addParam(mpc::floatParam("tone",    "Tone",    0.0f, 10.0f, 2.0f, "", 1));
        addParam(mpc::floatParam("sustain", "Sustain", 0.0f, 10.0f, 1.0f, "", 1));
        addParam(mpc::floatParam("gate",    "Gate",    0.0f, 10.0f, 3.0f, "", 1));
        addParam(mpc::logParam  ("hpf",     "HPF",   115.0f, 1000.0f,  250.0f, "Hz", 0));
        addParam(mpc::logParam  ("lpf",     "LPF",    60.0f, 10000.0f, 250.0f, "Hz", 0));
        addParam(mpc::boolParam ("xover",   "Crossover", false));
        addParam(mpc::floatParam("input",   "Input", -24.0f, 24.0f, -2.0f, "dB", 1));
        addParam(mpc::choiceParam("voice",  "Voice", {"Original", "Bass"}, 1));
        addParam(mpc::floatParam("mids",   "Mids",    0.0f, 10.0f, 3.0f, "", 1));
        addParam(mpc::boolParam ("focus",  "Auto Focus", false));
        diodes_.build();
        buildFir();
    }

    void prepare(double sampleRate, int) override
    {
        fs_ = sampleRate;
        envFall_ = (float)std::exp(-1.0 / (0.060 * fs_));
        openRate_ = (float)(1.0 - std::exp(-1.0 / (0.001 * fs_)));
        closeRate_ = (float)(1.0 - std::exp(-1.0 / (0.050 * fs_)));
        reset();
    }

    void reset() override
    {
        const double f = fs_ * kOS;
        for (Channel& c : ch_)
        {
            c = Channel();
            c.hp1.highpass1(19.0, f);          // C1, R2
            c.hp5.highpass1(3.5, f);           // C5, R9
        }
        env_ = 0; gateGain_ = 1; want_ = 1; tick_ = 0; same_ = true;
        updateTargets();
        in_ = inT_; level_ = levelT_; blend_ = blendT_; sus_ = susT_; tone_ = toneT_;
        hpf_ = lpf_ = -1;
        updateFilters();
        setVoice(getInt(kVoice));
        focus_ = getBool(kFocus);
        amount_ = -1;
        updateFocus();
        mids_ = midsT_;
        updateMids();
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int nch = mpc::clamp(ctx.numOutputs, 0, 2);
        if (nch == 0) return;
        const float* src[2];
        for (int c = 0; c < 2; ++c)
            src[c] = (ctx.inputs && c < ctx.numInputs) ? ctx.inputs[c] : nullptr;
        updateTargets();
        const float gate = get(kGate);
        const float thr = gate > 0.05f ? std::pow(10.0f, (-70.0f + 4.0f * gate) / 20.0f) : 0.0f;
        const bool xover = getBool(kXover);
        if (getInt(kVoice) != voice_) setVoice(getInt(kVoice));

        float in[2][kBlock], g[kBlock], wet[kBlock];
        for (int start = 0; start < ctx.numFrames; start += kBlock)
        {
            const int n = ctx.numFrames - start < kBlock ? ctx.numFrames - start : kBlock;
            bool mono = nch == 2;
            for (int i = 0; i < n; ++i)
            {
                in_ += 0.02f * (inT_ - in_);
                float key = 0;
                for (int c = 0; c < nch; ++c)
                {
                    float x = src[c] ? src[c][start + i] : 0.0f;
                    if (!(x > -16.0f && x < 16.0f)) x = 0.0f;       // also catches NaN
                    in[c][i] = x * in_;
                    if (std::fabs(in[c][i]) > key) key = std::fabs(in[c][i]);
                }
                if (nch == 2) mono = mono && in[0][i] == in[1][i];
                env_ = key > env_ ? key : env_ * envFall_;
                if ((tick_++ & 15) == 0)
                    want_ = (thr <= 0.0f || env_ >= thr) ? 1.0f : std::pow(env_ / thr, 1.8f);
                gateGain_ += (want_ > gateGain_ ? openRate_ : closeRate_) * (want_ - gateGain_);
                if (gateGain_ < 1.0e-5f) gateGain_ = 0.0f;
                g[i] = gateGain_;
            }

            updateFilters();
            sus_ += 0.25f * (susT_ - sus_);
            if (std::fabs(toneT_ - tone_) > 0.002f)
            {
                tone_ += 0.25f * (toneT_ - tone_);
                stack_.setTone(tone_, fs_ * kOS, *v_);
            }
            if (std::fabs(midsT_ - mids_) > 0.001f)
            {
                mids_ += 0.25f * (midsT_ - mids_);
                updateMids();
            }
            const float l0 = level_, b0 = blend_;
            level_ += 0.25f * (levelT_ - level_);
            blend_ += 0.25f * (blendT_ - blend_);
            const float dl = (level_ - l0) / n, db = (blend_ - b0) / n;
            if (getBool(kFocus) != focus_)
            {
                focus_ = !focus_;
                amount_ = -1;
                for (Channel& c : ch_) { c.fPre.z1 = c.fPre.z2 = c.fPost.z1 = c.fPost.z2 = c.fLow.z1 = c.fLow.z2 = 0; }
            }
            updateFocus();

            const bool once = mono && same_;
            for (int c = 0; c < (once ? 1 : nch); ++c)
            {
                Channel& s = ch_[c];
                fuzz(s, in[c], wet, n, xover);
                float* out = ctx.outputs[c] + start;
                for (int i = 0; i < n; ++i)
                {
                    float d = s.dry[s.dryPos];
                    s.dry[s.dryPos] = in[c][i];
                    s.dryPos = (s.dryPos + 1) % kDelay;
                    const float low = s.xlp.run(d + 1.0e-18f);   // keeps running so switching is clean
                    if (xover) d = low;
                    const float b = b0 + db * i;
                    out[i] = (d * (1.0f - b) + s.mHi.run(s.mPeak.run(s.mLo.run(wet[i]))) * midGain_ * kWet * v_->level * b) * (xover ? 1.7f : 1.0f) * g[i] * (l0 + dl * i);
                }
            }
            if (once)
            {
                ch_[1] = ch_[0];
                std::memcpy(ctx.outputs[1] + start, ctx.outputs[0] + start, sizeof(float) * n);
            }
            same_ = mono && (once || same_);
        }
    }

private:
    // "Mids": 0 leaves the circuit alone, 10 is fitted to a mid-forward digital take on the same fuzz.
    void updateMids()
    {
        for (Channel& c : ch_)
        {
            c.mLo.lowShelf(90.0, -9.6 * mids_, fs_);
            c.mPeak.peak(500.0, 0.3, 10.2 * mids_, fs_);
            c.mHi.highShelf(2470.0, -10.0 * mids_, fs_);
        }
        midGain_ = std::pow(10.0f, kMidTrim * mids_ / 20.0f);
    }

    // Auto Focus: Blend 2 or less = lowest, Blend 10 = highest, in between a straight line.
    void updateFocus()
    {
        if (!focus_) return;
        const float k = mpc::clamp((blend_ - 0.2f) / 0.8f, 0.0f, 1.0f);
        if (std::fabs(k - amount_) < 0.002f) return;
        amount_ = k;
        const double f = fs_ * kOS;
        for (Channel& c : ch_)
        {
            c.fPre.highShelf(300.0, -(18.0 - 6.0 * k), f);
            c.fPost.highShelf(1200.0, -(12.0 - 3.0 * k), f);
            c.fLow.lowShelf(200.0, 4.0 - 4.0 * k, f);
        }
    }

    void setVoice(int index)
    {
        voice_ = index;
        v_ = index ? &kBass : &kOriginal;
        const double f = fs_ * kOS;
        for (Channel& c : ch_)
        {
            c.lp6.lowpass1(v_->clipLp, f);
            if (v_->topLp > 0) c.top.butter(v_->topLp, f, false);
            c.low.lowShelf(150.0, v_->lowDb, f);
            c.mid.peak(900.0, 0.8, v_->midDb, f);
        }
        stack_.setTone(tone_, f, *v_);
    }

    void updateTargets()
    {
        inT_ = std::pow(10.0f, get(kInput) / 20.0f);
        const float v = get(kVolume) / 10.0f;                       // audio taper, 1.0 at 5
        levelT_ = (std::pow(10.0f, 2.0f * v) - 1.0f) / 9.0f;
        blendT_ = get(kBlend) / 10.0f;
        midsT_ = get(kMids) / 10.0f;
        susT_ = get(kSustain) / 10.0f;
        toneT_ = get(kTone) / 10.0f;
    }

    void updateFilters()
    {
        const float h = get(kHpf), l = get(kLpf);
        if (h == hpf_ && l == lpf_) return;
        hpf_ = h; lpf_ = l;
        for (Channel& c : ch_)
        {
            c.xhp.butter(h, fs_ * kOS, true);
            c.xlp.butter(l, fs_, false);
        }
    }

    void buildFir()
    {
        double sum = 0;
        for (int i = 0; i < kFir; ++i)
        {
            double t = i - (kFir - 1) / 2.0, x = 2 * kPi * 0.115 * t;
            double s = t == 0 ? 1.0 : std::sin(x) / x;
            double w = 0.42 - 0.5 * std::cos(2 * kPi * (i + 0.5) / kFir) + 0.08 * std::cos(4 * kPi * (i + 0.5) / kFir);
            fir_[i] = (float)(s * w); sum += s * w;
        }
        for (float& h : fir_) h = (float)(h / sum);
    }

    void fuzz(Channel& s, const float* in, float* out, int n, bool xover)
    {
        const double fs = fs_ * kOS, g2 = 2 * v_->c2 * fs, g3 = 2 * v_->c3 * fs;
        const double alpha = 1 + R5 * g2, G = 1 / R4 + 1 / R5 + g3, den = 1.0 / (alpha * G - 1 / R5);
        const double p1 = g3 * den, solve = 1.0 / (1.0 - kGain2 * p1);
        const double rb = sus_ * Rsus + R8, rt = (1 - sus_) * Rsus;
        const float thev = (float)(rb / (Rsus + R8));
        const float toCurrent = (float)(1.0 / (rt * rb / (Rsus + R8) + R9));
        const ToneStack& t = stack_;
        const bool focus = focus_;

        for (int i = 0; i < n; ++i)
        {
            s.upPos = s.upPos ? s.upPos - 1 : kTaps - 1;
            s.up[s.upPos] = s.up[s.upPos + kTaps] = in[i];
            for (int p = 0; p < kOS; ++p)
            {
                float x = 0;
                for (int k = 0; k < kTaps; ++k) x += fir_[p + k * kOS] * s.up[s.upPos + k];
                x = x * kOS + 1.0e-15f;
                const float hi = s.xhp.run(x);
                if (xover) x = hi;

                // stage 1
                float pre = s.hp1.run(x);
                if (focus) pre = s.fPre.run(pre);
                const float v1 = -mpc::clamp(kGain1 * pre, -kRail, kRail);

                // stage 2: Sallen-Key with the op-amp rails inside the loop
                const double beta = R5 * s.sk2;
                const double p0 = (v1 / R4 + s.sk3 + beta * G) * den;
                double v2 = kGain2 * p0 * solve;
                v2 = v2 > kRail ? kRail : (v2 < -kRail ? -kRail : v2);
                const double vp = p0 + p1 * v2, n1 = alpha * vp - beta;
                s.sk2 = 2 * g2 * vp - s.sk2;
                s.sk3 = 2 * g3 * (n1 - v2) - s.sk3;

                // sustain pot and diode stage
                const float cur = s.hp5.run((float)v2 * thev) * toCurrent;
                const float v3 = s.lp6.run(-diodes_(cur));

                // tone stack
                const float b0 = t.g7 * v3 - s.h7, b1 = t.g8 * v3 - s.h8, b2 = s.h9;
                const float va = t.m[0][0] * b0 + t.m[0][1] * b1 + t.m[0][2] * b2;
                const float vh = t.m[1][0] * b0 + t.m[1][1] * b1 + t.m[1][2] * b2;
                const float vl = t.m[2][0] * b0 + t.m[2][1] * b1 + t.m[2][2] * b2;
                const float vw = t.m[3][0] * b0 + t.m[3][1] * b1 + t.m[3][2] * b2;
                s.h7 = 2 * t.g7 * (v3 - va) - s.h7;
                s.h8 = 2 * t.g8 * (v3 - vh) - s.h8;
                s.h9 = 2 * t.g9 * vl - s.h9;

                s.downPos = s.downPos ? s.downPos - 1 : kFir - 1;
                float post = v_->topLp > 0 ? s.mid.run(s.low.run(s.top.run(vw))) : vw;
                if (focus) post = s.fLow.run(s.fPost.run(post));
                s.down[s.downPos] = s.down[s.downPos + kFir] = post;
            }
            float y = 0;
            const float* z = s.down + s.downPos;
            for (int k = 0; k < kFir; ++k) y += fir_[k] * z[k];
            out[i] = y;
        }
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Perry";
        info.vendor       = "Ml Dean";
        info.uniqueId     = MPC_FOURCC('M', 'i', 'E', 'U');
        info.version      = 1300;
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.tailSamples  = 4410;
        return info;
    }

    Channel ch_[2];
    ToneStack stack_;
    DiodeTable diodes_;
    const Voice* v_ = &kBass;
    int voice_ = 1;
    float fir_[kFir];
    double fs_ = 44100.0;
    float in_ = 1, inT_ = 1, level_ = 1, levelT_ = 1, blend_ = 0.5f, blendT_ = 0.5f;
    float sus_ = 0.5f, susT_ = 0.5f, tone_ = 0.5f, toneT_ = 0.5f, hpf_ = -1, lpf_ = -1;
    float env_ = 0, envFall_ = 0, gateGain_ = 1, want_ = 1, openRate_ = 1, closeRate_ = 1;
    unsigned tick_ = 0;
    bool same_ = true;
    float mids_ = 0, midsT_ = 0, midGain_ = 1;
    bool focus_ = false;
    float amount_ = -1;
};

MPC_PLUGIN_ENTRY(Perry)
