#pragma once

#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

class WebGainEditor : public juce::AudioProcessorEditor
{
public:
    explicit WebGainEditor (WebGainProcessor&);
    ~WebGainEditor() override = default;

    void resized() override;

private:
    using Resource = juce::WebBrowserComponent::Resource;
    std::optional<Resource> getResource (const juce::String& url);

    WebGainProcessor& processor;

    // Declaration order matters: the relay must exist before the web view
    // is built (it's registered in the options), and the attachment must be
    // destroyed before the web view.
    juce::WebSliderRelay gainRelay { "gain" };
    juce::WebBrowserComponent webView;
    juce::WebSliderParameterAttachment gainAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WebGainEditor)
};
