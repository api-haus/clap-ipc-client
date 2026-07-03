#include "session.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <thread>

namespace
{
constexpr int kDefaultConnectTimeoutMs = 3000;
constexpr int kConnectPollMs = 20;
constexpr std::uint32_t kParamPageSize = 128;
constexpr std::uint32_t kNotifyBatch = 64;
constexpr double kMaxClockExtrapolationSeconds = 0.1;
constexpr std::uint64_t kClockWindowNs = 2'000'000'000;

int connect_timeout_ms()
{
    const char* env = std::getenv("MR_CONNECT_TIMEOUT_MS");
    if (env == nullptr)
    {
        return kDefaultConnectTimeoutMs;
    }
    char* end = nullptr;
    const long value = std::strtol(env, &end, 10);
    if (end == env || value < 0)
    {
        return kDefaultConnectTimeoutMs;
    }
    return static_cast<int>(value);
}

std::unique_ptr<IControlChannel> connect_with_retry(const char* path)
{
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(connect_timeout_ms());
    for (;;)
    {
        auto control = mr_connect_control(path);
        if (control && control->good())
        {
            return control;
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return nullptr;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(kConnectPollMs));
    }
}

void put_header(std::vector<std::uint8_t>& buf, std::uint16_t type, std::uint16_t flags, std::uint32_t request_id)
{
    const MrMsgHeader header = {type, flags, request_id};
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&header);
    buf.insert(buf.end(), bytes, bytes + sizeof(header));
}

template <class T>
void put_pod(std::vector<std::uint8_t>& buf, const T& value)
{
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&value);
    buf.insert(buf.end(), bytes, bytes + sizeof(T));
}

void put_bytes(std::vector<std::uint8_t>& buf, const void* data, std::size_t n)
{
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    buf.insert(buf.end(), bytes, bytes + n);
}

struct ReplyView
{
    const MrMsgHeader* header;
    const std::uint8_t* body;
    std::size_t body_len;
};

bool parse_reply(const std::vector<std::uint8_t>& reply, ReplyView& out)
{
    if (reply.size() < sizeof(MrMsgHeader))
    {
        return false;
    }
    out.header = reinterpret_cast<const MrMsgHeader*>(reply.data());
    out.body = reply.data() + sizeof(MrMsgHeader);
    out.body_len = reply.size() - sizeof(MrMsgHeader);
    return true;
}

std::uint64_t node_key(std::int32_t track_id, std::int32_t dest_slot)
{
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(track_id)) << 32)
        | static_cast<std::uint64_t>(static_cast<std::uint32_t>(dest_slot));
}

std::int32_t copy_out(const char* data, std::size_t len, char* buf, std::int32_t cap)
{
    if (buf != nullptr && cap > 0)
    {
        std::size_t n = len;
        if (n > static_cast<std::size_t>(cap - 1))
        {
            n = static_cast<std::size_t>(cap - 1);
        }
        std::memcpy(buf, data, n);
        buf[n] = '\0';
    }
    return static_cast<std::int32_t>(len);
}

bool read_string(const std::uint8_t*& cursor, const std::uint8_t* end, std::string& out)
{
    if (static_cast<std::size_t>(end - cursor) < sizeof(std::uint32_t))
    {
        return false;
    }
    std::uint32_t len = 0;
    std::memcpy(&len, cursor, sizeof(len));
    cursor += sizeof(len);
    if (static_cast<std::size_t>(end - cursor) < len)
    {
        return false;
    }
    out.assign(reinterpret_cast<const char*>(cursor), len);
    cursor += len;
    return true;
}

