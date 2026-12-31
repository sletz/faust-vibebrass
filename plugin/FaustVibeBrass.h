#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "BrassHost.h"
#include <atomic>

// The parameters are those of the host, with the same numbers (BrassHost.h).
class FaustVibeBrass final : public iplug::Plugin {
public:
    explicit FaustVibeBrass(const iplug::InstanceInfo &info);
    void OnIdle() override;
    void OnParamChange(int index) override;
    bool SerializeState(iplug::IByteChunk &chunk) const override;
    int UnserializeState(const iplug::IByteChunk &chunk, int start) override;
#if IPLUG_DSP
    void ProcessBlock(iplug::sample **in, iplug::sample **out, int frames) override;
    void ProcessMidiMsg(const iplug::IMidiMsg &msg) override;
    void OnReset() override;
#endif
    /// A value that the window chose: the host is told. In the units of the engine.
    void give(int index, double value);
    vibebrass::BrassHost host;

    /// Between the units of the parameters and those of the engine: shares are shown in %.
    static double unit(int index) { return *vibebrass::parameter(index).unit == '%' ? 0.01 : 1.0; }
};
