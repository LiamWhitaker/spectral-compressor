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

    // One relay per plugin parameter, named by its parameter ID; the page finds them with
    // Juce.getSliderState("<id>"). Declaration order matters: the relays must exist before the
    // web view is built (they're registered in its options), and the attachments, which
    // connect each relay to its parameter, must be destroyed before the web view.
    std::vector<std::unique_ptr<juce::WebSliderRelay>> relays;
    juce::WebBrowserComponent webView;
    std::vector<std::unique_ptr<juce::WebSliderParameterAttachment>> attachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WebGainEditor)
};
