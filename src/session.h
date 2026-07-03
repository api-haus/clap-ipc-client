#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <music_router/control.h>
#include <music_router/ring.h>
#include <music_router/wire.h>

#include <clap_ipc_client.h>

#include "control_channel.h"
#include "shm_segment.h"

struct MrParamRecord
{
    MrParamInfo info;
    std::string name;
    std::string module;
};

struct MrParamCache
{
    bool loaded = false;
    std::uint32_t total_count = 0;
    std::vector<MrParamRecord> records;
    std::unordered_map<std::uint32_t, std::size_t> by_id;
};

struct MrSession
{
    static MrSession* create(const MrSessionConfig* cfg);

    std::int32_t createTrack();
    MrStatus destroyTrack(std::int32_t track_id);
    MrStatus loadInstrument(std::int32_t track_id, const char* path, std::uint32_t plugin_index);
    MrStatus insertEffect(std::int32_t track_id, std::int32_t slot_index, const char* path, std::uint32_t plugin_index);
    MrStatus removeEffect(std::int32_t track_id, std::int32_t slot_index);
    MrStatus setTrackGain(std::int32_t track_id, float gain);
    MrStatus loadState(std::int32_t track_id, std::int32_t dest_slot, const char* path);
    MrStatus renderCapture(std::uint32_t blocks, const char* wav_path);

    MrPushResult pushEvent(const MrEvent& ev);
    MrPushResult pushEvents(const MrEvent* evs, std::int32_t count, std::int32_t* out_pushed);
    MrPushResult pushNote(std::uint16_t kind, std::int32_t track_id, std::uint32_t sample_time, std::int32_t note_id,
                          std::int16_t port, std::int16_t channel, std::int16_t key, double velocity);
    MrPushResult pushPitchBend(std::int32_t track_id, std::uint32_t sample_time, std::int32_t note_id, double semitones);
    MrPushResult pushParam(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t sample_time,
                           std::uint32_t param_id, double value);

    std::int32_t paramCount(std::int32_t track_id, std::int32_t dest_slot);
    MrStatus paramInfo(std::int32_t track_id, std::int32_t dest_slot, std::int32_t index, MrParamInfo* out);
    MrStatus paramInfoById(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id, MrParamInfo* out);
    std::int32_t paramName(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id, char* buf,
                           std::int32_t cap);
    std::int32_t paramModule(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id, char* buf,
                             std::int32_t cap);
    std::int32_t paramValueText(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id, double value,
                                char* buf, std::int32_t cap);
    double paramValue(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id);

    std::int32_t pollNotification(MrNotification* out);

    MrStatus showGui(std::int32_t track_id, std::int32_t dest_slot);
    MrStatus hideGui(std::int32_t track_id, std::int32_t dest_slot);

    std::uint64_t nowFrame() const;
    std::uint64_t nowFrameInterpolated();
    std::uint32_t outputLatencyFrames() const;
    std::uint32_t lookaheadFrames() const { return lookahead_frames_; }
    std::uint32_t sampleRate() const { return sample_rate_; }
    std::int32_t lastError(char* buf, std::int32_t cap) const;

private:
    MrPushResult pushStamped(MrEvent ev);
    bool transact(const std::vector<std::uint8_t>& request, std::vector<std::uint8_t>& reply);
    MrStatus transactStatus(const std::vector<std::uint8_t>& request);
    MrStatus applyError(const std::uint8_t* body, std::size_t body_len);
    void setError(const char* message);

    MrParamCache* ensureParams(std::int32_t track_id, std::int32_t dest_slot);
    void invalidateNode(std::int32_t track_id, std::int32_t dest_slot);
    void ingestNotification(const MrNotification& note);
    bool fetchNotifications();

    std::unique_ptr<IControlChannel> control_;
    ShmSegment segment_;
    std::optional<SpscRing> ring_;
    std::uint32_t sample_rate_ = 0;
    std::uint32_t max_block_ = 0;
    std::uint32_t lookahead_frames_ = 0;
    std::uint32_t capacity_ = 0;
    std::uint32_t slot_size_ = 0;
    std::uint32_t next_request_id_ = 1;
    std::uint32_t last_sample_time_ = 0;
    std::uint64_t clock_window_start_ns_ = 0;
    std::uint64_t clock_anchor_frame_ = 0;
    std::uint64_t clock_frame_ = 0;
    double clock_offset_cur_ = 0.0;
    double clock_offset_prev_ = 0.0;
    std::unordered_map<std::uint64_t, MrParamCache> param_cache_;
    std::vector<MrNotification> notify_buf_;
    std::size_t notify_pos_ = 0;
    char last_error_[256] = {};
};
