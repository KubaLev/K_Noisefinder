// "New version available": once a day, as the window opens, the newest version number is looked up online. Nothing is downloaded or installed, and the request says nothing about anybody.
// The same file serves K_Noisefinder and K_Tape. Without internet, or with any odd answer, it stays silent.
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>

class NfUpdates : private juce::Thread
{
public:
    static constexpr const char* page = "https://kubalev.github.io/K_Noisefinder/";             // what a click opens: always this one, never something from the answer
    static constexpr const char* list = "https://kubalev.github.io/K_Noisefinder/versions.txt";  // one line for each plugin: its name, a space, its version

    NfUpdates(const juce::String& plugin, const juce::String& version, const juce::File& own) : juce::Thread(plugin + " news"), name(plugin), mine(version), folder(own)
    {
        read();
    }
    ~NfUpdates() override
    {
        signalThreadShouldExit(); { const juce::ScopedLock sl(guard); if (stream != nullptr) stream->cancel(); }
        stopThread(10000);
    }

    void look()                                                     // on the message thread; does something once a day at most
    {
        const auto today = juce::Time::currentTimeMillis() / 86400000;
        if (! wanted || day == today || isThreadRunning()) return;
        day = today; write(); startThread();
    }
    bool on() const { return wanted; }
    void setOn(bool o) { wanted = o; write(); if (o) look(); }
    bool news() const { const juce::ScopedLock sl(guard); return wanted && newer(latest, mine); }
    std::function<void()> changed;                                  // called on this class's own thread

    static bool isVersion(const juce::String& v) { return v.isNotEmpty() && v.length() <= 12 && v.containsOnly("0123456789.") && ! v.startsWithChar('.') && ! v.endsWithChar('.') && ! v.contains(".."); }
    static bool newer(const juce::String& a, const juce::String& b)
    {
        if (! isVersion(a) || ! isVersion(b)) return false;
        const auto x = juce::StringArray::fromTokens(a, ".", ""), y = juce::StringArray::fromTokens(b, ".", "");
        for (int i = 0; i < juce::jmax(x.size(), y.size()); ++i) { const auto p = x[i].getLargeIntValue(), q = y[i].getLargeIntValue(); if (p != q) return p > q; }
        return false;
    }
    static juce::String find(const juce::String& text, const juce::String& plugin)
    {
        for (auto l : juce::StringArray::fromLines(text)) { l = l.trim(); if (l.startsWith(plugin + " ")) { const auto v = l.substring(plugin.length() + 1).trim(); if (isVersion(v)) return v; } }
        return {};
    }

private:
    void run() override
    {
        juce::String from(list);
       #if NF_TEST
        from = juce::SystemStats::getEnvironmentVariable("K_NOISEFINDER_VERSIONS", ""); if (from.isEmpty()) return;      // the checks never ask the real page by accident
       #endif
        auto s = std::make_unique<juce::WebInputStream>(juce::URL(from), false);
        s->withConnectionTimeout(8000).withNumRedirectsToFollow(3).withExtraHeaders("User-Agent: " + name);
        { const juce::ScopedLock sl(guard); if (threadShouldExit()) return; stream = s.get(); }
        juce::String v;
        if (s->connect(nullptr) && s->getStatusCode() == 200)
        {
            char b[2049] = {}; int n = 0; while (n < 2048 && ! threadShouldExit()) { const int got = s->read(b + n, 2048 - n); if (got <= 0) break; n += got; }
            for (int i = 0; i < n; ++i) if (b[i] < 9 || b[i] > 126) b[i] = '?';
            v = find(juce::String(b, (size_t) n), name);
        }
        { const juce::ScopedLock sl(guard); stream = nullptr; }
        if (threadShouldExit() || v.isEmpty()) return;
        { const juce::ScopedLock sl(guard); latest = v; } write();
        if (changed) changed();
    }
    juce::File file() const { return folder.getChildFile("updates.txt"); }
    void read()
    {
        if (file().getSize() > 1000) return;
        for (auto& l : juce::StringArray::fromLines(file().loadFileAsString()))
        {
            const auto v = l.fromFirstOccurrenceOf(" ", false, false).trim();
            if (l.startsWith("look ")) wanted = v != "no"; else if (l.startsWith("day ")) day = v.getLargeIntValue(); else if (l.startsWith("latest ") && isVersion(v)) latest = v;
        }
    }
    void write()
    {
        const juce::ScopedLock sl(guard); folder.createDirectory();
        file().replaceWithText(juce::String("look ") + (wanted ? "yes" : "no") + "\nday " + juce::String(day.load()) + "\nlatest " + latest + "\n");
    }
    const juce::String name, mine; const juce::File folder; juce::String latest; std::atomic<bool> wanted { true }; std::atomic<juce::int64> day { 0 };
    juce::CriticalSection guard; juce::WebInputStream* stream = nullptr;
};