bool decode_param_page(const std::uint8_t* body, std::size_t body_len, MrParamListReply& hdr, MrParamCache& cache)
{
    if (body_len < sizeof(MrParamListReply))
    {
        return false;
    }
    std::memcpy(&hdr, body, sizeof(hdr));

    const std::uint8_t* cursor = body + sizeof(MrParamListReply);
    const std::uint8_t* end = body + body_len;
    const std::size_t records_bytes = static_cast<std::size_t>(hdr.returned_count) * sizeof(MrParamInfo);
    if (static_cast<std::size_t>(end - cursor) < records_bytes)
    {
        return false;
    }

    const std::size_t first = cache.records.size();
    for (std::uint32_t i = 0; i < hdr.returned_count; ++i)
    {
        MrParamRecord rec = {};
        std::memcpy(&rec.info, cursor, sizeof(MrParamInfo));
        cursor += sizeof(MrParamInfo);
        cache.records.push_back(std::move(rec));
    }
    for (std::uint32_t i = 0; i < hdr.returned_count; ++i)
    {
        MrParamRecord& rec = cache.records[first + i];
        if (!read_string(cursor, end, rec.name) || !read_string(cursor, end, rec.module))
        {
            return false;
        }
        cache.by_id[rec.info.id] = first + i;
    }
    return true;
}
}

MrSession* MrSession::create(const MrSessionConfig* cfg)
{
    if (cfg == nullptr || cfg->control_socket_path == nullptr)
    {
        return nullptr;
    }

    auto control = connect_with_retry(cfg->control_socket_path);
    if (!control || !control->good())
    {
        return nullptr;
    }

    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_HELLO, 0, 1);
    const MrHelloBody hello = {MR_RING_MAGIC, MR_PROTO_VERSION};
    put_pod(request, hello);
    if (!control->send(request.data(), request.size()))
    {
        return nullptr;
    }

    std::vector<std::uint8_t> reply;
    if (!control->recv(reply))
    {
        return nullptr;
    }

    ReplyView view = {};
    if (!parse_reply(reply, view) || view.header->type != MR_MSG_WELCOME || view.body_len < sizeof(MrWelcomeBody))
    {
        return nullptr;
    }

    MrWelcomeBody welcome = {};
    std::memcpy(&welcome, view.body, sizeof(welcome));
    if (welcome.magic != MR_RING_MAGIC || welcome.proto_version != MR_PROTO_VERSION)
    {
        return nullptr;
    }

    char shm_name[MR_SHM_NAME_MAX];
    std::memcpy(shm_name, welcome.shm_name, MR_SHM_NAME_MAX);
    shm_name[MR_SHM_NAME_MAX - 1] = '\0';

    ShmSegment segment = ShmSegment::OpenClient(shm_name);
    if (!segment.valid())
    {
        return nullptr;
    }

    SpscRing ring = SpscRing::attach(segment.base());
    if (!ring.valid())
    {
        return nullptr;
    }

    auto* session = new MrSession();
    session->control_ = std::move(control);
    session->segment_ = std::move(segment);
    session->ring_ = ring;

    const MrRingHeader* header = ring.header();
    session->capacity_ = header->capacity;
    session->slot_size_ = header->slot_size;
    session->sample_rate_ = header->sample_rate;
    session->max_block_ = header->max_block;
    session->lookahead_frames_ = header->lookahead_frames;
    session->next_request_id_ = 2;
    return session;
}

std::int32_t MrSession::createTrack()
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_CREATE_TRACK, 0, next_request_id_++);

    std::vector<std::uint8_t> reply;
    if (!transact(request, reply))
    {
        return -1;
    }

    ReplyView view = {};
    if (!parse_reply(reply, view))
    {
        setError("malformed reply to create_track");
        return -1;
    }
    if (view.header->type == MR_MSG_ERROR)
    {
        applyError(view.body, view.body_len);
        return -1;
    }
    if (view.body_len < sizeof(MrCreateTrackReply))
    {
        setError("short create_track reply");
        return -1;
    }

    MrCreateTrackReply result = {};
    std::memcpy(&result, view.body, sizeof(result));
    if (result.status != MR_OK)
    {
        setError("host rejected create_track");
        return -1;
    }
    return static_cast<std::int32_t>(result.track_id);
}

MrStatus MrSession::destroyTrack(std::int32_t track_id)
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_DESTROY_TRACK, 0, next_request_id_++);
    const MrDestroyTrackBody body = {static_cast<std::uint32_t>(track_id)};
    put_pod(request, body);
    return transactStatus(request);
}

