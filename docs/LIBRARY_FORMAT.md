<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Library Format (`.tclib`)

Version: `1`  
Byte order: **little-endian** for all multi-byte integers and IEEE-754 floats.  
No struct-layout assumptions: readers and writers serialize every field explicitly.

## Publication

`recdep` never overwrites an active library file (safe on Windows where mapped
files cannot be replaced):

1. Write the new library to `library-<N>.tclib.tmp` (in the state directory).
2. Flush and atomically rename to `library-<N>.tclib`, where `<N>` is the next
   positive integer after the current generation.
3. Atomically write `current` containing the UTF-8 filename `library-<N>.tclib\n`.

## File Layout

All sections start at byte offsets given in the 64-byte header. Offsets are
relative to the start of the file. Readers must validate every offset, count,
and bounds check before accessing data.

```text
+----------------------------------+ offset 0
| Header (64 bytes)                |
+----------------------------------+ genres_off
| Genre records (N * 16 bytes)     |
+----------------------------------+ artists_off
| Artist records (N * 24 bytes)    |
+----------------------------------+ albums_off
| Album records (N * 32 bytes)     |
+----------------------------------+ tracks_off
| Track records (N * 96 bytes)     |
+----------------------------------+ strings_off
| UTF-8 String Table (NUL-term.)   |
+----------------------------------+
```

### Header (64 bytes)

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| 0 | 8 | bytes | `magic` | ASCII `"TCLIB\0\0\0"` |
| 8 | 4 | `u32` | `version` | Format version (`1`) |
| 12 | 4 | `u32` | `flags` | Reserved (`0`) |
| 16 | 4 | `u32` | `genre_count` | Number of genre records |
| 20 | 4 | `u32` | `artist_count` | Number of artist records |
| 24 | 4 | `u32` | `album_count` | Number of album records |
| 28 | 4 | `u32` | `track_count` | Number of track records |
| 32 | 4 | `u32` | `genres_off` | Byte offset to genre table |
| 36 | 4 | `u32` | `artists_off` | Byte offset to artist table |
| 40 | 4 | `u32` | `albums_off` | Byte offset to album table |
| 44 | 4 | `u32` | `tracks_off` | Byte offset to track table |
| 48 | 4 | `u32` | `strings_off` | Byte offset to string table |
| 52 | 4 | `u32` | `strings_size` | Size in bytes of string table |
| 56 | 8 | `u64` | `total_size` | Total file size in bytes |

### String Table

Concatenated NUL-terminated UTF-8 strings. Offset `0` is always the empty
string `""`. Every string reference (`*_str`) is a byte offset within
`[0, strings_size)` and must be NUL-terminated before `strings_size`.

### Genre Record (16 bytes)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| 0 | 4 | `u32` | `name_str` |
| 4 | 4 | `u32` | `search_str` (lowercase, accent-folded) |
| 8 | 4 | `u32` | `track_count` |
| 12 | 4 | `u32` | `reserved` (`0`) |

### Artist Record (24 bytes)

Grouped by **album artist** (falling back to track artist, then `"Unknown"`).

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| 0 | 4 | `u32` | `name_str` |
| 4 | 4 | `u32` | `search_str` (lowercase, accent-folded) |
| 8 | 4 | `u32` | `genre_id` |
| 12 | 4 | `u32` | `track_count` |
| 16 | 4 | `u32` | `album_count` |
| 20 | 4 | `u32` | `reserved` (`0`) |

### Album Record (32 bytes)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| 0 | 4 | `u32` | `title_str` |
| 4 | 4 | `u32` | `search_str` (lowercase, accent-folded) |
| 8 | 4 | `u32` | `artist_id` (album artist) |
| 12 | 4 | `u32` | `genre_id` |
| 16 | 2 | `u16` | `year` (`0` if unknown) |
| 18 | 2 | `u16` | `reserved` (`0`) |
| 20 | 4 | `u32` | `track_count` |
| 24 | 4 | `f32` | `rg_album_gain_db` (gain to `-18 LUFS`) |
| 28 | 4 | `f32` | `rg_album_peak` (linear peak, `0` if unset) |

### Track Record (96 bytes)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| 0 | 8 | `u64` | `track_id` (64-bit hash of audio payload without tags) |
| 8 | 4 | `u32` | `title_str` |
| 12 | 4 | `u32` | `artist_str` (track artist display name) |
| 16 | 4 | `u32` | `path_str` (UTF-8 filesystem path) |
| 20 | 4 | `u32` | `search_str` (lowercase, accent-folded: `title artist album genre`) |
| 24 | 4 | `u32` | `genre_id` |
| 28 | 4 | `u32` | `artist_id` (album artist record) |
| 32 | 4 | `u32` | `album_id` |
| 36 | 2 | `u16` | `disc_num` (`0` if unknown) |
| 38 | 2 | `u16` | `track_num` (`0` if unknown) |
| 40 | 2 | `u16` | `year` (`0` if unknown) |
| 42 | 1 | `u8` | `format` (`1`=FLAC, `2`=MP3, `3`=VORBIS, `4`=OPUS, `5`=WAV) |
| 43 | 1 | `u8` | `flags` (bit 0: has ReplayGain, bit 1: RG from tag) |
| 44 | 4 | `u32` | `duration_ms` |
| 48 | 4 | `u32` | `sample_rate` |
| 52 | 4 | `u32` | `channels` |
| 56 | 4 | `f32` | `rg_track_gain_db` (gain to `-18 LUFS`) |
| 60 | 4 | `f32` | `rg_track_peak` (linear peak) |
| 64 | 4 | `f32` | `mood_energy` (`-1.0` to `1.0`) |
| 68 | 4 | `f32` | `mood_brightness` (`-1.0` to `1.0`) |
| 72 | 8 | `u64` | `file_size` (bytes, for incremental rescan) |
| 80 | 8 | `i64` | `file_mtime_sec` (Unix seconds, for incremental rescan) |
| 88 | 8 | `u64` | `reserved` (`0`) |

## ReplayGain Normalization

- Target loudness is **-18.0 LUFS**.
- For FLAC/MP3/Vorbis/WAV, standard `REPLAYGAIN_TRACK_GAIN` / `REPLAYGAIN_ALBUM_GAIN`
  tags are used as-is (relative to `-18 LUFS`).
- For Opus, `R128_TRACK_GAIN` / `R128_ALBUM_GAIN` (Q7.8 dB relative to `-23 LUFS`)
  are converted to `-18 LUFS` by adding `+5.0 dB` plus the Opus header output
  gain (`output_gain / 256.0` dB).
- When gain tags are absent, `recdep` measures integrated loudness using
  `libebur128` and stores `(-18.0 - integrated_lufs)` dB and linear sample peak.
- Audio files are never modified.
