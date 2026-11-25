#include "model/SoundProfile.h"
#include "MellonieBinary.h"

namespace mellonie::sounds
{
namespace
{
// Fixed order of the factory sounds. NEVER reorder (bank table below uses indices);
// append new sounds at the end.
const char* const kFactoryIds[] = { "flute", "violins", "violins3", "cello",
                                    "choir_mixed", "choir_male", "choir_female", "choir_boys",
                                    "trombone", "french_horn", "trumpet",
                                    "oboe", "clarinet", "alto_sax" };

float num (const juce::var& o, const char* key, float def)
{
    const auto v = o.getProperty (key, juce::var());
    return v.isVoid() ? def : (float) (double) v;
}

const char* noiseTypeName (NoiseType t)
{
    switch (t)
    {
        case NoiseType::breath: return "breath";
        case NoiseType::rosin: return "rosin";
        case NoiseType::air: return "air";
        case NoiseType::buzz: return "buzz";
    }
    return "breath";
}

NoiseType noiseTypeFrom (const juce::String& s)
{
    if (s == "rosin") return NoiseType::rosin;
    if (s == "air") return NoiseType::air;
    if (s == "buzz") return NoiseType::buzz;
    return NoiseType::breath;
}
} // namespace

bool fromVar (const juce::var& v, SoundData& s, juce::String* error)
{
    auto fail = [error] (const juce::String& m)
    {
        if (error != nullptr)
            *error = m;
        return false;
    };
    if (! v.isObject())
        return fail ("not a JSON object");
    const int schema = (int) v.getProperty ("schema", 0);
    if (schema < 1 || schema > SoundData::kSchema)
        return fail ("unsupported schema " + juce::String (schema));

    s = SoundData {};
    s.setId (v.getProperty ("id", "").toString().toRawUTF8());
    s.setName (v.getProperty ("name", "Untitled").toString().toRawUTF8());
    s.setFamily (v.getProperty ("family", "").toString().toRawUTF8());
    s.user = (bool) v.getProperty ("user", false);
    if (juce::String (s.id).isEmpty())
        return fail ("missing id");

    const auto env = v.getProperty ("envelope", juce::var());
    if (! env.isObject())
        return fail ("missing envelope");
    s.tilt = juce::jlimit (-24.0f, 12.0f, num (env, "tilt", -6.0f));
    s.lowCut = juce::jlimit (20.0f, 2000.0f, num (env, "lowCut", 80.0f));
    s.hfCap = juce::jlimit (1000.0f, 20000.0f, num (env, "hfCap", 8000.0f));
    if (auto* arr = env.getProperty ("formants", juce::var()).getArray())
    {
        for (auto& f : *arr)
        {
            if (s.numFormants >= SoundData::kMaxFormants)
                break;
            auto& fm = s.formants[(size_t) s.numFormants++];
            fm.f = juce::jlimit (30.0f, 18000.0f, num (f, "f", 1000.0f));
            fm.g = juce::jlimit (-30.0f, 30.0f, num (f, "g", 0.0f));
            fm.q = juce::jlimit (0.2f, 30.0f, num (f, "q", 1.0f));
        }
    }
    if (auto* hz = env.getProperty ("curveHz", juce::var()).getArray())
        if (auto* db = env.getProperty ("curveDb", juce::var()).getArray())
            for (int i = 0; i < juce::jmin (hz->size(), db->size(), SoundData::kMaxCurve); ++i)
            {
                s.curveHz[(size_t) i] = (float) (double) (*hz)[i];
                s.curveDb[(size_t) i] = (float) (double) (*db)[i];
                s.numCurve = i + 1;
            }

    s.sharpen = juce::jlimit (0.0f, 1.0f, num (v, "sharpen", 0.4f));
    s.dynBright = juce::jlimit (0.0f, 1.0f, num (v, "dynBright", 0.2f));
    s.drive = juce::jlimit (0.0f, 1.0f, num (v, "drive", 0.0f));

    const auto nz = v.getProperty ("noise", juce::var());
    if (nz.isObject())
    {
        s.noiseType = noiseTypeFrom (nz.getProperty ("type", "breath").toString());
        s.noisePartial = juce::jlimit (0.0f, 1.0f, num (nz, "partial", 0.05f));
        s.noiseBw = juce::jlimit (20.0f, 2000.0f, num (nz, "partialBw", 200.0f));
        s.noiseColour = juce::jlimit (0.0f, 1.0f, num (nz, "colour", 0.02f));
        s.colourHz = juce::jlimit (100.0f, 16000.0f, num (nz, "colourHz", 2500.0f));
        s.colourQ = juce::jlimit (0.2f, 10.0f, num (nz, "colourQ", 0.8f));
        s.chiff = juce::jlimit (0.0f, 1.0f, num (nz, "chiff", 0.0f));
        s.chiffHz = juce::jlimit (200.0f, 12000.0f, num (nz, "chiffHz", 3000.0f));
    }

    s.attackMs = juce::jlimit (1.0f, 500.0f, num (v, "attackMs", 25.0f));
    s.releaseMul = juce::jlimit (0.25f, 4.0f, num (v, "releaseMul", 1.0f));

    const auto en = v.getProperty ("ensemble", juce::var());
    if (en.isObject())
    {
        s.ensVoices = juce::jlimit (1, 8, (int) en.getProperty ("voices", 1));
        s.detune = juce::jlimit (0.0f, 50.0f, num (en, "detune", 6.0f));
        s.vibRate = juce::jlimit (0.5f, 12.0f, num (en, "vibRate", 5.0f));
        s.vibDepth = juce::jlimit (0.0f, 60.0f, num (en, "vibDepth", 8.0f));
        s.vibRandom = juce::jlimit (0.0f, 1.0f, num (en, "vibRandom", 0.3f));
        s.vibDelayMs = juce::jlimit (0.0f, 2000.0f, num (en, "vibDelay", 250.0f));
    }
    const auto oc = v.getProperty ("octave", juce::var());
    if (oc.isObject())
    {
        s.octDown = juce::jlimit (0.0f, 1.0f, num (oc, "down", 0.0f));
        s.octUp = juce::jlimit (0.0f, 1.0f, num (oc, "up", 0.0f));
        s.octFifth = juce::jlimit (0.0f, 1.0f, num (oc, "fifth", 0.0f));
    }
    const auto tp = v.getProperty ("tape", juce::var());
    if (tp.isObject())
    {
        s.tapeHfMul = juce::jlimit (0.25f, 2.0f, num (tp, "hfMul", 1.0f));
        s.tapeWowMul = juce::jlimit (0.0f, 3.0f, num (tp, "wowMul", 1.0f));
    }
    s.levelTrim = juce::jlimit (-24.0f, 24.0f, num (v, "levelTrim", 0.0f));
    return true;
}

bool fromJson (const juce::String& json, SoundData& out, juce::String* error)
{
    juce::var v;
    const auto r = juce::JSON::parse (json, v);
    if (r.failed())
    {
        if (error != nullptr)
            *error = r.getErrorMessage();
        return false;
    }
    return fromVar (v, out, error);
}

juce::var toVar (const SoundData& s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("schema", SoundData::kSchema);
    o->setProperty ("id", juce::String (s.id));
    o->setProperty ("name", juce::String::fromUTF8 (s.name));
    o->setProperty ("family", juce::String (s.family));
    if (s.user)
        o->setProperty ("user", true);

    auto* env = new juce::DynamicObject();
    env->setProperty ("tilt", s.tilt);
    env->setProperty ("lowCut", s.lowCut);
    env->setProperty ("hfCap", s.hfCap);
    juce::Array<juce::var> fms;
    for (int i = 0; i < s.numFormants; ++i)
    {
        auto* f = new juce::DynamicObject();
        f->setProperty ("f", s.formants[(size_t) i].f);
        f->setProperty ("g", s.formants[(size_t) i].g);
        f->setProperty ("q", s.formants[(size_t) i].q);
        fms.add (juce::var (f));
    }
    env->setProperty ("formants", fms);
    if (s.numCurve > 0)
    {
        juce::Array<juce::var> hz, db;
        for (int i = 0; i < s.numCurve; ++i)
        {
            hz.add (std::round (s.curveHz[(size_t) i] * 10.0f) / 10.0f);
            db.add (std::round (s.curveDb[(size_t) i] * 100.0f) / 100.0f);
        }
        env->setProperty ("curveHz", hz);
        env->setProperty ("curveDb", db);
    }
    o->setProperty ("envelope", juce::var (env));

    o->setProperty ("sharpen", s.sharpen);
    o->setProperty ("dynBright", s.dynBright);
    o->setProperty ("drive", s.drive);

    auto* nz = new juce::DynamicObject();
    nz->setProperty ("type", noiseTypeName (s.noiseType));
    nz->setProperty ("partial", s.noisePartial);
    nz->setProperty ("partialBw", s.noiseBw);
    nz->setProperty ("colour", s.noiseColour);
    nz->setProperty ("colourHz", s.colourHz);
    nz->setProperty ("colourQ", s.colourQ);
    nz->setProperty ("chiff", s.chiff);
    nz->setProperty ("chiffHz", s.chiffHz);
    o->setProperty ("noise", juce::var (nz));

    o->setProperty ("attackMs", s.attackMs);
    o->setProperty ("releaseMul", s.releaseMul);

    auto* en = new juce::DynamicObject();
    en->setProperty ("voices", s.ensVoices);
    en->setProperty ("detune", s.detune);
    en->setProperty ("vibRate", s.vibRate);
    en->setProperty ("vibDepth", s.vibDepth);
    en->setProperty ("vibRandom", s.vibRandom);
    en->setProperty ("vibDelay", s.vibDelayMs);
    o->setProperty ("ensemble", juce::var (en));

    auto* oc = new juce::DynamicObject();
    oc->setProperty ("down", s.octDown);
    oc->setProperty ("up", s.octUp);
    oc->setProperty ("fifth", s.octFifth);
    o->setProperty ("octave", juce::var (oc));

    auto* tp = new juce::DynamicObject();
    tp->setProperty ("hfMul", s.tapeHfMul);
    tp->setProperty ("wowMul", s.tapeWowMul);
    o->setProperty ("tape", juce::var (tp));

    o->setProperty ("levelTrim", s.levelTrim);
    return juce::var (o);
}

juce::String toJson (const SoundData& s) { return juce::JSON::toString (toVar (s), false, 4); }

const std::vector<SoundData>& factory()
{
    static const std::vector<SoundData> list = []
    {
        std::vector<SoundData> v;
        for (auto* id : kFactoryIds)
        {
            const juce::String file = juce::String (id) + ".json";
            SoundData s;
            bool ok = false;
            for (int i = 0; i < MellonieBinary::namedResourceListSize; ++i)
            {
                if (file == MellonieBinary::originalFilenames[i])
                {
                    int size = 0;
                    if (auto* data = MellonieBinary::getNamedResource (MellonieBinary::namedResourceList[i], size))
                    {
                        juce::String err;
                        ok = fromJson (juce::String::fromUTF8 (data, size), s, &err);
                        jassert (ok); // a broken factory profile is a build error
                    }
                    break;
                }
            }
            if (! ok)
            {
                s = SoundData {};
                s.setId (id);
                s.setName (id);
            }
            v.push_back (s);
        }
        return v;
    }();
    return list;
}

int factoryIndexOf (const juce::String& id)
{
    for (int i = 0; i < (int) std::size (kFactoryIds); ++i)
        if (id == kFactoryIds[i])
            return i;
    return -1;
}

std::array<int, 3> bankSounds (int bank)
{
    // Matches the "bank" choice list in Params.cpp (append-only).
    static const int table[][3] = {
        { 0, 1, 3 },    // Flute / Violins / Cello
        { 4, 7, 6 },    // Mixed / Boys / Female Choir
        { 8, 9, 10 },   // Trombone / French Horn / Trumpet
        { 11, 12, 13 }, // Oboe / Clarinet / Alto Sax
        { 2, 3, 0 },    // 3 Violins / Cello / Flute
        { 5, 4, 6 },    // Male / Mixed / Female Choir
        { 0, 2, 4 },    // Flute / 3 Violins / Mixed Choir
    };
    const int b = juce::jlimit (0, (int) std::size (table) - 1, bank);
    return { table[b][0], table[b][1], table[b][2] };
}

juce::File userFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile ("Application Support")
#endif
        .getChildFile ("anschae")
        .getChildFile ("Mellonie")
        .getChildFile ("Sounds");
}

