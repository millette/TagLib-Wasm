#ifndef TAGLIB_ASF_MULTI_VALUE_H
#define TAGLIB_ASF_MULTI_VALUE_H

#include <tfile.h>
#include <asffile.h>
#include <asftag.h>

namespace taglib_wasm {

/*!
 * RAII guard compensating TagLib 2.3.1's ASF multi-value attribute rotation.
 *
 * WHY. ASF::Tag holds multi-value attributes in order, but the file render
 * (asffile.cpp:565-583) splits each attribute: the FIRST value goes into the
 * Extended Content Description Object and the REST into the Metadata Library
 * Object. The header extension parses MLO before ECDO, so parse(render(L))
 * is a LEFT ROTATION by one: [A,B,C] reads back as [B,C,A]. Because the
 * split happens at RENDER time, even a no-op save flips the read order on
 * every write (parse followed by re-render is an involution), so a
 * compensation applied only at setProperties() was not idempotent.
 *
 * The guard right-rotates every multi-value attribute immediately before
 * file->save() renders the file, and restores the original lists afterwards,
 * so parse(render(rightRotate(L))) == L. That makes both fresh writes and
 * no-op saves round-trip in the caller's order and keeps the on-disk layout
 * stable across repeated saves.
 *
 * This is NOT a reversal: a naive reversal would be wrong for three or more
 * values ([A,B,C] would read back as [A,C,B]).
 *
 * Files written by other taggers keep reading exactly as TagLib merges them
 * (MLO first whenever MLO precedes ECDO) — the guard only stabilizes OUR
 * writes and saves. GUARD: tests/multi-value-tags.test.ts asserts exact-order
 * round-trips AND no-op-save stability for wma with 2 and 3 values on both
 * backends. If a TagLib bump ever fixes the render, those tests go red and
 * this guard must be DELETED, not adjusted (taglib-ilrg).
 */
/*!
 * Whether, in the file as it will be rendered, the Header Extension Object
 * (which holds the Metadata Library Object) comes BEFORE the Extended Content
 * Description Object.
 *
 * The rotation above is not a property of TagLib alone but of each file:
 * ASF::File::read() parses the header objects in FILE ORDER (asffile.cpp), so
 * the Metadata Library values are read first only when the Header Extension
 * Object precedes the ECDO. That holds for this project's fixture, and it is
 * what the guard was written against; in a file whose ECDO comes first,
 * parse(render(L)) == L already, and right-rotating WROTE the values rotated
 * for every reader — TagLib itself, Mutagen (Picard) and Strawberry all read
 * [A,B,C] back as [C,A,B] (seen on real WMA files, music-catalog's tag-writing
 * proof of concept). save() keeps the order of the objects it read and
 * appends a missing ECDO before a missing Header Extension Object
 * (asffile.cpp:636-643), which settles the cases where one is absent.
 */
inline bool asf_header_extension_precedes_ecdo(TagLib::File* file) {
    static const TagLib::ByteVector ecdoGuid(
        "\x40\xA4\xD0\xD2\x07\xE3\xD2\x11\x97\xF0\x00\xA0\xC9\x5E\xA8\x50", 16);
    static const TagLib::ByteVector extensionGuid(
        "\xB5\x03\xBF\x5F\x2E\xA9\xCF\x11\x8E\xE3\x00\xC0\x0C\x20\x53\x65", 16);
    long long ecdoAt = -1;
    long long extensionAt = -1;
    file->seek(0);
    const TagLib::ByteVector header = file->readBlock(30);
    if (header.size() == 30) {
        const unsigned int count = header.toUInt(24, false);
        long long offset = 30;
        for (unsigned int i = 0; i < count && i < 4096; i++) {
            file->seek(offset);
            const TagLib::ByteVector object = file->readBlock(24);
            if (object.size() < 24) break;
            const long long size = object.toLongLong(16, false);
            if (size < 24) break;
            const TagLib::ByteVector guid = object.mid(0, 16);
            if (guid == ecdoGuid && ecdoAt < 0) ecdoAt = offset;
            if (guid == extensionGuid && extensionAt < 0) extensionAt = offset;
            offset += size;
        }
    }
    if (extensionAt < 0) return false;  // appended after the ECDO
    if (ecdoAt < 0) return true;        // the ECDO is appended after it
    return extensionAt < ecdoAt;
}

class ASFMultiValueRotationGuard {
public:
    explicit ASFMultiValueRotationGuard(TagLib::File* file) : m_file(file)
    {
        auto* asf = dynamic_cast<TagLib::ASF::File*>(file);
        if (!asf) return;
        // Only where the parse really reads the Metadata Library first.
        if (!asf_header_extension_precedes_ecdo(file)) return;
        auto* tag = static_cast<TagLib::ASF::Tag*>(asf->tag());
        if (!tag) return;
        auto& map = tag->attributeListMap();
        for (auto& [name, attrs] : map) {
            if (attrs.size() < 2) continue;
            m_saved[name] = attrs;
            TagLib::ASF::Attribute last = attrs.back();
            TagLib::ASF::AttributeList rotated;
            rotated.append(last);
            for (unsigned int i = 0; i + 1 < attrs.size(); i++)
                rotated.append(attrs[i]);
            attrs = rotated;
        }
    }

    ~ASFMultiValueRotationGuard()
    {
        auto* asf = dynamic_cast<TagLib::ASF::File*>(m_file);
        if (!asf) return;
        auto* tag = static_cast<TagLib::ASF::Tag*>(asf->tag());
        if (!tag) return;
        auto& map = tag->attributeListMap();
        for (const auto& [name, attrs] : m_saved)
            map[name] = attrs;
    }

    ASFMultiValueRotationGuard(const ASFMultiValueRotationGuard&) = delete;
    ASFMultiValueRotationGuard& operator=(const ASFMultiValueRotationGuard&) =
        delete;

private:
    TagLib::File* m_file;
    TagLib::Map<TagLib::String, TagLib::ASF::AttributeList> m_saved;
};

} // namespace taglib_wasm

#endif // TAGLIB_ASF_MULTI_VALUE_H
