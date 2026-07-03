#include "session.h"

#include <limits>

extern "C"
{
std::int32_t mr_abi_version(void)
{
    return MR_ABI_VERSION;
}

MrSession* mr_session_create(const MrSessionConfig* cfg)
{
    return MrSession::create(cfg);
}

void mr_session_destroy(MrSession* session)
{
    delete session;
}

std::uint64_t mr_now_frame(MrSession* session)
{
    return session != nullptr ? session->nowFrame() : 0;
}

std::uint64_t mr_now_frame_interpolated(MrSession* session)
{
    return session != nullptr ? session->nowFrameInterpolated() : 0;
}

std::uint32_t mr_lookahead_frames(MrSession* session)
{
    return session != nullptr ? session->lookaheadFrames() : 0;
}

std::uint32_t mr_output_latency_frames(MrSession* session)
{
    return session != nullptr ? session->outputLatencyFrames() : 0;
}

std::uint32_t mr_sample_rate(MrSession* session)
{
    return session != nullptr ? session->sampleRate() : 0;
}

std::int32_t mr_last_error_message(MrSession* session, char* buf, std::int32_t cap)
{
    return session != nullptr ? session->lastError(buf, cap) : 0;
}

std::int32_t mr_create_track(MrSession* session)
{
    return session != nullptr ? session->createTrack() : -1;
}

MrStatus mr_destroy_track(MrSession* session, std::int32_t track_id)
{
    return session != nullptr ? session->destroyTrack(track_id) : MR_ERR_INVALID;
}

MrStatus mr_load_instrument(MrSession* session, std::int32_t track_id, const char* clap_path,
                            std::uint32_t plugin_index)
{
    return session != nullptr ? session->loadInstrument(track_id, clap_path, plugin_index) : MR_ERR_INVALID;
}

MrStatus mr_insert_effect(MrSession* session, std::int32_t track_id, std::int32_t slot_index, const char* clap_path,
                          std::uint32_t plugin_index)
{
    return session != nullptr ? session->insertEffect(track_id, slot_index, clap_path, plugin_index) : MR_ERR_INVALID;
}

MrStatus mr_remove_effect(MrSession* session, std::int32_t track_id, std::int32_t slot_index)
{
    return session != nullptr ? session->removeEffect(track_id, slot_index) : MR_ERR_INVALID;
}

MrStatus mr_set_track_gain(MrSession* session, std::int32_t track_id, float gain)
{
    return session != nullptr ? session->setTrackGain(track_id, gain) : MR_ERR_INVALID;
}

MrStatus mr_load_state(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, const char* path)
{
    return session != nullptr ? session->loadState(track_id, dest_slot, path) : MR_ERR_INVALID;
}

MrStatus mr_render_capture(MrSession* session, std::uint32_t blocks, const char* wav_path)
{
    return session != nullptr ? session->renderCapture(blocks, wav_path) : MR_ERR_INVALID;
}

MrPushResult mr_push_event(MrSession* session, const MrEvent* ev)
{
    return (session != nullptr && ev != nullptr) ? session->pushEvent(*ev) : MR_PUSH_NO_SESSION;
}

MrPushResult mr_push_events(MrSession* session, const MrEvent* evs, std::int32_t count, std::int32_t* out_pushed)
{
    if (session == nullptr)
    {
        if (out_pushed != nullptr)
        {
            *out_pushed = 0;
        }
        return MR_PUSH_NO_SESSION;
    }
    return session->pushEvents(evs, count, out_pushed);
}

MrPushResult mr_push_note_on(MrSession* session, std::int32_t track_id, std::uint32_t sample_time, std::int32_t note_id,
                             std::int16_t port, std::int16_t channel, std::int16_t key, double velocity)
{
    return session != nullptr
        ? session->pushNote(MR_EV_NOTE_ON, track_id, sample_time, note_id, port, channel, key, velocity)
        : MR_PUSH_NO_SESSION;
}

MrPushResult mr_push_note_off(MrSession* session, std::int32_t track_id, std::uint32_t sample_time, std::int32_t note_id,
                              std::int16_t port, std::int16_t channel, std::int16_t key, double velocity)
{
    return session != nullptr
        ? session->pushNote(MR_EV_NOTE_OFF, track_id, sample_time, note_id, port, channel, key, velocity)
        : MR_PUSH_NO_SESSION;
}

MrPushResult mr_push_pitch_bend(MrSession* session, std::int32_t track_id, std::uint32_t sample_time,
                                std::int32_t note_id, double semitones)
{
    return session != nullptr ? session->pushPitchBend(track_id, sample_time, note_id, semitones) : MR_PUSH_NO_SESSION;
}

MrPushResult mr_push_param(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, std::uint32_t sample_time,
                           std::uint32_t param_id, double value)
{
    return session != nullptr ? session->pushParam(track_id, dest_slot, sample_time, param_id, value)
                              : MR_PUSH_NO_SESSION;
}

std::int32_t mr_param_count(MrSession* session, std::int32_t track_id, std::int32_t dest_slot)
{
    return session != nullptr ? session->paramCount(track_id, dest_slot) : -1;
}

MrStatus mr_param_info(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, std::int32_t index,
                       MrParamInfo* out)
{
    return session != nullptr ? session->paramInfo(track_id, dest_slot, index, out) : MR_ERR_INVALID;
}

MrStatus mr_param_info_by_id(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id,
                             MrParamInfo* out)
{
    return session != nullptr ? session->paramInfoById(track_id, dest_slot, param_id, out) : MR_ERR_INVALID;
}

std::int32_t mr_param_name(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id,
                           char* buf, std::int32_t cap)
{
    return session != nullptr ? session->paramName(track_id, dest_slot, param_id, buf, cap) : -1;
}

std::int32_t mr_param_module(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id,
                             char* buf, std::int32_t cap)
{
    return session != nullptr ? session->paramModule(track_id, dest_slot, param_id, buf, cap) : -1;
}

std::int32_t mr_param_value_text(MrSession* session, std::int32_t track_id, std::int32_t dest_slot,
                                 std::uint32_t param_id, double value, char* buf, std::int32_t cap)
{
    return session != nullptr ? session->paramValueText(track_id, dest_slot, param_id, value, buf, cap) : -1;
}

double mr_param_value(MrSession* session, std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id)
{
    return session != nullptr ? session->paramValue(track_id, dest_slot, param_id)
                              : std::numeric_limits<double>::quiet_NaN();
}

std::int32_t mr_poll_notification(MrSession* session, MrNotification* out)
{
    return session != nullptr ? session->pollNotification(out) : 0;
}

MrStatus mr_show_gui(MrSession* session, std::int32_t track_id, std::int32_t dest_slot)
{
    return session != nullptr ? session->showGui(track_id, dest_slot) : MR_ERR_INVALID;
}

MrStatus mr_hide_gui(MrSession* session, std::int32_t track_id, std::int32_t dest_slot)
{
    return session != nullptr ? session->hideGui(track_id, dest_slot) : MR_ERR_INVALID;
}
}
