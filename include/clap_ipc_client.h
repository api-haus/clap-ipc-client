#pragma once

#include <cstdint>

#include <music_router/params.h>
#include <music_router/wire.h>

#define MR_ABI_VERSION 4

#if defined(_WIN32)
#if defined(MR_CLIENT_BUILD)
#define MR_API __declspec(dllexport)
#else
#define MR_API __declspec(dllimport)
#endif
#else
#define MR_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MrSession MrSession;

typedef enum MrStatus
{
    MR_OK = 0,
    MR_ERR_CONNECT = 1,
    MR_ERR_HANDSHAKE = 2,
    MR_ERR_VERSION = 3,
    MR_ERR_LOAD = 4,
    MR_ERR_NO_NODE = 5,
    MR_ERR_NO_TRACK = 6,
    MR_ERR_INVALID = 7,
    MR_ERR_IO = 8
} MrStatus;

typedef struct MrSessionConfig
{
    const char* control_socket_path;
    std::uint32_t flags;
} MrSessionConfig;

MR_API std::int32_t mr_abi_version(void);
MR_API MrSession* mr_session_create(const MrSessionConfig* cfg);
MR_API void mr_session_destroy(MrSession* session);
MR_API std::uint64_t mr_now_frame(MrSession* session);
MR_API std::uint64_t mr_now_frame_interpolated(MrSession* session);
MR_API std::uint32_t mr_lookahead_frames(MrSession* session);
MR_API std::uint32_t mr_output_latency_frames(MrSession* session);
MR_API std::uint32_t mr_sample_rate(MrSession* session);
MR_API std::int32_t mr_last_error_message(MrSession* session, char* buf, std::int32_t cap);

MR_API std::int32_t mr_create_track(MrSession* session);
MR_API MrStatus mr_destroy_track(MrSession* session, std::int32_t track_id);
MR_API MrStatus mr_load_instrument(MrSession* session, std::int32_t track_id, const char* clap_path,
                                   std::uint32_t plugin_index);
MR_API MrStatus mr_insert_effect(MrSession* session, std::int32_t track_id, std::int32_t slot_index,
                                 const char* clap_path, std::uint32_t plugin_index);
MR_API MrStatus mr_remove_effect(MrSession* session, std::int32_t track_id, std::int32_t slot_index);
MR_API MrStatus mr_set_track_gain(MrSession* session, std::int32_t track_id, float gain);
MR_API MrStatus mr_load_state(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, const char* path);
MR_API MrStatus mr_render_capture(MrSession* session, std::uint32_t blocks, const char* wav_path);

MR_API MrPushResult mr_push_event(MrSession* session, const MrEvent* ev);
MR_API MrPushResult mr_push_events(MrSession* session, const MrEvent* evs, std::int32_t count, std::int32_t* out_pushed);
MR_API MrPushResult mr_push_note_on(MrSession* session, std::int32_t track_id, std::uint32_t sample_time,
                                    std::int32_t note_id, std::int16_t port, std::int16_t channel, std::int16_t key,
                                    double velocity);
MR_API MrPushResult mr_push_note_off(MrSession* session, std::int32_t track_id, std::uint32_t sample_time,
                                     std::int32_t note_id, std::int16_t port, std::int16_t channel, std::int16_t key,
                                     double velocity);
MR_API MrPushResult mr_push_pitch_bend(MrSession* session, std::int32_t track_id, std::uint32_t sample_time,
                                       std::int32_t note_id, double semitones);
MR_API MrPushResult mr_push_param(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                                  std::uint32_t sample_time, std::uint32_t param_id, double value);

MR_API std::int32_t mr_param_count(MrSession* session, std::int32_t track_id, std::int32_t dest_slot);
MR_API MrStatus mr_param_info(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                              std::int32_t index, MrParamInfo* out);
MR_API MrStatus mr_param_info_by_id(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                                    std::uint32_t param_id, MrParamInfo* out);
MR_API std::int32_t mr_param_name(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                                  std::uint32_t param_id, char* buf, std::int32_t cap);
MR_API std::int32_t mr_param_module(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                                    std::uint32_t param_id, char* buf, std::int32_t cap);
MR_API std::int32_t mr_param_value_text(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                                        std::uint32_t param_id, double value, char* buf, std::int32_t cap);
MR_API double mr_param_value(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                             std::uint32_t param_id);

MR_API std::int32_t mr_poll_notification(MrSession* session, MrNotification* out);

MR_API MrStatus mr_show_gui(MrSession* session, std::int32_t track_id, std::int32_t dest_slot);
MR_API MrStatus mr_hide_gui(MrSession* session, std::int32_t track_id, std::int32_t dest_slot);

#ifdef __cplusplus
}
#endif