MrStatus MrSession::loadInstrument(std::int32_t track_id, const char* path, std::uint32_t plugin_index)
{
    if (path == nullptr)
    {
        setError("null instrument path");
        return MR_ERR_INVALID;
    }
    const std::uint32_t path_len = static_cast<std::uint32_t>(std::strlen(path));
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_LOAD_INSTRUMENT, 0, next_request_id_++);
    const MrLoadInstrumentBody body = {static_cast<std::uint32_t>(track_id), plugin_index, path_len};
    put_pod(request, body);
    put_bytes(request, path, path_len);
    return transactStatus(request);
}

MrStatus MrSession::insertEffect(std::int32_t track_id, std::int32_t slot_index, const char* path,
                                 std::uint32_t plugin_index)
{
    if (path == nullptr)
    {
        setError("null effect path");
        return MR_ERR_INVALID;
    }
    const std::uint32_t path_len = static_cast<std::uint32_t>(std::strlen(path));
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_INSERT_EFFECT, 0, next_request_id_++);
    const MrInsertEffectBody body = {static_cast<std::uint32_t>(track_id), slot_index, plugin_index, path_len};
    put_pod(request, body);
    put_bytes(request, path, path_len);
    return transactStatus(request);
}

MrStatus MrSession::removeEffect(std::int32_t track_id, std::int32_t slot_index)
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_REMOVE_EFFECT, 0, next_request_id_++);
    const MrRemoveEffectBody body = {static_cast<std::uint32_t>(track_id), slot_index};
    put_pod(request, body);
    return transactStatus(request);
}

MrStatus MrSession::setTrackGain(std::int32_t track_id, float gain)
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_SET_TRACK_GAIN, 0, next_request_id_++);
    const MrSetTrackGainBody body = {static_cast<std::uint32_t>(track_id), gain};
    put_pod(request, body);
    return transactStatus(request);
}

MrStatus MrSession::loadState(std::int32_t track_id, std::int32_t dest_slot, const char* path)
{
    if (path == nullptr)
    {
        setError("null state path");
        return MR_ERR_INVALID;
    }
    const std::uint32_t path_len = static_cast<std::uint32_t>(std::strlen(path));
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_LOAD_STATE, 0, next_request_id_++);
    const MrLoadStateBody body = {static_cast<std::uint32_t>(track_id), dest_slot, path_len};
    put_pod(request, body);
    put_bytes(request, path, path_len);
    return transactStatus(request);
}

MrStatus MrSession::renderCapture(std::uint32_t blocks, const char* wav_path)
{
    if (wav_path == nullptr)
    {
        setError("null capture path");
        return MR_ERR_INVALID;
    }
    const std::uint32_t path_len = static_cast<std::uint32_t>(std::strlen(wav_path));
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_RENDER_CAPTURE, 0, next_request_id_++);
    const MrRenderCaptureBody body = {blocks, path_len};
    put_pod(request, body);
    put_bytes(request, wav_path, path_len);
    return transactStatus(request);
}

MrPushResult MrSession::pushEvent(const MrEvent& ev)
{
    return pushStamped(ev);
}

MrPushResult MrSession::pushEvents(const MrEvent* evs, std::int32_t count, std::int32_t* out_pushed)
{
    std::int32_t pushed = 0;
    MrPushResult result = MR_PUSH_OK;
    if (!ring_)
    {
        result = MR_PUSH_NO_SESSION;
    }
    else if (evs != nullptr)
    {
        for (std::int32_t i = 0; i < count; ++i)
        {
            const MrPushResult one = pushStamped(evs[i]);
            if (one != MR_PUSH_OK)
            {
                result = one;
                break;
            }
            ++pushed;
        }
    }
    if (out_pushed != nullptr)
    {
        *out_pushed = pushed;
    }
    return result;
}

MrPushResult MrSession::pushNote(std::uint16_t kind, std::int32_t track_id, std::uint32_t sample_time,
                                 std::int32_t note_id, std::int16_t port, std::int16_t channel, std::int16_t key,
                                 double velocity)
{
    MrEvent ev = {};
    ev.sample_time = sample_time;
    ev.kind = kind;
    ev.flags = 0;
    ev.track_id = static_cast<std::uint16_t>(track_id);
    ev.dest_slot = static_cast<std::int16_t>(MR_DEST_INSTRUMENT);
    ev.u.note.note_id = note_id;
    ev.u.note.port = port;
    ev.u.note.channel = channel;
    ev.u.note.key = key;
    ev.u.note.velocity = velocity;
    return pushStamped(ev);
}

