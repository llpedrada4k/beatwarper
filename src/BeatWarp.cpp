// BeatWarp - an OpenFX plugin for DaVinci Resolve (and other OFX hosts)
// that chops, stutters, slows and reverses video in sync with a BPM,
// in the spirit of time-remapping audio plugins.

#include <cmath>
#include <memory>
#include <algorithm>
#include <string>

#include "ofxsImageEffect.h"
#include "ofxsMultiThread.h"
#include "ofxsProcessing.H"

#include "BeatWarpPresets.h"

#define kPluginName "BeatWarp"
#define kPluginGrouping "BeatWarp"
#define kPluginDescription \
    "Rhythmic time remapping for video: stutter, slowed, tape stop, reverse, " \
    "glitch, gate, scratch and boomerang, synced to a BPM."
#define kPluginIdentifier "com.beatwarp.ofx.BeatWarp"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 0

#define kParamPreset "preset"
#define kParamBPM "bpm"
#define kParamCycle "cycle"
#define kParamOffset "offset"
#define kParamMix "mix"
#define kParamGateAmount "gateAmount"
#define kParamGateSmooth "gateSmooth"
#define kParamGateTransparent "gateTransparent"
#define kParamFrameBlend "frameBlend"

static const double kCycleBeats[] = { 1.0, 2.0, 4.0, 8.0 };
static const char* const kCycleNames[] = {
    "1 beat (1/4 bar)", "2 beats (1/2 bar)", "4 beats (1 bar)", "8 beats (2 bars)"
};

using namespace OFX;

////////////////////////////////////////////////////////////////////////////////
// Pixel processor

class BeatWarpProcessorBase : public ImageProcessor {
protected:
    Image* _imgA = nullptr;   // source frame (floor)
    Image* _imgB = nullptr;   // next source frame, for blending (optional)
    Image* _orig = nullptr;   // unwarped frame, for mix (optional)
    float _wB = 0.f;
    float _mix = 1.f;
    float _gate = 1.f;
    bool _gateAlpha = false;

public:
    explicit BeatWarpProcessorBase(ImageEffect& e) : ImageProcessor(e) {}

    void setImages(Image* a, Image* b, Image* orig)
    {
        _imgA = a;
        _imgB = b;
        _orig = orig;
    }
    void setValues(float wB, float mix, float gate, bool gateAlpha)
    {
        _wB = wB;
        _mix = mix;
        _gate = gate;
        _gateAlpha = gateAlpha;
    }
};

template <class PIX, int nComp, int maxValue>
class BeatWarpProcessor : public BeatWarpProcessorBase {
public:
    explicit BeatWarpProcessor(ImageEffect& e) : BeatWarpProcessorBase(e) {}

    void multiThreadProcessImages(OfxRectI win) override
    {
        for (int y = win.y1; y < win.y2; ++y) {
            if (_effect.abort())
                break;
            PIX* dst = (PIX*)_dstImg->getPixelAddress(win.x1, y);
            if (!dst)
                continue;
            for (int x = win.x1; x < win.x2; ++x, dst += nComp) {
                const PIX* pa = _imgA ? (const PIX*)_imgA->getPixelAddress(x, y) : nullptr;
                const PIX* pb = _imgB ? (const PIX*)_imgB->getPixelAddress(x, y) : nullptr;
                const PIX* po = _orig ? (const PIX*)_orig->getPixelAddress(x, y) : nullptr;
                for (int c = 0; c < nComp; ++c) {
                    float v = pa ? float(pa[c]) : 0.f;
                    if (pb)
                        v += (float(pb[c]) - v) * _wB;
                    const bool isAlpha = (nComp == 4 && c == 3);
                    if (!isAlpha || _gateAlpha)
                        v *= _gate;
                    if (po)
                        v = float(po[c]) + (v - float(po[c])) * _mix;
                    dst[c] = toPix(v);
                }
            }
        }
    }

private:
    static inline PIX toPix(float v)
    {
        if (maxValue == 1)
            return PIX(v); // float: keep HDR / out-of-range values
        v = std::min(std::max(v, 0.f), float(maxValue));
        return PIX(v + 0.5f);
    }
};

////////////////////////////////////////////////////////////////////////////////
// The plugin instance

