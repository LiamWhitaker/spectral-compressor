#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
    std::vector<std::byte> toBytes (const char* data, int size)
    {
        auto* p = reinterpret_cast<const std::byte*> (data);
        return { p, p + size };
    }
}

WebGainEditor::WebGainEditor (WebGainProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      webView (juce::WebBrowserComponent::Options{}
                   .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
                   .withWinWebView2Options (
                       juce::WebBrowserComponent::Options::WinWebView2{}
                           .withUserDataFolder (juce::File::getSpecialLocation (
                               juce::File::SpecialLocationType::tempDirectory)))
                   .withNativeIntegrationEnabled()
                   .withOptionsFrom (gainRelay)
                   .withResourceProvider ([this] (const auto& url) { return getResource (url); })),
      gainAttachment (*p.apvts.getParameter ("gain"), gainRelay, nullptr)
{
    addAndMakeVisible (webView);
    webView.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    setSize (400, 300);
}

void WebGainEditor::resized()
{
    webView.setBounds (getLocalBounds());
}

// Called by the web view whenever the page requests a file (html, js, ...).
std::optional<WebGainEditor::Resource> WebGainEditor::getResource (const juce::String& url)
{
    const auto path = url == "/" ? juce::String ("/index.html") : url;

    if (path == "/index.html")
        return Resource { toBytes (BinaryData::index_html, BinaryData::index_htmlSize), "text/html" };

    if (path == "/juce_frontend.js")
        return Resource { toBytes (BinaryData::juce_frontend_js, BinaryData::juce_frontend_jsSize),
                          "text/javascript" };

    if (path == "/check_native_interop.js")
        return Resource { toBytes (BinaryData::check_native_interop_js,
                                   BinaryData::check_native_interop_jsSize),
                          "text/javascript" };

    return std::nullopt;
}
