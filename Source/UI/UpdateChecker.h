#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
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

        // Why the check was started. The two differ in how eager they are:
        // the user pressing the button always gets a fresh answer, while the
        // automatic check is rate-limited process-wide so a host restoring
        // twenty instances of the plugin makes one request, not twenty.
        enum class Trigger { manual, launch };

        UpdateChecker() : juce::Thread ("CueUpdateCheck") {}
        ~UpdateChecker() override;

        // Kick off a check. For Trigger::manual, onComplete is always invoked
        // exactly once on the message thread - including when a check is
        // already in flight, which reports back as a failure rather than
        // leaving the caller waiting on a callback that never arrives.
        // For Trigger::launch it runs only if a check actually happens: a
        // recent result, or another instance already checking, means silence.
        void check (std::function<void (Result)> onComplete,
                    Trigger trigger = Trigger::manual);

        static juce::String currentVersion() { return CUERACK_VERSION; }

        // Returns >0 if a>b, <0 if a<b, 0 if equal. Public for unit testing.
        static int compareVersions (const juce::String& a, const juce::String& b);

    private:
        void run() override;
        static juce::String cleanTag (const juce::String&);

        // Turns an HTTP status into something a user can act on. A private or
        // renamed repository answers 404 exactly like one with no releases, so
        // the distinction has to be spelled out rather than guessed at.
        static juce::String describeHttpFailure (int statusCode);

        std::function<void (Result)> callback;

        // Earliest time (ms since epoch) another automatic check may run.
        // Process-wide: editors come and go, and every one of them would
        // otherwise check on the way in. A successful check stands for a day;
        // a failed one is retried sooner, since "offline right now" is a state
        // that clears itself.
        static std::atomic<juce::int64>& nextAutoCheckTime();

        static constexpr juce::int64 kAutoCheckIntervalMs = (juce::int64) 24 * 60 * 60 * 1000;
        static constexpr juce::int64 kRetryIntervalMs     = (juce::int64) 15 * 60 * 1000;

        // The in-flight request, so the destructor can cancel a stalled read
        // instead of letting stopThread() time out and kill the thread by
        // force. Only ever touched under the lock.
        juce::CriticalSection requestLock;
        juce::WebInputStream* activeRequest = nullptr;

        JUCE_DECLARE_WEAK_REFERENCEABLE (UpdateChecker)
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
    };
}