MrPushResult MrSession::pushPitchBend(std::int32_t track_id, std::uint32_t sample_time, std::int32_t note_id,
                                      double semitones)
{
    MrEvent ev = {};
    ev.sample_time = sample_time;
    ev.kind = MR_EV_NOTE_EXPR;
    ev.flags = 0;
    ev.track_id = static_cast<std::uint16_t>(track_id);
    ev.dest_slot = static_cast<std::int16_t>(MR_DEST_INSTRUMENT);
    ev.u.expr.expression_id = MR_EXPR_TUNING;
    ev.u.expr.note_id = note_id;
    ev.u.expr.port = -1;
    ev.u.expr.channel = -1;
    ev.u.expr.key = -1;
    ev.u.expr.value = semitones;
    return pushStamped(ev);
}

MrPushResult MrSession::pushParam(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t sample_time,
                                  std::uint32_t param_id, double value)
{
    MrEvent ev = {};
    ev.sample_time = sample_time;
    ev.kind = MR_EV_PARAM;
    ev.flags = 0;
    ev.track_id = static_cast<std::uint16_t>(track_id);
    ev.dest_slot = static_cast<std::int16_t>(dest_slot);
    ev.u.param.param_id = param_id;
    ev.u.param.note_id = -1;
    ev.u.param.value = value;
    return pushStamped(ev);
}

std::uint64_t MrSession::nowFrame() const
{
    if (!ring_)
    {
        return 0;
    }
    return ring_->stream_frame();
}

std::uint64_t MrSession::nowFrameInterpolated()
{
    if (!ring_)
    {
        return 0;
    }
    const MrClockSample sample = ring_->clock_sample();
    if (sample.mono_ns == 0 || sample_rate_ == 0)
    {
        return sample.stream_frame;
    }
    if (sample.stream_frame < clock_anchor_frame_)
    {
        clock_window_start_ns_ = 0;
        clock_frame_ = 0;
    }
    clock_anchor_frame_ = sample.stream_frame;

    const double ns_per_frame = 1e9 / sample_rate_;
    const double offset = static_cast<double>(sample.mono_ns)
        - static_cast<double>(sample.stream_frame) * ns_per_frame;
    const std::uint64_t now_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
    if (clock_window_start_ns_ == 0)
    {
        clock_window_start_ns_ = now_ns;
        clock_offset_cur_ = offset;
        clock_offset_prev_ = offset;
    }
    if (now_ns - clock_window_start_ns_ > kClockWindowNs)
    {
        clock_window_start_ns_ = now_ns;
        clock_offset_prev_ = clock_offset_cur_;
        clock_offset_cur_ = offset;
    }
    if (offset < clock_offset_cur_)
    {
        clock_offset_cur_ = offset;
    }
    const double tightest = clock_offset_cur_ < clock_offset_prev_ ? clock_offset_cur_ : clock_offset_prev_;

    double estimated = (static_cast<double>(now_ns) - tightest) / ns_per_frame;
    const double lower = static_cast<double>(sample.stream_frame);
    const double upper = lower + kMaxClockExtrapolationSeconds * sample_rate_;
    estimated = estimated < lower ? lower : (estimated > upper ? upper : estimated);

    const std::uint64_t frame = static_cast<std::uint64_t>(std::llround(estimated));
    if (frame > clock_frame_)
    {
        clock_frame_ = frame;
    }
    return clock_frame_;
}

std::uint32_t MrSession::outputLatencyFrames() const
{
    if (!ring_)
    {
        return 0;
    }
    return ring_->output_latency_frames();
}

std::int32_t MrSession::lastError(char* buf, std::int32_t cap) const
{
    if (buf == nullptr || cap <= 0)
    {
        return 0;
    }
    std::int32_t length = static_cast<std::int32_t>(std::strlen(last_error_));
    if (length > cap - 1)
    {
        length = cap - 1;
    }
    std::memcpy(buf, last_error_, static_cast<std::size_t>(length));
    buf[length] = '\0';
    return length;
}