class BeatWarpPlugin : public ImageEffect {
public:
    explicit BeatWarpPlugin(OfxImageEffectHandle handle)
        : ImageEffect(handle)
    {
        _dstClip = fetchClip(kOfxImageEffectOutputClipName);
        _srcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
        _preset = fetchChoiceParam(kParamPreset);
        _bpm = fetchDoubleParam(kParamBPM);
        _cycle = fetchChoiceParam(kParamCycle);
        _offset = fetchDoubleParam(kParamOffset);
        _mix = fetchDoubleParam(kParamMix);
        _gateAmount = fetchDoubleParam(kParamGateAmount);
        _gateSmooth = fetchDoubleParam(kParamGateSmooth);
        _gateTransparent = fetchBooleanParam(kParamGateTransparent);
        _frameBlend = fetchBooleanParam(kParamFrameBlend);
    }

    void render(const RenderArguments& args) override;
    bool isIdentity(const IsIdentityArguments& args, Clip*& identityClip, double& identityTime) override;
    void getFramesNeeded(const FramesNeededArguments& args, FramesNeededSetter& frames) override;

private:
    double sourceTime(double t, double& gate);
    template <class PIX, int nComp, int maxValue>
    void renderT(const RenderArguments& args);

    Clip* _dstClip;
    Clip* _srcClip;
    ChoiceParam* _preset;
    DoubleParam* _bpm;
    ChoiceParam* _cycle;
    DoubleParam* _offset;
    DoubleParam* _mix;
    DoubleParam* _gateAmount;
    DoubleParam* _gateSmooth;
    BooleanParam* _gateTransparent;
    BooleanParam* _frameBlend;
};

// Maps an output frame time to the source frame time to show.
double BeatWarpPlugin::sourceTime(double t, double& gate)
{
    int preset = 0, cycleIdx = 2;
    _preset->getValueAtTime(t, preset);
    _cycle->getValueAtTime(t, cycleIdx);
    cycleIdx = std::min(std::max(cycleIdx, 0), 3);
    const double bpm = std::max(1.0, _bpm->getValueAtTime(t));
    const double smooth = _gateSmooth->getValueAtTime(t);

    double fps = _srcClip->getFrameRate();
    if (!(fps > 0.0))
        fps = getFrameRate();
    if (!(fps > 0.0))
        fps = 24.0;

    const double framesPerBeat = 60.0 / bpm * fps;
    const double L = kCycleBeats[cycleIdx] * framesPerBeat;
    const double off = _offset->getValueAtTime(t) * framesPerBeat;

    const double tt = t - off;
    const double c = std::floor(tt / L);
    const double x = tt / L - c;

    BeatWarp::Sample s = BeatWarp::evalPreset(preset, x, smooth);
    const double amount = _gateAmount->getValueAtTime(t);
    gate = 1.0 - amount * (1.0 - s.gate);

    double src = (c + s.pos) * L + off;
    OfxRangeD r = _srcClip->getFrameRange();
    if (r.max >= r.min)
        src = std::min(std::max(src, r.min), r.max);
    return src;
}

bool BeatWarpPlugin::isIdentity(const IsIdentityArguments& args, Clip*& identityClip, double& identityTime)
{
    if (_mix->getValueAtTime(args.time) <= 0.0) {
        identityClip = _srcClip;
        identityTime = args.time;
        return true;
    }
    return false;
}

void BeatWarpPlugin::getFramesNeeded(const FramesNeededArguments& args, FramesNeededSetter& frames)
{
    double gate;
    const double s = sourceTime(args.time, gate);
    OfxRangeD r;
    r.min = std::floor(s);
    r.max = std::floor(s) + 1.0;
    frames.setFramesNeeded(*_srcClip, r);
    if (_mix->getValueAtTime(args.time) < 1.0) {
        OfxRangeD o = { args.time, args.time };
        frames.setFramesNeeded(*_srcClip, o);
    }
}

