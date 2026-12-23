/*
  ==============================================================================

    PresetManager.h
    Studio Spring Reverb — External XML Preset Manager.

    Storage location (XDG-compliant via JUCE userApplicationDataDirectory):
      Linux:   ~/.config/Haba the Jut/Studio Spring Reverb/Presets/
      macOS:   ~/Library/Application Support/Haba the Jut/Studio Spring Reverb/Presets/
      Windows: %APPDATA%\Haba the Jut\Studio Spring Reverb\Presets\

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace ParamIDs
{
    inline constexpr const char* tankType = "tankType";
    inline constexpr const char* drive    = "drive";
    inline constexpr const char* preDelay = "preDelay";
    inline constexpr const char* decay    = "decay";
    inline constexpr const char* drip     = "drip";
    inline constexpr const char* tone     = "tone";
    inline constexpr const char* loCut    = "loCut";
    inline constexpr const char* hiCut    = "hiCut";
    inline constexpr const char* width    = "width";
    inline constexpr const char* mix      = "mix";
    inline constexpr const char* output   = "output";
    inline constexpr const char* killDry  = "killDry";
    inline constexpr const char* kick     = "kick";

    // Persistent musical parameters (excludes momentary Kick Trigger)
    inline constexpr std::array<const char*, 12> kPresetParams = {
        tankType, drive, preDelay, decay, drip,
        tone, loCut, hiCut,
        width, mix, output, killDry
    };
}

namespace springpresets
{

struct FactoryPreset
{
    const char* category;
    const char* name;
    int   tankType;
    float drive;
    float preDelayMs;
    float decaySec;
    float drip;
    float tone;
    float loCutHz;
    float hiCutHz;
    float width;
    float mix;
    float outputDb;
    bool  killDry;
};

class PresetManager
{
public:
    static constexpr const char* kXmlRootTag  = "StudioSpringReverbPreset";
    static constexpr const char* kPluginTitle = "Studio Spring Reverb";
    static constexpr const char* kCompanyDir  = "Haba the Jut";
    static constexpr const char* kPluginDir   = "Studio Spring Reverb";
    static constexpr const char* kPresetsDir  = "Presets";
    static constexpr int kFormatVersion       = 1;

    struct PresetEntry
    {
        juce::File file;
        juce::String name;         // Filename without ".xml"
        juce::String relativePath; // e.g. "Factory/Surf Drip 6G15"
    };

    struct FolderNode
    {
        juce::String name;
        std::vector<FolderNode> subFolders;
        std::vector<int> presetIndices;
    };

    static juce::File getPluginDataDirectory()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile (kCompanyDir)
            .getChildFile (kPluginDir);
    }

    static juce::File getPresetsRootDirectory()
    {
        return getPluginDataDirectory().getChildFile (kPresetsDir);
    }

    static juce::File getUserPresetsDirectory()
    {
        return getPresetsRootDirectory().getChildFile ("User");
    }

    static const std::vector<FactoryPreset>& getFactoryPresets()
    {
        static const std::vector<FactoryPreset> presets = {
            // category,  name,                  tank, drive, preDly, decay, drip,  tone,  loCut,  hiCut,   width,  mix,  out,  killDry
            { "Factory", "Surf Drip 6G15",        0,   32.0f,   4.0f, 2.8f,  84.0f,  18.0f, 110.0f,  7200.0f,  55.0f, 38.0f, 0.0f, false },
            { "Factory", "Dub Splash Tank",       1,   64.0f,  22.0f, 5.2f,  76.0f, -12.0f, 140.0f,  4600.0f,  85.0f, 52.0f, 0.0f, false },
            { "Factory", "BX20 Studio Lush",      2,   18.0f,  18.0f, 3.6f,  34.0f,   6.0f,  65.0f,  9500.0f, 100.0f, 32.0f, 0.0f, false },
            { "Factory", "Vintage Combo Amp",     1,   42.0f,   0.0f, 1.9f,  62.0f,  -8.0f, 125.0f,  5200.0f,   0.0f, 28.0f, 0.0f, false },
            { "Factory", "Dark Lo-Fi Spring",     0,   78.0f,  14.0f, 4.4f,  92.0f, -52.0f, 160.0f,  2900.0f,  70.0f, 46.0f, 0.5f, false },
            { "Factory", "Tight Slap Room",       2,   24.0f,  34.0f, 0.9f,  35.0f,  22.0f,  95.0f, 11000.0f,  80.0f, 26.0f, 0.0f, false }
        };
        return presets;
    }

    /**
     * Initializes the external preset directory: auto-seeds factory XML presets
     * on first launch (when Presets/ does not exist or is empty) and scans.
     */
    void initialize()
    {
        std::lock_guard<std::mutex> lock (mutex_);

        const auto rootDir = getPresetsRootDirectory();
        const bool hadRoot = rootDir.isDirectory();

        rootDir.createDirectory();
        getUserPresetsDirectory().createDirectory();

        rescanLocked();

        if (! hadRoot || presets_.empty())
        {
            writeFactoryPresetsLocked();
            rescanLocked();
        }

        if (! presets_.empty())
        {
            int defIdx = findIndexByRelativePathLocked ("Factory/Surf Drip 6G15");
            if (defIdx < 0)
                defIdx = 0;
            currentIndex_ = defIdx;
            currentRelativePath_ = presets_[static_cast<size_t> (defIdx)].relativePath;
        }
    }

    /**
     * Restores all factory XML presets without touching user files or folders.
     */
    void restoreFactoryPresets()
    {
        std::lock_guard<std::mutex> lock (mutex_);
        getPresetsRootDirectory().createDirectory();
        getUserPresetsDirectory().createDirectory();
        writeFactoryPresetsLocked();
        rescanLocked();
    }

    void rescan()
    {
        std::lock_guard<std::mutex> lock (mutex_);
        rescanLocked();
    }

    int getNumPresets() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        return static_cast<int> (presets_.size());
    }

    int getCurrentPresetIndex() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        return currentIndex_;
    }

    juce::String getCurrentPresetName() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        if (currentIndex_ >= 0 && currentIndex_ < static_cast<int> (presets_.size()))
            return presets_[static_cast<size_t> (currentIndex_)].name;
        if (currentRelativePath_.isNotEmpty())
            return currentRelativePath_.fromLastOccurrenceOf ("/", false, false);
        return "Init";
    }

    juce::String getCurrentPresetRelativePath() const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        return currentRelativePath_;
    }

    juce::String getPresetDisplayPath (int index) const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        if (index < 0 || index >= static_cast<int> (presets_.size()))
            return "Init";
        return presets_[static_cast<size_t> (index)].relativePath.replace ("/", " / ");
    }

    void setCurrentPresetByRelativePath (const juce::String& relPath, int fallbackIndex = 0)
    {
        std::lock_guard<std::mutex> lock (mutex_);
        if (relPath.isNotEmpty())
        {
            const int found = findIndexByRelativePathLocked (relPath);
            if (found >= 0)
            {
                currentIndex_ = found;
                currentRelativePath_ = presets_[static_cast<size_t> (found)].relativePath;
                return;
            }
            currentIndex_ = -1;
            currentRelativePath_ = relPath;
            return;
        }

        if (! presets_.empty())
        {
            const int clamped = std::clamp (fallbackIndex, 0, static_cast<int> (presets_.size()) - 1);
            currentIndex_ = clamped;
            currentRelativePath_ = presets_[static_cast<size_t> (clamped)].relativePath;
        }
    }

    bool loadPresetByIndex (juce::AudioProcessorValueTreeState& apvts, int index)
    {
        juce::File file;
        juce::String relPath;
        {
            std::lock_guard<std::mutex> lock (mutex_);
            if (presets_.empty())
                return false;
            const int clamped = std::clamp (index, 0, static_cast<int> (presets_.size()) - 1);
            file = presets_[static_cast<size_t> (clamped)].file;
            relPath = presets_[static_cast<size_t> (clamped)].relativePath;
            currentIndex_ = clamped;
            currentRelativePath_ = relPath;
        }

        return loadPresetFromFile (apvts, file);
    }

    bool loadPresetFromFile (juce::AudioProcessorValueTreeState& apvts, const juce::File& file)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName (kXmlRootTag))
            return false;

        std::map<juce::String, float> loadedValues;
        for (auto* child : xml->getChildWithTagNameIterator ("PARAM"))
        {
            const auto id = child->getStringAttribute ("id");
            if (id.isNotEmpty() && child->hasAttribute ("value"))
                loadedValues[id] = static_cast<float> (child->getDoubleAttribute ("value"));
        }

        for (const char* paramID : ParamIDs::kPresetParams)
        {
            auto* param = apvts.getParameter (paramID);
            if (param == nullptr)
                continue;

            const auto it = loadedValues.find (juce::String (paramID));
            if (it != loadedValues.end())
                param->setValueNotifyingHost (param->convertTo0to1 (it->second));
            else
                param->setValueNotifyingHost (param->getDefaultValue());
        }

        {
            std::lock_guard<std::mutex> lock (mutex_);
            const int idx = findIndexByFileLocked (file);
            if (idx >= 0)
            {
                currentIndex_ = idx;
                currentRelativePath_ = presets_[static_cast<size_t> (idx)].relativePath;
            }
            else
            {
                currentIndex_ = -1;
                currentRelativePath_ = makeRelativePath (file);
            }
        }
        return true;
    }

    bool savePresetToFile (const juce::AudioProcessorValueTreeState& apvts,
                           const juce::File& targetFile)
    {
        auto file = targetFile;
        if (! file.hasFileExtension (".xml"))
            file = file.withFileExtension (".xml");

        file.getParentDirectory().createDirectory();

        auto xml = std::make_unique<juce::XmlElement> (kXmlRootTag);
        xml->setAttribute ("formatVersion", kFormatVersion);
        xml->setAttribute ("plugin", kPluginTitle);

        for (const char* paramID : ParamIDs::kPresetParams)
        {
            if (auto* rawPtr = apvts.getRawParameterValue (paramID))
            {
                const float rawVal = rawPtr->load (std::memory_order_relaxed);
                auto* pElem = xml->createNewChildElement ("PARAM");
                pElem->setAttribute ("id", paramID);
                pElem->setAttribute ("value", formatFloat (rawVal));

                if (std::strcmp (paramID, ParamIDs::tankType) == 0)
                {
                    const int tankIdx = std::clamp (static_cast<int> (std::round (rawVal)), 0, 2);
                    pElem->setAttribute ("label", tankName (tankIdx));
                }
            }
        }

        if (! xml->writeTo (file))
            return false;

        std::lock_guard<std::mutex> lock (mutex_);
        rescanLocked();
        const int idx = findIndexByFileLocked (file);
        if (idx >= 0)
        {
            currentIndex_ = idx;
            currentRelativePath_ = presets_[static_cast<size_t> (idx)].relativePath;
        }
        else
        {
            currentIndex_ = -1;
            currentRelativePath_ = file.getFileNameWithoutExtension();
        }
        return true;
    }

    void populatePopupMenu (juce::PopupMenu& menu, int presetIdBase = 100) const
    {
        std::lock_guard<std::mutex> lock (mutex_);
        populateMenuRecursive (menu, rootNode_, presetIdBase);
    }

    juce::File getSuggestedSaveDirectory() const
    {
        const auto userDir = getUserPresetsDirectory();
        userDir.createDirectory();

        std::lock_guard<std::mutex> lock (mutex_);
        if (currentIndex_ >= 0 && currentIndex_ < static_cast<int> (presets_.size()))
        {
            const auto parent = presets_[static_cast<size_t> (currentIndex_)].file.getParentDirectory();
            if (parent.isDirectory() && ! parent.getFileName().equalsIgnoreCase ("Factory"))
                return parent;
        }
        return userDir;
    }

