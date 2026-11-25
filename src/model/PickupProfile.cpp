#include "model/PickupProfile.h"
#include "MellonieBinary.h"

namespace mellonie::pickups
{
void normalise (std::array<float, PickupProfile::kPoints>& db)
{
    double sum = 0;
    int n = 0;
    for (int i = 0; i < PickupProfile::kPoints; ++i)
    {
        const float hz = PickupProfile::pointHz (i);
        if (hz >= 300.0f && hz <= 3000.0f)
        {
            sum += db[(size_t) i];
            ++n;
        }
    }
    const float mean = n > 0 ? (float) (sum / n) : 0.0f;
    for (auto& v : db)
        v -= mean;
}

juce::String toJson (const PickupProfile& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("schema", PickupProfile::kSchema);
    o->setProperty ("name", juce::String::fromUTF8 (p.name));
    juce::Array<juce::var> hz, c, nz;
    for (int i = 0; i < PickupProfile::kPoints; ++i)
    {
        hz.add (std::round (PickupProfile::pointHz (i) * 10.0f) / 10.0f);
        c.add (std::round (p.curveDb[(size_t) i] * 100.0f) / 100.0f);
        nz.add (std::round (p.noisePsdDb[(size_t) i] * 100.0f) / 100.0f);
    }
    o->setProperty ("freqs", hz);
    o->setProperty ("curveDb", c);
    if (p.hasNoise)
    {
        o->setProperty ("noisePsdDb", nz);
        o->setProperty ("noiseRmsDb", p.noiseRmsDb);
    }
    o->setProperty ("humHz", p.humHz);
    o->setProperty ("peakDb", p.peakDb);
    o->setProperty ("rmsDb", p.rmsDb);
    return juce::JSON::toString (juce::var (o), false, 4);
}

bool fromJson (const juce::String& json, PickupProfile& p, juce::String* error)
{
    auto fail = [error] (const juce::String& m)
    {
        if (error != nullptr)
            *error = m;
        return false;
    };
    juce::var v;
    if (juce::JSON::parse (json, v).failed() || ! v.isObject())
        return fail ("invalid JSON");
    const int schema = (int) v.getProperty ("schema", 0);
    if (schema < 1 || schema > PickupProfile::kSchema)
        return fail ("unsupported schema");
    auto* curve = v.getProperty ("curveDb", juce::var()).getArray();
    if (curve == nullptr || curve->size() < 2)
        return fail ("missing curveDb");
    auto* freqs = v.getProperty ("freqs", juce::var()).getArray();

    p = PickupProfile {};
    p.setName (v.getProperty ("name", "Pickup").toString());

    // Resample (freqs, values) onto our fixed 1/6-octave grid (allows other point sets).
    auto resample = [freqs] (const juce::Array<juce::var>& vals, std::array<float, PickupProfile::kPoints>& out, float def)
    {
        const int n = vals.size();
        std::vector<float> fx ((size_t) n), fy ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            fy[(size_t) i] = (float) (double) vals[i];
            fx[(size_t) i] = (freqs != nullptr && i < freqs->size()) ? (float) (double) (*freqs)[i] : PickupProfile::pointHz (i);
        }
        for (int k = 0; k < PickupProfile::kPoints; ++k)
        {
            const float hz = PickupProfile::pointHz (k);
            if (n == 0) { out[(size_t) k] = def; continue; }
            if (hz <= fx.front()) { out[(size_t) k] = fy.front(); continue; }
            if (hz >= fx.back()) { out[(size_t) k] = fy.back(); continue; }
            for (int i = 1; i < n; ++i)
                if (fx[(size_t) i] >= hz)
                {
                    const float a = std::log (hz / fx[(size_t) i - 1]) / std::log (fx[(size_t) i] / fx[(size_t) i - 1]);
                    out[(size_t) k] = fy[(size_t) i - 1] + a * (fy[(size_t) i] - fy[(size_t) i - 1]);
                    break;
                }
        }
    };
    resample (*curve, p.curveDb, 0.0f);
    for (auto& x : p.curveDb)
        x = juce::jlimit (-60.0f, 60.0f, x);
    normalise (p.curveDb);
    p.noisePsdDb.fill (-200.0f);
    if (auto* nz = v.getProperty ("noisePsdDb", juce::var()).getArray())
    {
        resample (*nz, p.noisePsdDb, -200.0f);
        p.hasNoise = true;
        p.noiseRmsDb = (float) (double) v.getProperty ("noiseRmsDb", -90.0);
    }
    const float hum = (float) (double) v.getProperty ("humHz", 0.0);
    p.humHz = (hum > 45.0f && hum < 55.0f) ? 50.0f : ((hum > 55.0f && hum < 65.0f) ? 60.0f : 0.0f);
    p.peakDb = juce::jlimit (-90.0f, 6.0f, (float) (double) v.getProperty ("peakDb", -12.0));
    p.rmsDb = juce::jlimit (-90.0f, 6.0f, (float) (double) v.getProperty ("rmsDb", -30.0));
    p.valid = true;
    return true;
}

const std::vector<PickupProfile>& builtIns()
{
    static const std::vector<PickupProfile> list = []
    {
        std::vector<PickupProfile> v;
        const char* files[] = { "generic.json", "neck_humbucker.json", "neck_single_coil.json", "bridge_humbucker.json" };
        for (auto* file : files)
            for (int i = 0; i < MellonieBinary::namedResourceListSize; ++i)
                if (juce::String (file) == MellonieBinary::originalFilenames[i])
                {
                    int size = 0;
                    if (auto* data = MellonieBinary::getNamedResource (MellonieBinary::namedResourceList[i], size))
                    {
                        PickupProfile p;
                        if (fromJson (juce::String::fromUTF8 (data, size), p))
                            v.push_back (p);
                    }
                }
        return v;
    }();
    return list;
}

juce::File libraryFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile ("Application Support")
#endif
        .getChildFile ("anschae")
        .getChildFile ("Mellonie")
        .getChildFile ("Pickups");
}

std::vector<PickupProfile> loadLibrary()
{
    std::vector<PickupProfile> v;
    const auto dir = libraryFolder();
    if (dir.isDirectory())
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.json"))
        {
            PickupProfile p;
            if (fromJson (f.loadFileAsString(), p))
                v.push_back (p);
        }
    std::sort (v.begin(), v.end(), [] (const PickupProfile& a, const PickupProfile& b)
               { return juce::String::fromUTF8 (a.name).compareNatural (juce::String::fromUTF8 (b.name)) < 0; });
    return v;
}

juce::File saveToLibrary (const PickupProfile& p)
{
    auto dir = libraryFolder();
    dir.createDirectory();
    auto f = dir.getChildFile (juce::File::createLegalFileName (juce::String::fromUTF8 (p.name)) + ".json");
    f.replaceWithText (toJson (p));
    return f;
}

bool deleteFromLibrary (const juce::String& name)
{
    auto f = libraryFolder().getChildFile (juce::File::createLegalFileName (name) + ".json");
    return f.existsAsFile() && f.deleteFile();
}
} // namespace mellonie::pickups
