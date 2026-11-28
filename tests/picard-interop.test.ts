/**
 * Interoperability with MusicBrainz Picard and with players that read frames
 * directly (Strawberry): what a PropertyMap write must leave on disk.
 * WASI backend only — the fixes are in the C++ shim (src/capi) and the
 * Emscripten binary was not rebuilt with them.
 *
 *  - TXXX frames created by a write are spelled as Picard spells them
 *    (src/capi/taglib_id3_picard.h);
 *  - an alias a file carries next to its canonical field (Picard writes both
 *    TRACKTOTAL and TOTALTRACKS to Vorbis comments) survives a save that does
 *    not touch that field (src/capi/taglib_alias_spelling.h).
 */
import { describe, expect, it } from "vite-plus/test";
import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { TagLib } from "../src/taglib.ts";
import { FIXTURE_PATH } from "./shared-fixtures.ts";

const latin1 = (bytes: Uint8Array) => new TextDecoder("latin1").decode(bytes);

async function inTemp<T>(
  name: string,
  source: string,
  work: (path: string) => Promise<T>,
): Promise<T> {
  const dir = await mkdtemp(join(tmpdir(), "taglib-picard-"));
  try {
    const path = join(dir, name);
    await writeFile(path, new Uint8Array(await readFile(source)));
    return await work(path);
  } finally {
    await rm(dir, { recursive: true, force: true });
  }
}

async function write(path: string, properties: Record<string, string[]>) {
  const taglib = await TagLib.initialize({ forceWasmType: "wasi" });
  const file = await taglib.open(path);
  try {
    file.setProperties(properties);
    expect(file.save()).toStrictEqual(true);
    await file.saveToFile(path);
  } finally {
    file.dispose();
  }
}

describe("TXXX frames a write creates are spelled as Picard spells them", () => {
  it("writes TXXX:MusicBrainz Artist Id, not TagLib's upper-case description", async () => {
    await inTemp("song.mp3", FIXTURE_PATH.mp3, async (path) => {
      await write(path, {
        musicbrainzArtistId: ["87c5dedd-371d-4a53-9f7f-80522fb7f3cb"],
        acoustidId: ["9ca90cc0-aba6-4d7f-b264-28d71f09ed2f"],
      });
      const text = latin1(new Uint8Array(await readFile(path)));
      expect(text.includes("MusicBrainz Artist Id")).toStrictEqual(true);
      expect(text.includes("MUSICBRAINZ ARTIST ID")).toStrictEqual(false);
      expect(text.includes("Acoustid Id")).toStrictEqual(true);
      expect(text.includes("ACOUSTID ID")).toStrictEqual(false);
    });
  });

  it("still reads the value back, and a second write keeps the spelling", async () => {
    await inTemp("song.mp3", FIXTURE_PATH.mp3, async (path) => {
      await write(path, { musicbrainzArtistId: ["a", "b"] });
      await write(path, { title: ["Another title"] });
      const taglib = await TagLib.initialize({ forceWasmType: "wasi" });
      const file = await taglib.open(path);
      try {
        expect(file.properties().musicbrainzArtistId).toStrictEqual(["a", "b"]);
      } finally {
        file.dispose();
      }
      const text = latin1(new Uint8Array(await readFile(path)));
      expect(text.includes("MusicBrainz Artist Id")).toStrictEqual(true);
      expect(text.includes("MUSICBRAINZ ARTIST ID")).toStrictEqual(false);
    });
  });
});