MrPushResult MrSession::pushStamped(MrEvent ev)
{
    if (!ring_)
    {
        return MR_PUSH_NO_SESSION;
    }
    if (ev.sample_time < last_sample_time_)
    {
        ev.sample_time = last_sample_time_;
    }
    last_sample_time_ = ev.sample_time;
    return ring_->push(ev);
}

bool MrSession::transact(const std::vector<std::uint8_t>& request, std::vector<std::uint8_t>& reply)
{
    if (!control_ || !control_->good())
    {
        setError("control channel is not connected");
        return false;
    }
    if (!control_->send(request.data(), request.size()))
    {
        setError("control channel send failed");
        return false;
    }
    if (!control_->recv(reply))
    {
        setError("control channel receive failed");
        return false;
    }
    return true;
}

MrStatus MrSession::transactStatus(const std::vector<std::uint8_t>& request)
{
    std::vector<std::uint8_t> reply;
    if (!transact(request, reply))
    {
        return MR_ERR_IO;
    }
    ReplyView view = {};
    if (!parse_reply(reply, view))
    {
        setError("malformed control reply");
        return MR_ERR_IO;
    }
    if (view.header->type == MR_MSG_ERROR)
    {
        return applyError(view.body, view.body_len);
    }
    if (view.body_len < sizeof(std::uint32_t))
    {
        setError("short control reply");
        return MR_ERR_IO;
    }
    std::uint32_t status = 0;
    std::memcpy(&status, view.body, sizeof(status));
    if (status != MR_OK)
    {
        setError("host returned an error status");
    }
    return static_cast<MrStatus>(status);
}

MrStatus MrSession::applyError(const std::uint8_t* body, std::size_t body_len)
{
    if (body_len < sizeof(MrErrorBody))
    {
        setError("malformed error frame");
        return MR_ERR_IO;
    }
    MrErrorBody error = {};
    std::memcpy(&error, body, sizeof(error));

    const std::size_t available = body_len - sizeof(MrErrorBody);
    std::size_t message_len = error.msg_len < available ? error.msg_len : available;
    const std::size_t cap = sizeof(last_error_) - 1;
    if (message_len > cap)
    {
        message_len = cap;
    }
    std::memcpy(last_error_, body + sizeof(MrErrorBody), message_len);
    last_error_[message_len] = '\0';
    return static_cast<MrStatus>(error.status);
}

void MrSession::setError(const char* message)
{
    if (message == nullptr)
    {
        last_error_[0] = '\0';
        return;
    }
    std::strncpy(last_error_, message, sizeof(last_error_) - 1);
    last_error_[sizeof(last_error_) - 1] = '\0';
}

void MrSession::invalidateNode(std::int32_t track_id, std::int32_t dest_slot)
{
    param_cache_.erase(node_key(track_id, dest_slot));
}

MrParamCache* MrSession::ensureParams(std::int32_t track_id, std::int32_t dest_slot)
{
    MrParamCache& cache = param_cache_[node_key(track_id, dest_slot)];
    if (cache.loaded)
    {
        return &cache;
    }
    cache.records.clear();
    cache.by_id.clear();
    cache.total_count = 0;

    std::uint32_t start_index = 0;
    for (;;)
    {
        std::vector<std::uint8_t> request;
        put_header(request, MR_MSG_GET_PARAMS, 0, next_request_id_++);
        const MrGetParamsBody body = {static_cast<std::uint32_t>(track_id), dest_slot, start_index, kParamPageSize};
        put_pod(request, body);

        std::vector<std::uint8_t> reply;
        if (!transact(request, reply))
        {
            invalidateNode(track_id, dest_slot);
            return nullptr;
        }
        ReplyView view = {};
        if (!parse_reply(reply, view))
        {
            setError("malformed param-list reply");
            invalidateNode(track_id, dest_slot);
            return nullptr;
        }
        if (view.header->type == MR_MSG_ERROR)
        {
            applyError(view.body, view.body_len);
            invalidateNode(track_id, dest_slot);
            return nullptr;
        }
        MrParamListReply page = {};
        if (!decode_param_page(view.body, view.body_len, page, cache))
        {
            setError("malformed param-list frame tail");
            invalidateNode(track_id, dest_slot);
            return nullptr;
        }
        if (page.status != MR_OK)
        {
            setError("host rejected get_params");
            invalidateNode(track_id, dest_slot);
            return nullptr;
        }
        cache.total_count = page.total_count;
        start_index += page.returned_count;
        if (cache.records.size() >= page.total_count)
        {
            break;
        }
        if (page.returned_count == 0)
        {
            setError("param paging stalled before total_count");
            invalidateNode(track_id, dest_slot);
            return nullptr;
        }
    }
    cache.loaded = true;
    return &cache;
}

