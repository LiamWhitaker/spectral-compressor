#include "PluginEditor.h"
#include <BinaryData.h>

#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace
{
    std::vector<std::byte> toBytes (const char* data, int size)
    {
        auto* p = reinterpret_cast<const std::byte*> (data);
        return { p, p + size };
    }
}

// Set by CMake (-DWEBGAIN_DEV_SERVER=ON, i.e. deploy.ps1 -Dev). Dev builds load the page from
// the Vite dev server for hot reload; normal builds serve the UI embedded in the binary.
#ifndef WEBGAIN_DEV_SERVER
 #define WEBGAIN_DEV_SERVER 0
#endif
static const juce::String kDevServerUrl { "http://localhost:5173" };

namespace
{
    // Every parameter the processor has, in order. All of ours are ranged (AudioParameterFloat).
    std::vector<juce::RangedAudioParameter*> rangedParameters (juce::AudioProcessor& processor)
    {
        std::vector<juce::RangedAudioParameter*> result;
        for (auto* param : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                result.push_back (ranged);
        return result;
    }

    std::vector<std::unique_ptr<juce::WebSliderRelay>> makeRelays (juce::AudioProcessor& processor)
    {
        std::vector<std::unique_ptr<juce::WebSliderRelay>> result;
        for (auto* param : rangedParameters (processor))
            result.push_back (std::make_unique<juce::WebSliderRelay> (param->getParameterID()));
        return result;
    }
}

WebGainEditor::WebGainEditor (WebGainProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      relays (makeRelays (p)),
      webView (createWebOptions())
{
    // relays was built from the same list, in the same order.
    const auto params = rangedParameters (p);
    for (size_t i = 0; i < params.size(); ++i)
        attachments.push_back (std::make_unique<juce::WebSliderParameterAttachment> (*params[i], *relays[i], nullptr));

    addAndMakeVisible (webView);

#if WEBGAIN_DEV_SERVER
    webView.goToURL (kDevServerUrl);
#else
    webView.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
#endif

    setSize (1280, 720);
    startTimerHz (30);
}

WebGainEditor::~WebGainEditor()
{
    stopTimer();
}

void WebGainEditor::timerCallback()
{
    // Send linear peak levels, keyed by metering point:
    // { input: {l, r}, output: {l, r}, sidechain: {l, r} }.
    // The page converts to dB and handles the smoothing/falloff.
    auto peaksFor = [this] (WebGainProcessor::Meter meter)
    {
        auto* channels = new juce::DynamicObject();
        channels->setProperty ("l", processor.getAndResetPeak (meter, 0));
        channels->setProperty ("r", processor.getAndResetPeak (meter, 1));
        return juce::var (channels);
    };

    auto* levels = new juce::DynamicObject();
    levels->setProperty ("input", peaksFor (WebGainProcessor::Meter::input));
    levels->setProperty ("output", peaksFor (WebGainProcessor::Meter::output));
    levels->setProperty ("sidechain", peaksFor (WebGainProcessor::Meter::sidechain));

    // Does nothing while the plugin window is hidden.
    webView.emitEventIfBrowserIsVisible ("levels", juce::var (levels));

    // Per-band levels in dB for the spectrum display:
    // { centres: [Hz...], input: [dB...], output: [dB...], sidechain: [dB...] }, one entry per band.
    // The band centres go with every update, so a freshly (re)loaded page never misses them.
    auto& tap        = processor.getSpectrumTap();
    const int nBands = tap.numBands();
    auto readSignal  = [&tap, nBands] (spectral::SpectrumTap::Signal signal)
    {
        juce::Array<juce::var> values;
        values.ensureStorageAllocated (nBands);
        for (int b = 0; b < nBands; ++b)
            values.add (tap.readAndReset (signal, b));
        return values;
    };
    juce::Array<juce::var> centres;
    for (int b = 0; b < nBands; ++b)
        centres.add (tap.centreHz (b));

    auto* spectrum = new juce::DynamicObject();
    spectrum->setProperty ("centres", centres);
    spectrum->setProperty ("input", readSignal (spectral::SpectrumTap::input));
    spectrum->setProperty ("output", readSignal (spectral::SpectrumTap::output));
    spectrum->setProperty ("sidechain", readSignal (spectral::SpectrumTap::sidechain));
    webView.emitEventIfBrowserIsVisible ("spectrum", juce::var (spectrum));
}

juce::WebBrowserComponent::Options WebGainEditor::createWebOptions()
{
    using Options = juce::WebBrowserComponent::Options;

    // In dev mode the page comes from another origin, which must be allowed to use our resources.
    // (Don't allow external origins in release builds.)
#if WEBGAIN_DEV_SERVER
    std::optional<juce::String> allowedOrigin = juce::URL (kDevServerUrl).getOrigin();
#else
    std::optional<juce::String> allowedOrigin;
#endif

    auto options = Options {}
                       .withBackend (Options::Backend::webview2)
                       .withWinWebView2Options (Options::WinWebView2 {}.withUserDataFolder (
                           juce::File::getSpecialLocation (juce::File::SpecialLocationType::tempDirectory)))
                       .withNativeIntegrationEnabled();

    for (auto& relay : relays)
        options = options.withOptionsFrom (*relay);

    return options
        // JS calls this to hand a key press back to the host (see ui/src/main.js)
        .withNativeFunction (
            "forwardKey",
            [this] (const juce::Array<juce::var>& args, juce::WebBrowserComponent::NativeFunctionCompletion done)
            {
                if (args.size() > 0)
                    forwardKeyToHost (args[0]);
                done (juce::var());
            })
        .withResourceProvider ([this] (const auto& url) { return getResource (url); }, allowedOrigin);
}

void WebGainEditor::resized()
{
    webView.setBounds (getLocalBounds());
}

// The web view owns keyboard focus, so the host never sees keystrokes typed while it's focused.
// The page sends them here and we re-post them as native key messages to the host's window.
void WebGainEditor::forwardKeyToHost (const juce::var& key)
{
#if JUCE_WINDOWS
    auto* peer = getPeer();
    if (peer == nullptr)
        return;

    // Our window is embedded in the host's; walk up to the host's own window.
    auto ourWindow  = static_cast<HWND> (peer->getNativeHandle());
    HWND hostWindow = ::GetAncestor (ourWindow, GA_ROOTOWNER);
    if (hostWindow == nullptr)
        return;

    const bool isDown   = key["type"].toString() == "down";
    const bool isRepeat = (bool) key["repeat"];
    const bool isAlt    = (bool) key["alt"];
    const auto vk       = (UINT) (int) key["keyCode"];
    if (vk == 0)
        return;

    // Build the lParam Windows expects: repeat count, scan code, and a few flags.
    LPARAM lParam = 1 | ((LPARAM)::MapVirtualKeyW (vk, MAPVK_VK_TO_VSC) << 16);

    const bool isExtended = (vk >= VK_PRIOR && vk <= VK_DELETE) || vk == VK_RCONTROL || vk == VK_RMENU;
    // Aligned on purpose: it reads as a table of flag bits.
    // clang-format off
    if (isExtended)         lParam |= (LPARAM) 1 << 24;
    if (isAlt)              lParam |= (LPARAM) 1 << 29;
    if (isDown && isRepeat) lParam |= (LPARAM) 1 << 30;
    if (! isDown)           lParam |= ((LPARAM) 1 << 30) | ((LPARAM) 1 << 31);

    const UINT msg = isAlt ? (isDown ? WM_SYSKEYDOWN : WM_SYSKEYUP)
                           : (isDown ? WM_KEYDOWN    : WM_KEYUP);
    // clang-format on

    ::PostMessageW (hostWindow, msg, (WPARAM) vk, lParam);
#else
    juce::ignoreUnused (key);
#endif
}

// Called by the web view whenever the page requests a file (html, js, ...).
std::optional<WebGainEditor::Resource> WebGainEditor::getResource (const juce::String& url)
{
    const auto path = url == "/" ? juce::String ("/index.html") : url;

    if (path == "/index.html")
        return Resource { toBytes (BinaryData::index_html, BinaryData::index_htmlSize), "text/html" };

    // Vite bundles everything (including JUCE's bridge) into these two files.
    if (path == "/app.js")
        return Resource { toBytes (BinaryData::app_js, BinaryData::app_jsSize), "text/javascript" };

    if (path == "/app.css")
        return Resource { toBytes (BinaryData::app_css, BinaryData::app_cssSize), "text/css" };

    return std::nullopt;
}