template <class PIX, int nComp, int maxValue>
void BeatWarpPlugin::renderT(const RenderArguments& args)
{
    std::unique_ptr<Image> dst(_dstClip->fetchImage(args.time));
    if (!dst)
        throwSuiteStatusException(kOfxStatFailed);

    double gate = 1.0;
    const double s = sourceTime(args.time, gate);
    const bool blend = _frameBlend->getValueAtTime(args.time);
    const double mix = _mix->getValueAtTime(args.time);
    const bool gateAlpha = _gateTransparent->getValueAtTime(args.time);

    double f0, w;
    if (blend) {
        f0 = std::floor(s);
        w = s - f0;
        if (w > 0.999) { f0 += 1.0; w = 0.0; }
        if (w < 0.001) w = 0.0;
    } else {
        f0 = std::floor(s + 0.5);
        w = 0.0;
    }

    std::unique_ptr<Image> a(_srcClip->fetchImage(f0));
    std::unique_ptr<Image> b;
    if (w > 0.0) {
        OfxRangeD r = _srcClip->getFrameRange();
        if (f0 + 1.0 <= r.max || r.max < r.min)
            b.reset(_srcClip->fetchImage(f0 + 1.0));
        if (!b)
            w = 0.0;
    }
    std::unique_ptr<Image> o;
    if (mix < 1.0 || !a)
        o.reset(_srcClip->fetchImage(args.time));

    Image* imgA = a ? a.get() : o.get();
    Image* imgO = (mix < 1.0) ? o.get() : nullptr;

    BeatWarpProcessor<PIX, nComp, maxValue> proc(*this);
    proc.setDstImg(dst.get());
    proc.setImages(imgA, b.get(), imgO);
    proc.setValues(float(w), float(mix), float(gate), gateAlpha);
    proc.setRenderWindow(args.renderWindow);
    proc.process();
}

void BeatWarpPlugin::render(const RenderArguments& args)
{
    const BitDepthEnum depth = _dstClip->getPixelDepth();
    const PixelComponentEnum comps = _dstClip->getPixelComponents();

    if (comps == ePixelComponentRGBA) {
        switch (depth) {
        case eBitDepthUByte:  renderT<unsigned char, 4, 255>(args); return;
        case eBitDepthUShort: renderT<unsigned short, 4, 65535>(args); return;
        case eBitDepthFloat:  renderT<float, 4, 1>(args); return;
        default: break;
        }
    } else if (comps == ePixelComponentRGB) {
        switch (depth) {
        case eBitDepthUByte:  renderT<unsigned char, 3, 255>(args); return;
        case eBitDepthUShort: renderT<unsigned short, 3, 65535>(args); return;
        case eBitDepthFloat:  renderT<float, 3, 1>(args); return;
        default: break;
        }
    } else if (comps == ePixelComponentAlpha) {
        switch (depth) {
        case eBitDepthUByte:  renderT<unsigned char, 1, 255>(args); return;
        case eBitDepthUShort: renderT<unsigned short, 1, 65535>(args); return;
        case eBitDepthFloat:  renderT<float, 1, 1>(args); return;
        default: break;
        }
    }
    throwSuiteStatusException(kOfxStatErrUnsupported);
}

////////////////////////////////////////////////////////////////////////////////
// Factory

mDeclarePluginFactory(BeatWarpFactory, {}, {});

void BeatWarpFactory::describe(ImageEffectDescriptor& desc)
{
    desc.setLabels(kPluginName, kPluginName, kPluginName);
    desc.setPluginGrouping(kPluginGrouping);
    desc.setPluginDescription(kPluginDescription);

    desc.addSupportedContext(eContextFilter);
    desc.addSupportedContext(eContextGeneral);

    desc.addSupportedBitDepth(eBitDepthUByte);
    desc.addSupportedBitDepth(eBitDepthUShort);
    desc.addSupportedBitDepth(eBitDepthFloat);

    desc.setSingleInstance(false);
    desc.setHostFrameThreading(false);
    desc.setSupportsMultiResolution(true);
    desc.setSupportsTiles(true);
    desc.setTemporalClipAccess(true); // we read frames other than the current one
    desc.setRenderTwiceAlways(false);
    desc.setSupportsMultipleClipPARs(false);
    desc.setRenderThreadSafety(eRenderFullySafe);
}