std::int32_t MrSession::paramCount(std::int32_t track_id, std::int32_t dest_slot)
{
    const MrParamCache* cache = ensureParams(track_id, dest_slot);
    return cache != nullptr ? static_cast<std::int32_t>(cache->total_count) : -1;
}

MrStatus MrSession::paramInfo(std::int32_t track_id, std::int32_t dest_slot, std::int32_t index, MrParamInfo* out)
{
    if (out == nullptr)
    {
        setError("null param-info out pointer");
        return MR_ERR_INVALID;
    }
    const MrParamCache* cache = ensureParams(track_id, dest_slot);
    if (cache == nullptr)
    {
        return MR_ERR_IO;
    }
    if (index < 0 || static_cast<std::size_t>(index) >= cache->records.size())
    {
        setError("param index out of range");
        return MR_ERR_INVALID;
    }
    *out = cache->records[static_cast<std::size_t>(index)].info;
    return MR_OK;
}

MrStatus MrSession::paramInfoById(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id,
                                  MrParamInfo* out)
{
    if (out == nullptr)
    {
        setError("null param-info out pointer");
        return MR_ERR_INVALID;
    }
    const MrParamCache* cache = ensureParams(track_id, dest_slot);
    if (cache == nullptr)
    {
        return MR_ERR_IO;
    }
    const auto it = cache->by_id.find(param_id);
    if (it == cache->by_id.end())
    {
        setError("unknown param id");
        return MR_ERR_INVALID;
    }
    *out = cache->records[it->second].info;
    return MR_OK;
}

std::int32_t MrSession::paramName(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id, char* buf,
                                  std::int32_t cap)
{
    const MrParamCache* cache = ensureParams(track_id, dest_slot);
    if (cache == nullptr)
    {
        return -1;
    }
    const auto it = cache->by_id.find(param_id);
    if (it == cache->by_id.end())
    {
        setError("unknown param id");
        return -1;
    }
    const std::string& name = cache->records[it->second].name;
    return copy_out(name.data(), name.size(), buf, cap);
}

std::int32_t MrSession::paramModule(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id, char* buf,
                                    std::int32_t cap)
{
    const MrParamCache* cache = ensureParams(track_id, dest_slot);
    if (cache == nullptr)
    {
        return -1;
    }
    const auto it = cache->by_id.find(param_id);
    if (it == cache->by_id.end())
    {
        setError("unknown param id");
        return -1;
    }
    const std::string& module = cache->records[it->second].module;
    return copy_out(module.data(), module.size(), buf, cap);
}

double MrSession::paramValue(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id)
{
    const MrParamCache* cache = ensureParams(track_id, dest_slot);
    if (cache == nullptr)
    {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const auto it = cache->by_id.find(param_id);
    if (it == cache->by_id.end())
    {
        setError("unknown param id");
        return std::numeric_limits<double>::quiet_NaN();
    }
    return cache->records[it->second].info.current_value;
}

std::int32_t MrSession::paramValueText(std::int32_t track_id, std::int32_t dest_slot, std::uint32_t param_id,
                                       double value, char* buf, std::int32_t cap)
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_PARAM_VALUE_TEXT, 0, next_request_id_++);
    const MrParamValueTextBody body = {static_cast<std::uint32_t>(track_id), dest_slot, param_id, 0, value};
    put_pod(request, body);

    std::vector<std::uint8_t> reply;
    if (!transact(request, reply))
    {
        return -1;
    }
    ReplyView view = {};
    if (!parse_reply(reply, view))
    {
        setError("malformed value-text reply");
        return -1;
    }
    if (view.header->type == MR_MSG_ERROR)
    {
        applyError(view.body, view.body_len);
        return -1;
    }
    if (view.body_len < sizeof(MrParamValueTextReply))
    {
        setError("short value-text reply");
        return -1;
    }
    MrParamValueTextReply head = {};
    std::memcpy(&head, view.body, sizeof(head));
    if (head.status != MR_OK)
    {
        setError("host rejected value_to_text");
        return -1;
    }
    const std::size_t available = view.body_len - sizeof(MrParamValueTextReply);
    const std::size_t text_len = head.text_len < available ? head.text_len : available;
    return copy_out(reinterpret_cast<const char*>(view.body + sizeof(MrParamValueTextReply)), text_len, buf, cap);
}

