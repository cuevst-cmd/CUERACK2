#pragma once

#include <juce_core/juce_core.h>
#include <functional>

// ---------------------------------------------------------------------------
// Build-time configuration (single-sourced from CMakeLists.txt via
// target_compile_definitions). Fallbacks keep the file self-contained if it
// is ever compiled outside the CMake target.
// ---------------------------------------------------------------------------
#ifndef CUERACK_VERSION
 #define CUERACK_VERSION "0.0.0"
#endif
#ifndef CUERACK_GH_OWNER
 #define CUERACK_GH_OWNER "cuevst-cmd"
#endif
#ifndef CUERACK_GH_REPO
 #define CUERACK_GH_REPO "CUERACK2"
#endif

namespace cue
{
    // =======================================================================
    // UpdateChecker — asks GitHub whether a newer release exists.
    //
    // It hits  https://api.github.com/repos/<owner>/<repo>/releases/latest
    // on a background thread, compares the release tag (e.g. "v0.2.0") to the
    // version compiled into this build, and reports the result back on the
    // message thread. Nothing is downloaded automatically — the result carries
    // the URLs so the UI can send the user to the installer.
    //
    // Lifetime-safe: owned as a member; the destructor blocks until the worker
    // thread has exited, and the async result is delivered through a
    // WeakReference so a closed editor never receives a dangling callback.
    // =======================================================================
    class UpdateChecker final : private juce::Thread
    {
    public:
        enum class Status { upToDate, updateAvailable, failed };

        struct Result
        {
            Status status = Status::failed;
            juce::String currentVersion;    // this build, e.g. "0.1.0"
            juce::String latestVersion;     // newest release tag, cleaned
            juce::String releasePageUrl;    // human-facing Releases page
            juce::String installerUrl;      // direct .pkg asset (may be empty)
            juce::String message;           // error detail when status == failed
        };

        UpdateChecker() : juce::Thread ("CueUpdateCheck") {}
        ~UpdateChecker() override { stopThread (5000); }

        // Kick off a check. onComplete is always invoked once, on the message
        // thread. Calling again while a check is in flight is a no-op.
        void check (std::function<void (Result)> onComplete);

        static juce::String currentVersion() { return CUERACK_VERSION; }

        // Returns >0 if a>b, <0 if a<b, 0 if equal. Public for unit testing.
        static int compareVersions (const juce::String& a, const juce::String& b);

    private:
        void run() override;
        static juce::String cleanTag (const juce::String&);

        std::function<void (Result)> callback;

        JUCE_DECLARE_WEAK_REFERENCEABLE (UpdateChecker)
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
    };
}
