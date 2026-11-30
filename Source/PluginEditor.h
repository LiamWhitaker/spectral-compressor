#pragma once

#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

class WebGainEditor : public juce::AudioProcessorEditor,
                      private juce::Timer
{
public:
    explicit WebGainEditor (WebGainProcessor&);
    ~WebGainEditor() override;

    void resized() override;

private:
    // Runs ~30x/second on the message thread: reads the meter and sends it to the page.
    void timerCallback() override;

    using Resource = juce::WebBrowserComponent::Resource;
    juce::WebBrowserComponent::Options createWebOptions();
    std::optional<Resource> getResource (const juce::String& url);
    void forwardKeyToHost (const juce::var& key);

    WebGainProcessor& processor;

    // Declaration order matters: the relay must exist before the web view
    // is built (it's registered in the options), and the attachment must be
    // destroyed before the web view.
    juce::WebSliderRelay gainRelay { "gain" };
    juce::WebBrowserComponent webView;
    juce::WebSliderParameterAttachment gainAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WebGainEditor)
};
