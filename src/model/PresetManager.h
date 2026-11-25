#pragma once
// Presets (factory + user files). Message thread only.
// User presets are XML files (*.mellonie) holding the full plugin state, in
//   ~/Documents/Mellonie/Presets        (macOS)
//   %USERPROFILE%\Documents\Mellonie\Presets   (Windows)
// The same files are accepted by mellonie-render. A preset stores the complete
// state incl. the Custom bank sounds, but NOT the pickup profile (that belongs
// to the guitar, not to the sound).

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>

namespace mellonie
{
class MellonieProcessor;

class PresetManager
{
public:
    explicit PresetManager (MellonieProcessor& p);

    struct Entry
    {
        juce::String name;
        bool factory = true;
        int factoryIndex = -1;
        juce::File file;
        juce::String category;
        juce::String displayName() const { return (factory ? "Factory / " : "User / ") + name; }
    };

    /** Factory presets first, then user presets (alphabetical). Rescans the folder. */
    std::vector<Entry> list() const;

    bool load (const Entry& e);
    bool loadFactory (const juce::String& name);
    void loadNext (int direction);
    bool saveUser (const juce::String& name); // overwrites an existing file of that name
    bool renameUser (const Entry& e, const juce::String& newName);
    bool deleteUser (const Entry& e);
    void loadInit();

    static juce::File getUserFolder();
    static void setUserFolderOverride (const juce::File& f);
    static constexpr const char* kExtension = ".mellonie";

    /** Reads a preset/state XML file into a state tree (invalid tree on failure). */
    static juce::ValueTree readStateFile (const juce::File& f);


    std::function<void()> onChange;

private:
    void changed() { if (onChange) onChange(); }
    MellonieProcessor& proc;
};
} // namespace mellonie
