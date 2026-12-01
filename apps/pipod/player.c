/* Core-0 real player. Queue/list/shuffle/repeat semantics mirror sim_player.c;
 * simulator sources remain independent and are not linked into firmware. */
#include "player.h"
#include "decoder.h"
#include "i2s_out.h"
#include "tlv320dac3100.h"
#include "audio_output.h"
#include "pico/time.h"
#include <stdio.h>
#include <string.h>
#define QUEUE_MAX 512
#define RESTART_THRESHOLD_MS 3000u
static uint32_t queue[QUEUE_MAX], rng = 0x1BADF00Du;
static uint16_t queue_len, queue_pos, attempts;
static const ui_library_t *library;
static media_library_t *media;
static audio_decoder_t decoder;
static ui_track_info_t track;
static ui_play_state_t state;
static uint8_t volume = PLAYER_INITIAL_VOLUME;
static bool shuffle, repeat, has_track, opening, draining;
static uint32_t pending, sent, position;
static uint64_t publish_at, clock_ready;

void player_set_library(const ui_library_t *lib, media_library_t *m) {
    library = lib; media = m;
}
static uint32_t lib_count(ui_list_kind_t list, uint32_t parent) {
    return library && library->count ? library->count(list, parent, library->ctx) : 0;
}
static uint32_t lib_id_at(ui_list_kind_t list, uint32_t parent, uint32_t index) {
    ui_list_item_t item;
    return library && library->get_item &&
        library->get_item(list, parent, index, &item, library->ctx) ? item.id : 0;
}
static uint32_t rnd(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng;
}
static void shuffle_range(uint32_t *items, uint16_t n) {
    for (uint16_t i = n > 1 ? n-1 : 0; i > 0; --i) {
        uint16_t j = (uint16_t)(rnd() % (i+1u));
        uint32_t tmp = items[i]; items[i] = items[j]; items[j] = tmp;
    }
}
static void stop_playback(void) {
    state = UI_PLAY_STOPPED; opening = draining = has_track = false;
    pending = sent = 0;
    tlv_soft_mute(true); i2s_out_pause(true); i2s_out_flush();
    if (media) media_library_release(media);
    ui_set_play_state(state);
}
static void play_index(uint16_t index) {
    if (index >= queue_len) { stop_playback(); return; }
    tlv_soft_mute(true); i2s_out_pause(true); i2s_out_flush();
    queue_pos = index; opening = true; has_track = draining = false;
    state = UI_PLAY_PLAYING; pending = sent = position = 0;
}
static bool advance_relative(int step, bool wrap) {
    if (!queue_len) return false;
    int next = (int)queue_pos + step;
    if (next >= queue_len) { if (!wrap) return false; next = 0; }
    if (next < 0) { if (!wrap) return false; next = queue_len-1; }
    attempts = 0; play_index((uint16_t)next); return true;
}
static void build_queue(ui_list_kind_t list, uint32_t parent, uint32_t selected,
                        uint32_t item_id) {
    ui_list_kind_t songs = UI_LIST_SONGS;
    if (list == UI_LIST_PLAYLIST_SONGS) songs = list;
    else if (list != UI_LIST_SONGS) parent = UI_ID_ALL;
    queue_len = 0;
    uint32_t count = lib_count(songs, parent);
    if (count > QUEUE_MAX) count = QUEUE_MAX;
    for (uint32_t i=0; i<count; ++i) {
        uint32_t id = lib_id_at(songs, parent, i);
        if (id) queue[queue_len++] = id;
    }
    uint16_t start = 0;
    if (item_id) {
        for (uint16_t i=0; i<queue_len; ++i) if (queue[i] == item_id) { start=i; break; }
    } else if (selected < queue_len) start = (uint16_t)selected;
    if (shuffle && queue_len > 1) {
        uint32_t chosen = queue[start]; queue[start] = queue[0]; queue[0] = chosen;
        shuffle_range(queue+1, queue_len-1); start = 0;
    }
    attempts = 0; play_index(start);
}
static void seek_to(uint32_t ms) {
    if (!has_track) return;
    tlv_soft_mute(true); i2s_out_pause(true); i2s_out_flush();
    audio_decoder_seek(&decoder, ms);
    pending = sent = 0; draining = false;
    position = audio_decoder_position(&decoder);
    clock_ready = time_us_64()+1000;
    ui_set_position(position);
}
static void command(const ui_command_t *cmd) {
    switch (cmd->type) {
    case UI_CMD_PLAY_LIST:
        build_queue((ui_list_kind_t)cmd->list, cmd->parent_id, cmd->index, cmd->item_id); break;
    case UI_CMD_TOGGLE_PAUSE:
        if (!has_track) break;
        state = state == UI_PLAY_PLAYING ? UI_PLAY_PAUSED : UI_PLAY_PLAYING;
        tlv_soft_mute(true); i2s_out_pause(true); /* flushes the PCM ring */
        pending = sent = 0; /* drop the partial decode quantum with the ring */
        clock_ready = time_us_64()+1000;
        ui_set_play_state(state); break;
    case UI_CMD_NEXT:
        if (!advance_relative(1, true)) stop_playback();
        break;
    case UI_CMD_PREV:
        if (has_track && position > RESTART_THRESHOLD_MS) seek_to(0);
        else if (!advance_relative(-1, true)) seek_to(0);
        break;
    case UI_CMD_SEEK:
        seek_to(cmd->value < 0 ? 0 : (uint32_t)cmd->value); break;
    case UI_CMD_SET_VOLUME:
        volume = cmd->value < 0 ? 0 : cmd->value > 100 ? 100 : (uint8_t)cmd->value;
        tlv_set_volume(volume); ui_set_volume(volume); break;
    case UI_CMD_SET_SHUFFLE:
        shuffle = cmd->value != 0; ui_set_modes(shuffle, repeat); break;
    case UI_CMD_SET_REPEAT:
        repeat = cmd->value != 0; ui_set_modes(shuffle, repeat); break;
    case UI_CMD_SHUFFLE_ALL:
        build_queue(UI_LIST_SONGS, UI_ID_ALL, 0, 0);
        shuffle_range(queue, queue_len); attempts = 0; play_index(0); break;
    default: break;
    }
}
/* Exactly one candidate per slice: an all-unsupported repeat queue terminates
 * after one traversal rather than spinning forever in the input loop. */
