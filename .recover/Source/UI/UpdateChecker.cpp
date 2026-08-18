#include "UpdateChecker.h"
#include <juce_events/juce_events.h>   // juce::MessageManager::callAsync

namespace cue
{

juce::String UpdateChecker::cleanTag (const juce::String& tag)
{
    // Accept "v0.2.0", "0.2.0", "V0.2.0-beta" -> "0.2.0-beta"
    auto t = tag.trim();
    if (t.startsWithIgnoreCase ("v"))
        t = t.substring (1);
    return t;
}

int UpdateChecker::compareVersions (const juce::String& a, const juce::String& b)
{
    auto numericPart = [] (const juce::String& s)
    {
        // Drop any pre-release/build suffix ("0.2.0-beta" -> "0.2.0").
        return s.upToFirstOccurrenceOf ("-", false, false)
                .upToFirstOccurrenceOf ("+", false, false);
    };

    juce::StringArray pa, pb;
    pa.addTokens (numericPart (cleanTag (a)), ".", "");
    pb.addTokens (numericPart (cleanTag (b)), ".", "");

    const int n = juce::jmax (pa.size(), pb.size());
    for (int i = 0; i < n; ++i)
    {
        const int va = i < pa.size() ? pa[i].getIntValue() : 0;
        const int vb = i < pb.size() ? pb[i].getIntValue() : 0;
        if (va != vb)
            return va < vb ? -1 : 1;
    }
    return 0;
}

void UpdateChecker::check (std::function<void (Result)> onComplete)
{
    if (isThreadRunning())
        return;

    callback = std::move (onComplete);
    startThread();
}

void UpdateChecker::run()
{
    Result result;
    result.currentVersion = currentVersion();

    const juce::String api = "https://api.github.com/repos/"
                             + juce::String (CUERACK_GH_OWNER) + "/"
                             + juce::String (CUERACK_GH_REPO) + "/releases/latest";

    result.releasePageUrl = "https://github.com/"
                            + juce::String (CUERACK_GH_OWNER) + "/"
                            + juce::String (CUERACK_GH_REPO) + "/releases/latest";

    const juce::URL url (api);

    // GitHub rejects requests without a User-Agent. JSON accept header keeps
    // the response stable across API versions.
    const auto options =
        juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
            .withExtraHeaders ("User-Agent: CUERACK-Updater\r\n"
                               "Accept: application/vnd.github+json")
            .withConnectionTimeoutMs (8000);

    std::unique_ptr<juce::InputStream> stream (url.createInputStream (options));

    if (threadShouldExit())
        return;

    if (stream == nullptr)
    {
        result.status  = Status::failed;
        result.message = "Could not reach GitHub. Check your connection and try again.";
    }
    else
    {
        const auto body = stream->readEntireStreamAsString();
        const auto json = juce::JSON::parse (body);

        const auto tag = json.getProperty ("tag_name", juce::var()).toString();

        if (tag.isEmpty())
        {
            result.status  = Status::failed;
            result.message = "No published release found yet.";
        }
        else
        {
            result.latestVersion = cleanTag (tag);

            const auto htmlUrl = json.getProperty ("html_url", juce::var()).toString();
            if (htmlUrl.isNotEmpty())
                result.releasePageUrl = htmlUrl;

            // Find the installer asset that matches this OS for a direct
            // download link: .pkg on macOS, .exe/.msi on Windows.
           #if JUCE_WINDOWS
            const juce::StringArray installerExts { ".exe", ".msi" };
           #elif JUCE_MAC
            const juce::StringArray installerExts { ".pkg" };
           #else
            const juce::StringArray installerExts;  // Linux: no bundled installer
           #endif

            if (auto* assets = json.getProperty ("assets", juce::var()).getArray())
            {
                for (const auto& a : *assets)
                {
                    const auto name = a.getProperty ("name", juce::var()).toString();

                    bool matches = false;
                    for (const auto& ext : installerExts)
                        if (name.endsWithIgnoreCase (ext))
                        {
                            matches = true;
                            break;
                        }

                    if (matches)
                    {
                        result.installerUrl = a.getProperty ("browser_download_url", juce::var()).toString();
                        break;
                    }
                }
            }

            result.status = compareVersions (result.latestVersion, result.currentVersion) > 0
                          ? Status::updateAvailable
                          : Status::upToDate;
        }
    }

    if (threadShouldExit())
        return;

    // Deliver on the message thread; guard against the checker being destroyed
    // between now and the callback running.
    juce::WeakReference<UpdateChecker> weak (this);
    const auto cb = callback;

    juce::MessageManager::callAsync ([weak, cb, result]
    {
        if (weak != nullptr && cb)
            cb (result);
    });
}

} // namespace cue
