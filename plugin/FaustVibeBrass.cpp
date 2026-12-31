#include "FaustVibeBrass.h"
#include "IPlug_include_in_plug_src.h"
#if IPLUG_EDITOR
#include "BrassView.h"
#endif

using namespace vibebrass;

namespace {
constexpr int kStateVersion = 1;
}

FaustVibeBrass::FaustVibeBrass(const InstanceInfo &info) : iplug::Plugin(info, MakeConfig(kParameters, 1)) {
    for (int k = 0; k < kParameters; ++k) {
        const Parameter &x = parameter(k);
        IParam *p = GetParam(k);
        if (!x.choices.empty()) {
            // An instrument takes some milliseconds to make: it is not for an automation
            p->InitEnum(x.name.c_str(), int(x.usual), int(x.choices.size()), "", k >= kInstrumentOf ? IParam::kFlagCannotAutomate : 0);
            for (std::size_t i = 0; i < x.choices.size(); ++i) p->SetDisplayText(double(i), x.choices[i].c_str());
        } else {
            const double u = unit(k);
            p->InitDouble(x.name.c_str(), x.usual / u, x.low / u, x.high / u, x.step / u, x.unit);
            if (x.low == kSilence) p->SetDisplayText(x.low, "off");
        }
    }
#if IPLUG_EDITOR
    mMakeGraphicsFunc = [&] { return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT)); };
    mLayoutFunc = [&](IGraphics *g) { layoutBrass(*g, *this); };
#endif
}

void FaustVibeBrass::OnParamChange(int index) { host.set(index, unit(index) * GetParam(index)->Value()); }

void FaustVibeBrass::give(int index, double value) {
    IParam *p = GetParam(index);
    const double normalized = p->ToNormalized(p->Constrain(value / unit(index)));
    if (normalized == p->GetNormalized()) return;
    BeginInformHostOfParamChangeFromUI(index);
    SendParameterValueFromUI(index, normalized);
    EndInformHostOfParamChangeFromUI(index);
    SendParameterValueFromDelegate(index, normalized, true);
}

void FaustVibeBrass::OnIdle() {
    host.refresh();
    if (GetLatency() != host.latency()) SetLatency(host.latency());
    for (int k = 0; k < kParameters; ++k) {            // what MIDI or the demonstration moved: the host and the window follow
        if (!host.moved(k)) continue;
        IParam *p = GetParam(k);
        p->Set(host.get(k) / unit(k));
        InformHostOfParamChange(k, p->GetNormalized());
        SendParameterValueFromDelegate(k, p->GetNormalized(), true);
    }
}

// The parameters, then the MIDI controllers that were chosen
bool FaustVibeBrass::SerializeState(IByteChunk &chunk) const {
    const int count = NParams(), movable = kMovable;
    chunk.Put(&kStateVersion);
    chunk.Put(&count);
    if (!SerializeParams(chunk)) return false;
    chunk.Put(&movable);
    for (int k = 0; k < movable; ++k) {
        const int controller = host.band().assignments().of(k);
        chunk.Put(&controller);
    }
    return true;
}

int FaustVibeBrass::UnserializeState(const IByteChunk &chunk, int start) {
    int version = 0, count = 0, movable = 0, at = chunk.Get(&version, start);
    if (at < 0 || version != kStateVersion) return -1;
    at = chunk.Get(&count, at);
    if (at < 0 || count < 0 || count > 10000) return -1;
    for (int k = 0; k < count; ++k) {                  // a session made before a parameter existed has fewer of them
        double value = 0;
        if ((at = chunk.Get(&value, at)) < 0) return -1;
        if (k < NParams() && std::isfinite(value)) GetParam(k)->Set(value);
    }
    for (int k = count; k < NParams(); ++k) GetParam(k)->SetToDefault();
    OnParamReset(kPresetRecall);
    at = chunk.Get(&movable, at);
    if (at < 0 || movable < 0 || movable > 10000) return -1;
    host.band().assignments().clear();
    for (int k = 0; k < movable; ++k) {
        int controller = 0;
        if ((at = chunk.Get(&controller, at)) < 0) return -1;
        if (k < kMovable) host.band().assignments().assign(k, controller);
    }
    host.refresh();                                    // an offline render that follows has its musicians
    return at;
}

#if IPLUG_DSP
void FaustVibeBrass::OnReset() {
    host.prepare(GetSampleRate(), GetBlockSize());
    SetLatency(host.latency());
}

void FaustVibeBrass::ProcessMidiMsg(const IMidiMsg &msg) { host.midi(msg.mOffset, msg.mStatus, msg.mData1, msg.mData2); }

void FaustVibeBrass::ProcessBlock(sample **, sample **out, int frames) {
    if (GetRenderingOffline()) host.refresh();         // there is time, and the window may sleep
    host.process(out[0], out[1], frames);
}
#endif