private:
    static const char* tankName (int tankIdx) noexcept
    {
        static constexpr std::array<const char*, 3> kNames = { "6G15 Surf", "Accutronics 3", "BX20 Studio" };
        return kNames[static_cast<size_t> (std::clamp (tankIdx, 0, 2))];
    }

    static juce::String formatFloat (float v)
    {
        if (std::abs (v - std::round (v)) < 1.0e-4f)
            return juce::String (v, 1);
        return juce::String (v, 3).trimCharactersAtEnd ("0");
    }

    static juce::String makeRelativePath (const juce::File& file)
    {
        const auto root = getPresetsRootDirectory();
        if (file.isAChildOf (root))
        {
            auto rel = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');
            if (rel.endsWithIgnoreCase (".xml"))
                rel = rel.dropLastCharacters (4);
            return rel;
        }
        return file.getFileNameWithoutExtension();
    }

    static bool isValidPresetXmlFile (const juce::File& file)
    {
        if (! file.existsAsFile() || ! file.hasFileExtension (".xml"))
            return false;

        juce::FileInputStream in (file);
        if (! in.openedOk())
            return false;

        char header[256] {};
        const int bytesRead = in.read (header, static_cast<int> (sizeof (header) - 1));
        if (bytesRead <= 0)
            return false;

        return juce::String::fromUTF8 (header, bytesRead).contains (kXmlRootTag);
    }

    static std::unique_ptr<juce::XmlElement> buildXmlFromFactoryPreset (const FactoryPreset& p)
    {
        auto xml = std::make_unique<juce::XmlElement> (kXmlRootTag);
        xml->setAttribute ("formatVersion", kFormatVersion);
        xml->setAttribute ("plugin", kPluginTitle);

        auto addParam = [&xml] (const char* id, float val, const char* label = nullptr)
        {
            auto* e = xml->createNewChildElement ("PARAM");
            e->setAttribute ("id", id);
            e->setAttribute ("value", formatFloat (val));
            if (label != nullptr)
                e->setAttribute ("label", label);
        };

        addParam (ParamIDs::tankType, static_cast<float> (p.tankType), tankName (p.tankType));
        addParam (ParamIDs::drive,    p.drive);
        addParam (ParamIDs::preDelay, p.preDelayMs);
        addParam (ParamIDs::decay,    p.decaySec);
        addParam (ParamIDs::drip,     p.drip);
        addParam (ParamIDs::tone,     p.tone);
        addParam (ParamIDs::loCut,    p.loCutHz);
        addParam (ParamIDs::hiCut,    p.hiCutHz);
        addParam (ParamIDs::width,    p.width);
        addParam (ParamIDs::mix,      p.mix);
        addParam (ParamIDs::output,   p.outputDb);
        addParam (ParamIDs::killDry,  p.killDry ? 1.0f : 0.0f);

        return xml;
    }

    void writeFactoryPresetsLocked()
    {
        const auto root = getPresetsRootDirectory();
        for (const auto& fp : getFactoryPresets())
        {
            const auto catDir = (fp.category != nullptr && fp.category[0] != '\0')
                              ? root.getChildFile (fp.category)
                              : root;
            catDir.createDirectory();
            const auto file = catDir.getChildFile (juce::String (fp.name) + ".xml");
            if (auto xml = buildXmlFromFactoryPreset (fp))
                xml->writeTo (file);
        }
    }

    void rescanLocked()
    {
        const juce::String prevRelPath = currentRelativePath_;

        presets_.clear();
        rootNode_ = FolderNode {};
        rootNode_.name = kPresetsDir;

        const auto root = getPresetsRootDirectory();
        if (root.isDirectory())
            scanDirectoryRecursiveLocked (root, rootNode_, 0);

        if (prevRelPath.isNotEmpty())
            currentIndex_ = findIndexByRelativePathLocked (prevRelPath);
        else
            currentIndex_ = presets_.empty() ? -1 : 0;
    }

    void scanDirectoryRecursiveLocked (const juce::File& dir, FolderNode& node, int depth)
    {
        if (depth > 8)
            return;

        auto childDirs = dir.findChildFiles (juce::File::findDirectories, false);
        std::sort (childDirs.begin(), childDirs.end(),
                   [] (const juce::File& a, const juce::File& b)
                   {
                       return a.getFileName().compareNatural (b.getFileName()) < 0;
                   });

        for (const auto& subDir : childDirs)
        {
            if (subDir.isSymbolicLink() || subDir.getFileName().startsWithChar ('.'))
                continue;

            FolderNode subNode;
            subNode.name = subDir.getFileName();
            scanDirectoryRecursiveLocked (subDir, subNode, depth + 1);

            if (! subNode.presetIndices.empty() || ! subNode.subFolders.empty())
                node.subFolders.push_back (std::move (subNode));
        }

        auto childFiles = dir.findChildFiles (juce::File::findFiles, false, "*.xml");
        std::sort (childFiles.begin(), childFiles.end(),
                   [] (const juce::File& a, const juce::File& b)
                   {
                       return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0;
                   });

        for (const auto& f : childFiles)
        {
            if (! isValidPresetXmlFile (f))
                continue;

            const int idx = static_cast<int> (presets_.size());
            PresetEntry entry;
            entry.file = f;
            entry.name = f.getFileNameWithoutExtension();
            entry.relativePath = makeRelativePath (f);
            presets_.push_back (std::move (entry));
            node.presetIndices.push_back (idx);
        }
    }

    void populateMenuRecursive (juce::PopupMenu& menu, const FolderNode& node, int presetIdBase) const
    {
        for (const auto& sub : node.subFolders)
        {
            juce::PopupMenu subMenu;
            populateMenuRecursive (subMenu, sub, presetIdBase);
            menu.addSubMenu (sub.name, subMenu);
        }

        if (! node.subFolders.empty() && ! node.presetIndices.empty())
            menu.addSeparator();

        for (int idx : node.presetIndices)
        {
            const bool isCurrent = (idx == currentIndex_);
            menu.addItem (presetIdBase + idx,
                          presets_[static_cast<size_t> (idx)].name,
                          true,
                          isCurrent);
        }
    }

    int findIndexByRelativePathLocked (const juce::String& relPath) const
    {
        for (size_t i = 0; i < presets_.size(); ++i)
        {
            if (presets_[i].relativePath.equalsIgnoreCase (relPath))
                return static_cast<int> (i);
        }
        return -1;
    }

    int findIndexByFileLocked (const juce::File& file) const
    {
        for (size_t i = 0; i < presets_.size(); ++i)
        {
            if (presets_[i].file == file)
                return static_cast<int> (i);
        }
        return -1;
    }

    mutable std::mutex mutex_;
    std::vector<PresetEntry> presets_;
    FolderNode rootNode_;
    int currentIndex_ = -1;
    juce::String currentRelativePath_;
};

} // namespace springpresets
