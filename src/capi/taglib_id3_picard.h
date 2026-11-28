#ifndef TAGLIB_ID3_PICARD_H
#define TAGLIB_ID3_PICARD_H

/*!
 * ID3v2 interoperability with MusicBrainz Picard and with TagLib-based players
 * that read frames directly (Strawberry, Clementine): two things the
 * PropertyMap write path got wrong for them.
 *
 * 1. TXXX DESCRIPTION CASE. TagLib maps a PropertyMap key to a TXXX
 *    description through txxxFrameTranslation
 *    (textidentificationframe.cpp:146-159), whose descriptions are UPPERCASE
 *    ("MUSICBRAINZ ARTIST ID"), and keyToTXXX() returns that spelling for a
 *    frame it creates. Picard writes "MusicBrainz Artist Id"; Picard (through
 *    Mutagen) and Strawberry (tagreadertaglib.cpp, `frame->description() ==
 *    kID3v2_MusicBrainz_ArtistId`) compare the description EXACTLY. TagLib's
 *    own txxxToKey() upper-cases before comparing, so it reads both spellings,
 *    which is why the defect is invisible to a TagLib round trip: a file tagged
 *    here lost its MusicBrainz artist id for every other reader, and a file
 *    whose value changed had its Picard-spelled frame replaced by an
 *    upper-case one. After a PropertyMap write, the frames that write CREATED
 *    are respelled as Picard spells them. A frame that already existed keeps
 *    its spelling, whatever it is: an untouched frame is never rewritten.
 *
 * 2. ID3v2 VERSION. Every save rendered ID3v2.4, so opening and saving an
 *    ID3v2.3 file silently converted its tag. The version on disk is kept:
 *    v2.3 stays v2.3 (TagLib joins several values of a text frame with "/"
 *    there, as Picard does); a v2.2 tag, which TagLib cannot write, and a new
 *    tag are v2.4. Same rule as Strawberry's ID3v2VersionToSave.
 */

#include <array>
#include <set>
#include <string>
#include <utility>

#include <aifffile.h>
#include <id3v2header.h>
#include <id3v2tag.h>
#include <mpegfile.h>
#include <textidentificationframe.h>
#include <tfile.h>
#include <wavfile.h>

namespace taglib_wasm {

/*! The file's ID3v2 tag as it is in memory now (null when it has none). */
inline TagLib::ID3v2::Tag* id3v2_tag_in_memory(TagLib::File* file) {
    if (auto* f = dynamic_cast<TagLib::MPEG::File*>(file)) return f->ID3v2Tag(false);
    if (auto* f = dynamic_cast<TagLib::RIFF::WAV::File*>(file)) return f->ID3v2Tag();
    if (auto* f = dynamic_cast<TagLib::RIFF::AIFF::File*>(file)) return f->tag();
    return nullptr;
}

/*! TagLib's upper-case TXXX descriptions, and the spelling Picard writes. */
constexpr std::array<std::pair<const char*, const char*>, 12> kPicardTxxxSpelling {{
    {"MUSICBRAINZ ALBUM ID", "MusicBrainz Album Id"},
    {"MUSICBRAINZ ARTIST ID", "MusicBrainz Artist Id"},
    {"MUSICBRAINZ ALBUM ARTIST ID", "MusicBrainz Album Artist Id"},
    {"MUSICBRAINZ ALBUM RELEASE COUNTRY", "MusicBrainz Album Release Country"},
    {"MUSICBRAINZ ALBUM STATUS", "MusicBrainz Album Status"},
    {"MUSICBRAINZ ALBUM TYPE", "MusicBrainz Album Type"},
    {"MUSICBRAINZ RELEASE GROUP ID", "MusicBrainz Release Group Id"},
    {"MUSICBRAINZ RELEASE TRACK ID", "MusicBrainz Release Track Id"},
    {"MUSICBRAINZ WORK ID", "MusicBrainz Work Id"},
    {"ACOUSTID ID", "Acoustid Id"},
    {"ACOUSTID FINGERPRINT", "Acoustid Fingerprint"},
    {"MUSICIP PUID", "MusicIP PUID"},
}};

/*! The exact descriptions of the tag's TXXX frames, before a write. */
inline std::set<std::string> capture_txxx_descriptions(TagLib::File* file) {
    std::set<std::string> seen;
    TagLib::ID3v2::Tag* tag = id3v2_tag_in_memory(file);
    if (!tag) return seen;
    for (auto* frame : tag->frameList("TXXX")) {
        if (auto* user = dynamic_cast<TagLib::ID3v2::UserTextIdentificationFrame*>(frame)) {
            seen.insert(user->description().to8Bit(true));
        }
    }
    return seen;
}

/*!
 * Respell, as Picard does, the TXXX frames the PropertyMap write created with
 * TagLib's upper-case description. \a before is capture_txxx_descriptions()
 * taken before the write: a description already there is left as it was.
 */
inline void respell_created_txxx_frames(TagLib::File* file,
                                        const std::set<std::string>& before) {
    TagLib::ID3v2::Tag* tag = id3v2_tag_in_memory(file);
    if (!tag) return;
    for (auto* frame : tag->frameList("TXXX")) {
        auto* user = dynamic_cast<TagLib::ID3v2::UserTextIdentificationFrame*>(frame);
        if (!user) continue;
        const TagLib::String description = user->description();
        if (before.count(description.to8Bit(true))) continue;
        for (const auto& [taglib, picard] : kPicardTxxxSpelling) {
            if (description == taglib) {
                user->setDescription(picard);
                break;
            }
        }
    }
}

/*! The ID3v2 version to save a tag as: its own when that is v2.3, else v2.4. */
inline TagLib::ID3v2::Version id3v2_version_to_save(const TagLib::ID3v2::Tag* onDisk) {
    if (onDisk && onDisk->header() && onDisk->header()->majorVersion() == 3) {
        return TagLib::ID3v2::v3;
    }
    return TagLib::ID3v2::v4;
}

} // namespace taglib_wasm

#endif // TAGLIB_ID3_PICARD_H
