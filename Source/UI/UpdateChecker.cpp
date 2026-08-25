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

UpdateChecker::~UpdateChecker()
{
    // Ask the worker to stop, then cancel the HTTP request it is sitting on.
    // Without the cancel, a stalled connection outlives stopThread()'s wait and
    // JUCE kills the thread by force, mid-request.
    signalThreadShouldExit();

    {
        const juce::ScopedLock sl (requestLock);
        if (activeRequest != nullptr)
            activeRequest->cancel();
    }

    stopThread (5000);
}

juce::String UpdateChecker::describeHttpFailure (int statusCode)
{
    const juce::String repo (CUERACK_GH_OWNER "/" CUERACK_GH_REPO);

    switch (statusCode)
    {
        case 404:
            return "No published release found for " + repo + ". If that "
                   "repository is private, GitHub hides its releases from the "
                   "updater exactly as if they did not exist.";

        case 401:
        case 403:
        case 429:
            return "GitHub refused the request (HTTP " + juce::String (statusCode)
                 + "). This is usually its hourly rate limit - try again later.";

        default:
            break;
    }

    if (statusCode >= 500)
        return "GitHub is having trouble right now (HTTP " + juce::String (statusCode)
             + "). Try again later.";

    return "GitHub returned an unexpected response (HTTP " + juce::String (statusCode) + ").";
}

std::atomic<juce::int64>& UpdateChecker::nextAutoCheckTime()
{
    static std::atomic<juce::int64> next { 0 };
    return next;
}

void UpdateChecker::check (std::function<void (Result)> onComplete, Trigger trigger)
{
    const auto now = juce::Time::getCurrentTime().toMilliseconds();

    if (trigger == Trigger::launch)
    {
        // Claim the slot atomically: whichever editor gets here first does the
        // check, the rest stay quiet. run() extends the window to a full day
        // once an answer actually arrives.
        auto& next = nextAutoCheckTime();
        auto due = next.load();

        if (now < due || ! next.compare_exchange_strong (due, now + kRetryIntervalMs))
            return;
    }
    else
    {
        // A manual check is a fresh answer for everyone; no automatic one is
        // due for a day after it.
        nextAutoCheckTime().store (now + kAutoCheckIntervalMs);
    }

    if (isThreadRunning())
    {
        // A previous check is still winding down. Report instead of returning
        // silently: a manual caller has already put its button into a
        // "checking" state and is waiting for exactly one callback to take it
        // out again. An automatic check just steps aside.
        if (trigger == Trigger::manual && onComplete != nullptr)
        {
            Result busy;
            busy.currentVersion = currentVersion();
            busy.message = "A check is already running.";
            onComplete (busy);
        }
        return;
    }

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

    // GitHub rejects requests without a User-Agent; the JSON accept header
    // keeps the response stable across API versions. The request is registered
    // below so the destructor can cancel it mid-flight.
    juce::WebInputStream request (juce::URL (api), false);
    request.withExtraHeaders ("User-Agent: CUERACK-Updater/" + currentVersion() + "\r\n"
                              "Accept: application/vnd.github+json")
           .withConnectionTimeout (8000);

    struct ScopedActiveRequest
    {
        ScopedActiveRequest (UpdateChecker& o, juce::WebInputStream& r) : owner (o)
        {
            const juce::ScopedLock sl (owner.requestLock);
            owner.activeRequest = &r;
        }

        ~ScopedActiveRequest()
        {
            const juce::ScopedLock sl (owner.requestLock);
            owner.activeRequest = nullptr;
        }

        UpdateChecker& owner;
    };

    const ScopedActiveRequest scopedRequest (*this, request);

    const auto connected = request.connect (nullptr);
    const auto statusCode = connected ? request.getStatusCode() : 0;

    if (threadShouldExit())
        return;

    if (! connected)
    {
        result.status  = Status::failed;
        result.message = "Could not reach GitHub. Check your connection and try again.";
    }
    else if (statusCode < 200 || statusCode > 299)
    {
        // A stream still arrives for 4xx/5xx, carrying an error document rather
        // than a release, so the status has to be checked before the body.
        result.status  = Status::failed;
        result.message = describeHttpFailure (statusCode);
    }
    else
    {
        const auto body = request.readEntireStreamAsString();
        const auto json = juce::JSON::parse (body);

        const auto tag = json.getProperty ("tag_name", juce::var()).toString();

        if (tag.isEmpty())
        {
            result.status  = Status::failed;
            result.message = "GitHub answered, but the reply carried no release "
                             "tag. There may be no published release yet - a git "
                             "tag on its own is not one, and drafts stay hidden.";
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

            // A real answer holds for a day, whoever asked for it.
            nextAutoCheckTime().store (juce::Time::getCurrentTime().toMilliseconds()
                                         + kAutoCheckIntervalMs);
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