void BeatWarpFactory::describeInContext(ImageEffectDescriptor& desc, ContextEnum /*context*/)
{
    ClipDescriptor* src = desc.defineClip(kOfxImageEffectSimpleSourceClipName);
    src->addSupportedComponent(ePixelComponentRGBA);
    src->addSupportedComponent(ePixelComponentRGB);
    src->addSupportedComponent(ePixelComponentAlpha);
    src->setTemporalClipAccess(true);
    src->setSupportsTiles(true);
    src->setIsMask(false);

    ClipDescriptor* dst = desc.defineClip(kOfxImageEffectOutputClipName);
    dst->addSupportedComponent(ePixelComponentRGBA);
    dst->addSupportedComponent(ePixelComponentRGB);
    dst->addSupportedComponent(ePixelComponentAlpha);
    dst->setSupportsTiles(true);

    PageParamDescriptor* page = desc.definePageParam("Controls");

    {
        ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamPreset);
        p->setLabels("Preset", "Preset", "Preset");
        std::string hint = "Rhythmic pattern applied to each cycle:\n";
        for (int i = 0; i < BeatWarp::kNumPresets; ++i) {
            p->appendOption(BeatWarp::kPresetNames[i]);
            hint += std::string(BeatWarp::kPresetNames[i]) + " - " + BeatWarp::kPresetHints[i] + "\n";
        }
        p->setHint(hint);
        p->setDefault(0);
        p->setAnimates(true);
        page->addChild(*p);
    }
    {
        DoubleParamDescriptor* p = desc.defineDoubleParam(kParamBPM);
        p->setLabels("BPM", "BPM", "BPM");
        p->setHint("Tempo of the music the video should sync to.");
        p->setDefault(120.0);
        p->setRange(20.0, 400.0);
        p->setDisplayRange(60.0, 200.0);
        p->setIncrement(1.0);
        p->setDigits(2);
        page->addChild(*p);
    }
    {
        ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamCycle);
        p->setLabels("Cycle Length", "Cycle Length", "Cycle Length");
        p->setHint("How long one repetition of the pattern lasts. Shorter = faster, more aggressive.");
        for (int i = 0; i < 4; ++i)
            p->appendOption(kCycleNames[i]);
        p->setDefault(2);
        page->addChild(*p);
    }
    {
        DoubleParamDescriptor* p = desc.defineDoubleParam(kParamOffset);
        p->setLabels("Sync Offset (beats)", "Sync Offset", "Sync Offset");
        p->setHint("Shifts the pattern in beats so it lines up with the first beat of the music.");
        p->setDefault(0.0);
        p->setRange(-64.0, 64.0);
        p->setDisplayRange(-4.0, 4.0);
        p->setIncrement(0.25);
        p->setDigits(3);
        page->addChild(*p);
    }
    {
        DoubleParamDescriptor* p = desc.defineDoubleParam(kParamMix);
        p->setLabels("Mix", "Mix", "Mix");
        p->setHint("0 = original video, 1 = fully warped.");
        p->setDefault(1.0);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        page->addChild(*p);
    }
    {
        DoubleParamDescriptor* p = desc.defineDoubleParam(kParamGateAmount);
        p->setLabels("Gate Amount", "Gate Amount", "Gate Amount");
        p->setHint("Strength of the on/off flashes and fades used by some presets.");
        p->setDefault(1.0);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        page->addChild(*p);
    }
    {
        DoubleParamDescriptor* p = desc.defineDoubleParam(kParamGateSmooth);
        p->setLabels("Gate Smooth", "Gate Smooth", "Gate Smooth");
        p->setHint("Softens the gate edges (fraction of a 1/16 step).");
        p->setDefault(0.1);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        page->addChild(*p);
    }
    {
        BooleanParamDescriptor* p = desc.defineBooleanParam(kParamGateTransparent);
        p->setLabels("Gate to Transparent", "Gate to Transparent", "Gate to Transparent");
        p->setHint("Off: gated frames go black. On: they become transparent (shows the track below).");
        p->setDefault(false);
        page->addChild(*p);
    }
    {
        BooleanParamDescriptor* p = desc.defineBooleanParam(kParamFrameBlend);
        p->setLabels("Frame Blend", "Frame Blend", "Frame Blend");
        p->setHint("Blends neighbouring frames for smoother slow motion. Off = crisp, choppy frames.");
        p->setDefault(true);
        page->addChild(*p);
    }
}

ImageEffect* BeatWarpFactory::createInstance(OfxImageEffectHandle handle, ContextEnum /*context*/)
{
    return new BeatWarpPlugin(handle);
}

namespace OFX {
namespace Plugin {
void getPluginIDs(OFX::PluginFactoryArray& ids)
{
    static BeatWarpFactory p(kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor);
    ids.push_back(&p);
}
} // namespace Plugin
} // namespace OFX