static void open_track(void) {
    media_track_info_t ti;
    bool ok = media && media_library_track(media, queue[queue_pos], &ti);
    if (ok) ok = audio_decoder_open(&decoder, &ti.source, ti.format, ti.sample_rate,
                                   ti.channels, ti.bits_per_sample, ti.duration_ms);
    if (ok) ok = i2s_out_set_rate(decoder.rate) && tlv_set_rate(decoder.rate);
    if (!ok) {
        printf("[audio] skip track %lu: unsupported format/rate or read/config error\n",
               (unsigned long)queue[queue_pos]);
        ++attempts;
        if (attempts >= queue_len || (queue_pos+1 >= queue_len && !repeat)) {
            stop_playback(); return;
        }
        play_index((uint16_t)((queue_pos+1)%queue_len)); return;
    }
    memset(&track, 0, sizeof(track));
    track.track_id = ti.id; track.album_id = ti.album_id;
    snprintf(track.title, sizeof(track.title), "%s", ti.title);
    snprintf(track.artist, sizeof(track.artist), "%s", ti.artist);
    snprintf(track.album, sizeof(track.album), "%s", ti.album);
    track.duration_ms = ti.duration_ms;
    track.queue_index = queue_pos+1; track.queue_length = queue_len;
    ui_set_now_playing(&track); ui_set_play_state(state); ui_set_position(0);
    opening = false; has_track = true; attempts = 0;
    clock_ready = time_us_64()+12000; /* PLL lock, without blocking input */
}
void player_init(void) {
    queue_len = queue_pos = 0; has_track = opening = draining = false;
    state = UI_PLAY_STOPPED; volume = PLAYER_INITIAL_VOLUME;
    shuffle = repeat = false; tlv_set_volume(volume); tlv_soft_mute(true);
    ui_set_play_state(state); ui_set_volume(volume); ui_set_modes(false, false);
    ui_set_battery(100, false); /* No battery ADC is wired; not a fake drain. */
}
void player_update(void) {
    audio_output_update();
    ui_command_t cmd;
    if (ui_poll_command(&cmd)) command(&cmd); /* bounded command work */
    if (opening) { open_track(); return; }
    if (!has_track || state != UI_PLAY_PLAYING) return;
    uint64_t now = time_us_64();
    if (now < clock_ready) return;
    if (!pending && !draining && i2s_out_free_frames()) {
        int frames = audio_decoder_step(&decoder); /* one decode quantum */
        if (frames < 0) {
            if (frames == -2) printf("[audio] decode/read error; advancing\n");
            draining = true;
        } else { pending = (uint32_t)frames; sent = 0; }
    }
    if (pending) {
        uint32_t n = i2s_out_write(decoder.pcm+sent*2, pending);
        pending -= n; sent += n;
    }
    i2s_out_stats_t stats = i2s_out_stats();
    if (stats.queued_frames) { i2s_out_pause(false); tlv_soft_mute(false); }
    uint32_t ahead = pending + stats.queued_frames;
    uint32_t decoded = audio_decoder_position(&decoder);
    uint32_t delay = decoder.rate ? ahead*1000/decoder.rate : 0;
    position = decoded > delay ? decoded-delay : 0;
    if (now-publish_at >= 100000) { publish_at = now; ui_set_position(position); }
    if (draining && !pending && !stats.queued_frames) {
        if (!advance_relative(1, repeat)) stop_playback();
    }
}
void player_print_status(void) {
    i2s_out_stats_t stats = i2s_out_stats();
    printf("[player] %s %u/%u %s - %s pos %lu ms vol %u underruns %lu output %s\n",
           state == UI_PLAY_PLAYING ? "playing" : state == UI_PLAY_PAUSED ? "paused" : "stopped",
           has_track ? queue_pos+1 : 0, queue_len, has_track ? track.artist : "",
           has_track ? track.title : "", (unsigned long)position, volume,
           (unsigned long)stats.underruns,
           audio_output_current() == TLV_OUT_HEADPHONES ? "headphones" : "speaker");
}