std::vector<SoundData> loadUserSounds()
{
    std::vector<SoundData> v;
    const auto dir = userFolder();
    if (! dir.isDirectory())
        return v;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.json"))
    {
        SoundData s;
        if (fromJson (f.loadFileAsString(), s))
        {
            s.user = true;
            v.push_back (s);
        }
    }
    std::sort (v.begin(), v.end(), [] (const SoundData& a, const SoundData& b)
               { return juce::String::fromUTF8 (a.name).compareNatural (juce::String::fromUTF8 (b.name)) < 0; });
    return v;
}

juce::File saveUserSound (const SoundData& s)
{
    auto dir = userFolder();
    dir.createDirectory();
    auto f = dir.getChildFile (juce::File::createLegalFileName (juce::String (s.id)) + ".json");
    f.replaceWithText (toJson (s));
    return f;
}

bool deleteUserSound (const juce::String& id)
{
    auto f = userFolder().getChildFile (juce::File::createLegalFileName (id) + ".json");
    return f.existsAsFile() && f.deleteFile();
}

juce::String makeUserId (const juce::String& name)
{
    auto base = "user_" + name.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789").substring (0, 20);
    return base + "_" + juce::String::toHexString ((juce::int64) juce::Time::currentTimeMillis()).getLastCharacters (6);
}
} // namespace mellonie::sounds
