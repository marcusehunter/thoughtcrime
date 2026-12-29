/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_STATE_H
#define TC_STATE_H

/*
 * Persistent daemon player state (stored in "state", written atomically).
 * Pure ISO C11; never overwrites user config files.
 */

#include "platform/tc_platform.h"

#include <stdint.h>

#define TC_QUEUE_MAX 256
#define TC_RATINGS_MAX 256
#define TC_BLOCKS_MAX 128

typedef enum tc_play_state {
    TC_PLAY_STOPPED = 0,
    TC_PLAY_PLAYING = 1,
    TC_PLAY_PAUSED  = 2
} tc_play_state;

typedef enum tc_shuffle_mode {
    TC_SHUFFLE_OFF   = 0,
    TC_SHUFFLE_ALBUM = 1,
    TC_SHUFFLE_PLAIN = 2,
    TC_SHUFFLE_SMART = 3
} tc_shuffle_mode;

typedef enum tc_repeat_mode {
    TC_REPEAT_OFF = 0,
    TC_REPEAT_ONE = 1,
    TC_REPEAT_ALL = 2
} tc_repeat_mode;

typedef struct tc_rating_entry {
    uint64_t track_id;
    uint8_t stars; /* 1..5 */
} tc_rating_entry;

typedef struct tc_block_entry {
    uint8_t scope; /* 0=track, 1=artist, 2=genre */
    uint64_t id;
    int64_t expires_at; /* Unix seconds, zero means never */
} tc_block_entry;

#define TC_MOOD_SECONDS (2 * 3600)

typedef struct tc_player_state {
    tc_play_state play_state;
    uint32_t current_idx;
    uint64_t pos_ms;
    int volume; /* 0..100 */
    tc_shuffle_mode shuffle;
    tc_repeat_mode repeat;
    int lift_mode; /* 0=match, 1=lift */
    float focus;
    int private_mode;
    int mood_set;
    float mood_energy;
    float mood_brightness;
    int64_t mood_at; /* when the mood was last set; it lasts two hours */

    uint32_t queue[TC_QUEUE_MAX];
    uint32_t queue_count;

    tc_rating_entry ratings[TC_RATINGS_MAX];
    uint32_t rating_count;

    tc_block_entry blocks[TC_BLOCKS_MAX];
    uint32_t block_count;
} tc_player_state;

void tc_state_defaults(tc_player_state *s);
int tc_state_prune_blocks(tc_player_state *s, int64_t now);
tc_status tc_state_load(tc_player_state *s, const char *path);
tc_status tc_state_save_atomic(const tc_player_state *s, const char *path);

const char *tc_play_state_str(tc_play_state ps);
const char *tc_shuffle_str(tc_shuffle_mode m);
const char *tc_repeat_str(tc_repeat_mode m);

#endif /* TC_STATE_H */
