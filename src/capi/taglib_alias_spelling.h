#ifndef TAGLIB_ALIAS_SPELLING_H
#define TAGLIB_ALIAS_SPELLING_H

/*!
 * Keep the alias spellings a file carries (TOTALTRACKS, "ALBUM ARTIST", UPC...).
 *
 * THE DEFECT. The read side folds alias wire keys into their canonical key
 * (src/constants/properties.ts READ_ALIASES, taglib-7ru2: TOTALTRACKS ->
 * TRACKTOTAL, PUBLISHER -> LABEL, ...), so the snapshot never carries an alias,
 * and the write side hands TagLib the complete desired map: a field absent
 * from it is removed. Every save therefore DELETED the alias fields of a file,
 * even a save that touched something else entirely. Picard writes both
 * TRACKTOTAL and TOTALTRACKS (and DISCTOTAL/TOTALDISCS) to Vorbis comments, so
 * saving any Picard-tagged FLAC or Ogg file dropped two of its fields; a file
 * carrying only "ALBUM ARTIST" had it renamed to ALBUMARTIST.
 *
 * THE RULE. An alias the file carries NEXT TO its canonical field (the Picard
 * case: both spellings on disk) is kept exactly as it is while that field is
 * UNTOUCHED, that is, while the incoming canonical value equals the one on
 * disk. A field the caller wrote (a different value) or cleared keeps the
 * existing behaviour: the canonical key is written and the alias removed.
 *
 * A file carrying ONLY the alias is deliberately left to the existing
 * behaviour too: a write renames it to the canonical key
 * (tests/read-aliases.test.ts, "typed write canonicalizes a legacy
 * APEv2-named comment"). From here an untouched alias-only field cannot be
 * told from one the caller wrote back with the same value, so that rename
 * still happens on any save of such a file.
 * Track and disc totals of formats that fold them into the number field
 * (ID3v2 TRCK/TPOS, MP4 trkn/disk) are left to taglib_intpair.h.
 */

#include <array>
#include <utility>

#include <mp4file.h>
#include <mpegfile.h>
#include <tfile.h>
#include <tpropertymap.h>

namespace taglib_wasm {

/*! Alias wire key -> canonical wire key; the upper-case subset of READ_ALIASES. */
constexpr std::array<std::pair<const char*, const char*>, 13> kAliasSpellings {{
    {"ALBUM ARTIST", "ALBUMARTIST"},
    {"ALBUM_ARTIST", "ALBUMARTIST"},
    {"ORGANIZATION", "LABEL"},
    {"PUBLISHER", "LABEL"},
    {"UPC", "BARCODE"},
    {"EAN", "BARCODE"},
    {"GTIN", "BARCODE"},
    {"TOTALTRACKS", "TRACKTOTAL"},
    {"TOTALDISCS", "DISCTOTAL"},
    {"MUSICBRAINZ_ALBUMTYPE", "RELEASETYPE"},
    {"MUSICBRAINZ_ALBUMSTATUS", "RELEASESTATUS"},
    {"CONTENTADVISORY", "ITUNESADVISORY"},
    {"EXPLICIT", "ITUNESADVISORY"},
}};

inline TagLib::PropertyMap preserve_alias_spellings(TagLib::File* file,
                                                    const TagLib::PropertyMap& incoming) {
    TagLib::PropertyMap current = file->properties();
    TagLib::PropertyMap out = incoming;
    const bool folds_totals = dynamic_cast<TagLib::MP4::File*>(file) ||
                              dynamic_cast<TagLib::MPEG::File*>(file);
    for (const auto& [alias, canonical] : kAliasSpellings) {
        if (!current.contains(alias) || out.contains(alias)) continue;
        const TagLib::String canon(canonical);
        if (folds_totals && (canon == "TRACKTOTAL" || canon == "DISCTOTAL")) continue;
        const auto inc = out.find(canon);
        if (inc == out.end() || inc->second.isEmpty()) continue;
        const TagLib::StringList wanted = inc->second;
        if (!current.contains(canon)) continue;       // alias only: see above
        if (wanted != current[canon]) continue;       // written: canonicalize
        out.insert(alias, current[alias]);
    }
    return out;
}

} // namespace taglib_wasm

#endif // TAGLIB_ALIAS_SPELLING_H