void MrSession::ingestNotification(const MrNotification& note)
{
    const std::int32_t track_id = static_cast<std::int32_t>(note.track_id);
    if (note.kind == MR_NOTIFY_PARAM_RESCAN)
    {
        invalidateNode(track_id, note.dest_slot);
        return;
    }
    if (note.kind == MR_NOTIFY_PARAM_VALUE)
    {
        const auto node = param_cache_.find(node_key(track_id, note.dest_slot));
        if (node != param_cache_.end() && node->second.loaded)
        {
            const auto it = node->second.by_id.find(note.param_id);
            if (it != node->second.by_id.end())
            {
                node->second.records[it->second].info.current_value = note.value;
            }
        }
    }
}

bool MrSession::fetchNotifications()
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_POLL_NOTIFY, 0, next_request_id_++);
    const MrPollNotifyBody body = {kNotifyBatch};
    put_pod(request, body);

    std::vector<std::uint8_t> reply;
    if (!transact(request, reply))
    {
        return false;
    }
    ReplyView view = {};
    if (!parse_reply(reply, view))
    {
        setError("malformed poll-notify reply");
        return false;
    }
    if (view.header->type == MR_MSG_ERROR)
    {
        applyError(view.body, view.body_len);
        return false;
    }
    if (view.body_len < sizeof(MrPollNotifyReply))
    {
        setError("short poll-notify reply");
        return false;
    }
    MrPollNotifyReply head = {};
    std::memcpy(&head, view.body, sizeof(head));
    const std::size_t available = view.body_len - sizeof(MrPollNotifyReply);
    if (static_cast<std::size_t>(head.returned_count) * sizeof(MrNotification) > available)
    {
        setError("truncated poll-notify tail");
        return false;
    }

    notify_buf_.clear();
    notify_pos_ = 0;
    const std::uint8_t* cursor = view.body + sizeof(MrPollNotifyReply);
    for (std::uint32_t i = 0; i < head.returned_count; ++i)
    {
        MrNotification note = {};
        std::memcpy(&note, cursor, sizeof(note));
        cursor += sizeof(note);
        ingestNotification(note);
        notify_buf_.push_back(note);
    }
    return !notify_buf_.empty();
}

std::int32_t MrSession::pollNotification(MrNotification* out)
{
    if (out == nullptr)
    {
        return 0;
    }
    if (notify_pos_ >= notify_buf_.size() && !fetchNotifications())
    {
        return 0;
    }
    if (notify_pos_ >= notify_buf_.size())
    {
        return 0;
    }
    *out = notify_buf_[notify_pos_++];
    return 1;
}

MrStatus MrSession::showGui(std::int32_t track_id, std::int32_t dest_slot)
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_SHOW_GUI, 0, next_request_id_++);
    const MrGuiBody body = {static_cast<std::uint32_t>(track_id), dest_slot};
    put_pod(request, body);
    return transactStatus(request);
}

MrStatus MrSession::hideGui(std::int32_t track_id, std::int32_t dest_slot)
{
    std::vector<std::uint8_t> request;
    put_header(request, MR_MSG_HIDE_GUI, 0, next_request_id_++);
    const MrGuiBody body = {static_cast<std::uint32_t>(track_id), dest_slot};
    put_pod(request, body);
    return transactStatus(request);
}
