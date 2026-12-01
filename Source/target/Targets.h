#pragma once
#include <array>

// One-button loudness targets. Values follow each platform's published / widely documented
// normalisation level (checked Dec 2026). They are targets for INTEGRATED loudness (BS.1770)
// plus a maximum TRUE PEAK; platforms change these without notice, so keep this table current.
namespace mi
{
struct StreamTarget
{
    const char* name;
    float lufs;     // integrated loudness target
    float tpDb;     // true-peak ceiling (dBTP)
    const char* note;
};

inline const std::array<StreamTarget, 8>& streamTargets()
{
    static const std::array<StreamTarget, 8> t { {
        { "Spotify",       -14.0f, -1.0f, "Spotify normalises to -14 LUFS (on by default) and asks for true peak below -1 dBTP so the Ogg/AAC encode does not distort." },
        { "Apple Music",   -16.0f, -1.0f, "Sound Check plays music at about -16 LUFS. Louder masters are turned down." },
        { "YouTube",       -14.0f, -1.0f, "YouTube turns tracks louder than about -14 LUFS down (it never turns quiet ones up)." },
        { "Tidal",         -14.0f, -1.0f, "Tidal normalises to about -14 LUFS." },
        { "Amazon Music",  -14.0f, -1.0f, "Amazon normalises to about -14 LUFS." },
        { "Deezer",        -15.0f, -1.0f, "Deezer normalises to about -15 LUFS." },
        { "Club / DJ",      -9.0f, -1.0f, "Not a platform standard: a loud starting point for DJ sets and promos. Streaming services will turn this down." },
        { "Broadcast R128",-23.0f, -1.0f, "EBU R128 broadcast delivery: -23 LUFS integrated, max -1 dBTP." }
    } };
    return t;
}
} // namespace mi
