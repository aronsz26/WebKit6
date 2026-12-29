#include "config.h"
#include "WebSixMediaSource.h"
#include "../websix_log.h"

#if ENABLE(MEDIA_SOURCE)

#include "ContentType.h"
#include "FloatSize.h"
#include "Logging.h"
#include "MediaDescription.h"
#include "MediaPlayer.h"
#include "MediaSample.h"
#include "MediaSourcePrivateClient.h"
#include "SharedBuffer.h"
#include "SourceBufferPrivate.h"
#include "SourceBufferPrivateClient.h"
#include "AudioTrackPrivate.h"
#include "VideoTrackPrivate.h"
#include "websix_mp4.h"
#include <cstdio>
#include <wtf/MainThread.h>
#include <wtf/NativePromise.h>
#include <wtf/text/MakeString.h>

using namespace WebCore;

namespace WebSix {

namespace {

// samples waiting for the other track's config are kept up to this many bytes, past it the stream is broken:
// a page that appends video for minutes without its audio init segment has no stream to play
constexpr size_t earlyLimit = 8 * 1024 * 1024;
constexpr int64_t hlsRate = 90000;

int64_t toHlsTime(const MediaTime& time)
{
    return time.toTimeScale(hlsRate).timeValue();
}

const char* describe(websix_hls_status status)
{
    switch (status) {
    case WEBSIX_HLS_OK:
        return "ok";
    case WEBSIX_HLS_BAD_ARGUMENT:
        return "bad argument";
    case WEBSIX_HLS_BAD_CONFIG:
        return "a track config the muxer refuses";
    case WEBSIX_HLS_BAD_SAMPLE:
        return "a sample the muxer refuses";
    case WEBSIX_HLS_NO_MEMORY:
        return "no memory";
    case WEBSIX_HLS_TOO_LARGE:
        return "too much data waiting for a segment";
    case WEBSIX_HLS_ENDED:
        return "samples after the end of the stream";
    }
    return "unknown";
}

}

MseSession::MseSession() = default;

Ref<MseSession> MseSession::create()
{
    return adoptRef(*new MseSession);
}

MseSession::~MseSession()
{
    if (m_hls)
        websix_hls_release(m_hls);
}

void MseSession::setCallbacks(Function<void(unsigned)>&& epochStarted, Function<void(String&&)>&& failed)
{
    auto callbacks = adoptRef(*new Callbacks);
    callbacks->epochStarted = WTF::move(epochStarted);
    callbacks->failed = WTF::move(failed);
    Locker locker { m_lock };
    m_callbacks = WTF::move(callbacks);
}

void MseSession::wantTracks(bool video, bool audio)
{
    Locker locker { m_lock };
    m_wantVideo = m_wantVideo || video;
    m_wantAudio = m_wantAudio || audio;
}

void MseSession::setVideo(Ref<MseVideoConfig>&& config, unsigned width, unsigned height)
{
    Locker locker { m_lock };
    m_videoConfig = WTF::move(config);
    m_width = width;
    m_height = height;
}

void MseSession::setAudio(Vector<uint8_t>&& config)
{
    Locker locker { m_lock };
    m_audioConfig = WTF::move(config);
}

void MseSession::seek(int64_t time)
{
    Locker locker { m_lock };
    m_seekTime = time;
}

void MseSession::flush(bool video)
{
    Locker locker { m_lock };
    if (auto time = std::exchange(m_seekTime, std::nullopt); time && (m_broken || !websix_hls_holds(m_hls, *time))) {
        restart();
        return;
    }
    // audio that comes again is skipped by its time
    if (video)
        websix_hls_resync(m_hls);
}

void MseSession::restart()
{
    if (m_hls) {
        websix_hls_release(m_hls);
        m_hls = nullptr;
    }
    m_streamConfig = nullptr;
    m_needsEpoch = true;
    m_broken = false;
    m_ended = false;
    m_videoDone = false;
    m_audioDone = false;
    m_early.clear();
    m_earlyBytes = 0;
}

// opens the epoch when the config of every wanted track is known, earlier samples go into it in arrival order
bool MseSession::ensureEpoch(unsigned& startedEpoch)
{
    if (m_hls)
        return true;
    if ((m_wantVideo && !m_videoConfig) || (m_wantAudio && m_audioConfig.isEmpty()))
        return false;
    websix_hls* hls = nullptr;
    if (websix_hls_create(m_wantVideo, m_wantAudio, &hls) != WEBSIX_HLS_OK)
        return false;
    if ((m_wantVideo && websix_hls_set_video(hls, m_videoConfig->avcc.span().data(), m_videoConfig->avcc.size()) != WEBSIX_HLS_OK)
        || (m_wantAudio && websix_hls_set_audio(hls, m_audioConfig.span().data(), m_audioConfig.size()) != WEBSIX_HLS_OK)) {
        websix_hls_release(hls);
        return false;
    }
    m_hls = hls;
    m_streamConfig = m_videoConfig;
    m_needsEpoch = false;
    startedEpoch = ++m_epoch;
    websix_log(WEBSIX_LOG_INFO, "mse", "epoch %u started: video %d, audio %d, %u samples came before the config", startedEpoch, m_wantVideo ? 1 : 0, m_wantAudio ? 1 : 0, static_cast<unsigned>(m_early.size()));
    return true;
}

void MseSession::report(websix_hls_status status, const char* what, bool& fail)
{
    if (status == WEBSIX_HLS_OK)
        return;
    m_broken = true;
    fail = true;
    websix_log(WEBSIX_LOG_ERROR, "mse", "%s: %s, the epoch is broken until the next seek", what, describe(status));
}

void MseSession::putVideo(int64_t dts, int64_t pts, bool sync, RefPtr<MseVideoConfig>&& config, const uint8_t* data, size_t size, bool& fail)
{
    if (config && config != m_streamConfig) {
        report(websix_hls_set_video(m_hls, config->avcc.span().data(), config->avcc.size()), "video config", fail);
        m_streamConfig = WTF::move(config);
    }
    if (!m_broken)
        report(websix_hls_add_video(m_hls, dts, pts, sync, data, size), "video sample", fail);
}

// what waited for the config of the other track
void MseSession::putEarly(bool& fail)
{
    auto early = std::exchange(m_early, { });
    m_earlyBytes = 0;
    for (auto& item : early) {
        if (m_broken)
            return;
        if (item.video)
            putVideo(item.dts, item.pts, item.sync, WTF::move(item.config), item.data.span().data(), item.data.size(), fail);
        else
            report(websix_hls_add_audio(m_hls, item.pts, item.data.span().data(), item.data.size()), "epoch start", fail);
    }
}

void MseSession::addVideo(int64_t dts, int64_t pts, bool sync, RefPtr<MseVideoConfig>&& config, const uint8_t* data, size_t size)
{
    unsigned started = 0;
    bool fail = false;
    {
        Locker locker { m_lock };
        m_videoDone = false;
        if (m_broken || m_ended)
            return;
        if (!ensureEpoch(started)) {
            if (m_earlyBytes + size > earlyLimit) {
                m_broken = true;
                fail = true;
            } else {
                m_early.append(Early { true, dts, pts, sync, WTF::move(config), Vector<uint8_t>(std::span<const uint8_t> { data, size }) });
                m_earlyBytes += size;
                return;
            }
        } else {
            if (started)
                putEarly(fail);
            if (!m_broken)
                putVideo(dts, pts, sync, WTF::move(config), data, size, fail);
        }
    }
    notify(started, fail);
}

void MseSession::addAudio(int64_t pts, const uint8_t* data, size_t size)
{
    unsigned started = 0;
    bool fail = false;
    {
        Locker locker { m_lock };
        m_audioDone = false;
        if (m_broken || m_ended)
            return;
        if (!ensureEpoch(started)) {
            if (m_earlyBytes + size > earlyLimit) {
                m_broken = true;
                fail = true;
            } else {
                m_early.append(Early { false, pts, pts, true, nullptr, Vector<uint8_t>(std::span<const uint8_t> { data, size }) });
                m_earlyBytes += size;
                return;
            }
        } else {
            if (started)
                putEarly(fail);
            if (!m_broken)
                report(websix_hls_add_audio(m_hls, pts, data, size), "audio sample", fail);
        }
    }
    notify(started, fail);
}

void MseSession::end()
{
    bool fail = false;
    {
        Locker locker { m_lock };
        // without a stream the samples are still to come, trackDone ends it then
        if (m_ended || m_broken || !m_hls)
            return;
        m_ended = true;
        report(websix_hls_end(m_hls), "end of stream", fail);
    }
    notify(0, fail);
}

void MseSession::trackDone(bool video)
{
    {
        Locker locker { m_lock };
        (video ? m_videoDone : m_audioDone) = true;
        if ((m_wantVideo && !m_videoDone) || (m_wantAudio && !m_audioDone))
            return;
    }
    end();
}

// the callbacks run outside the lock, they may call back into the session
void MseSession::notify(unsigned started, bool failed)
{
    if (!started && !failed)
        return;
    RefPtr<Callbacks> callbacks;
    {
        Locker locker { m_lock };
        callbacks = m_callbacks;
    }
    if (!callbacks)
        return;
    if (started && callbacks->epochStarted)
        callbacks->epochStarted(started);
    if (failed && callbacks->failed)
        callbacks->failed("The stream of the media source broke"_s);
}

websix_hls* MseSession::retainStream(unsigned* epoch)
{
    Locker locker { m_lock };
    if (epoch)
        *epoch = m_epoch;
    if (!m_hls)
        return nullptr;
    websix_hls_retain(m_hls);
    return m_hls;
}

unsigned MseSession::epoch() const
{
    Locker locker { m_lock };
    // a stream that is gone is not the current one any more
    return m_hls ? m_epoch : m_epoch + 1;
}

bool MseSession::hasVideo() const
{
    Locker locker { m_lock };
    return m_wantVideo;
}

bool MseSession::hasAudio() const
{
    Locker locker { m_lock };
    return m_wantAudio;
}

unsigned MseSession::width() const
{
    Locker locker { m_lock };
    return m_width;
}

unsigned MseSession::height() const
{
    Locker locker { m_lock };
    return m_height;
}

namespace {

class WebSixMediaSample final : public MediaSample {
public:
    static Ref<WebSixMediaSample> create(TrackID track, MediaTime pts, MediaTime dts, MediaTime duration, bool sync, FloatSize size, RefPtr<MseVideoConfig>&& config, Vector<uint8_t>&& data)
    {
        return adoptRef(*new WebSixMediaSample(track, pts, dts, duration, sync, size, WTF::move(config), WTF::move(data)));
    }

    std::span<const uint8_t> bytes() const { return m_data.span(); }
    RefPtr<MseVideoConfig> config() const { return m_config; }

private:
    WebSixMediaSample(TrackID track, MediaTime pts, MediaTime dts, MediaTime duration, bool sync, FloatSize size, RefPtr<MseVideoConfig>&& config, Vector<uint8_t>&& data)
        : m_track(track)
        , m_pts(pts)
        , m_dts(dts)
        , m_duration(duration)
        , m_sync(sync)
        , m_size(size)
        , m_config(WTF::move(config))
        , m_data(WTF::move(data))
    {
    }

    MediaTime presentationTime() const final { return m_pts; }
    MediaTime decodeTime() const final { return m_dts; }
    MediaTime duration() const final { return m_duration; }
    TrackID trackID() const final { return m_track; }
    size_t sizeInBytes() const final { return m_data.size(); }
    FloatSize presentationSize() const final { return m_size; }
    void offsetTimestampsBy(const MediaTime& offset) final
    {
        m_pts += offset;
        m_dts += offset;
    }
    void setTimestamps(const MediaTime& presentation, const MediaTime& decode) final
    {
        m_pts = presentation;
        m_dts = decode;
    }
    SampleFlags flags() const final
    {
        unsigned flags = None;
        if (m_sync)
            flags |= IsSync;
        if (m_nonDisplaying)
            flags |= IsNonDisplaying;
        return SampleFlags(flags);
    }
    // nothing of the platform sample is read: the engine takes the bytes and WebCore never hands samples to a
    // system decoder
    PlatformSample platformSample() const final { return PlatformSample { static_cast<const MockSampleBox*>(nullptr) }; }
    Type type() const final { return Type::WebSix; }

    Ref<MediaSample> createNonDisplayingCopy() const final
    {
        auto copy = create(m_track, m_pts, m_dts, m_duration, m_sync, m_size, RefPtr { m_config }, Vector<uint8_t>(m_data));
        copy->m_nonDisplaying = true;
        return copy;
    }

    Ref<MediaSample> createCopyWithAdjustedStartTime(const MediaTime& offset) const final
    {
        MediaTime clamped = std::max(MediaTime::zeroTime(), std::min(offset, m_duration));
        return create(m_track, m_pts + clamped, m_dts + clamped, m_duration - clamped, m_sync, m_size, RefPtr { m_config }, Vector<uint8_t>(m_data));
    }

    TrackID m_track;
    MediaTime m_pts, m_dts, m_duration;
    bool m_sync;
    bool m_nonDisplaying { false };
    FloatSize m_size;
    RefPtr<MseVideoConfig> m_config;
    Vector<uint8_t> m_data;
};

class WebSixMediaDescription final : public MediaDescription {
public:
    static Ref<WebSixMediaDescription> create(String&& codec, bool video) { return adoptRef(*new WebSixMediaDescription(WTF::move(codec), video)); }

    bool isVideo() const final { return m_video; }
    bool isAudio() const final { return !m_video; }
    bool isText() const final { return false; }

private:
    WebSixMediaDescription(String&& codec, bool video)
        : MediaDescription(WTF::move(codec))
        , m_video(video)
    {
    }
    const bool m_video;
};

class WebSixVideoTrack final : public VideoTrackPrivate {
public:
    static Ref<WebSixVideoTrack> create(TrackID id) { return adoptRef(*new WebSixVideoTrack(id)); }
    TrackID id() const final { return m_id; }

private:
    explicit WebSixVideoTrack(TrackID id) : m_id(id) { }
    TrackID m_id;
};

class WebSixAudioTrack final : public AudioTrackPrivate {
public:
    static Ref<WebSixAudioTrack> create(TrackID id) { return adoptRef(*new WebSixAudioTrack(id)); }
    TrackID id() const final { return m_id; }

private:
    explicit WebSixAudioTrack(TrackID id) : m_id(id) { }
    TrackID m_id;
};

// what a page may append: fragmented mp4 with H.264 and AAC, the only streams the oldest phones' system
// player plays after they become MPEG-TS
bool supported(const ContentType& type, bool& video, bool& audio)
{
    String container = type.containerType().convertToASCIILowercase();
    if (container != "video/mp4"_s && container != "audio/mp4"_s)
        return false;
    video = false;
    audio = false;
    auto codecs = type.codecs();
    if (codecs.isEmpty())
        return false;
    for (auto& codec : codecs) {
        String lower = codec.convertToASCIILowercase();
        if (lower.startsWith("avc1"_s) || lower.startsWith("avc3"_s))
            video = true;
        else if (lower == "mp4a.40.2"_s || lower == "mp4a.40.02"_s || lower == "mp4a.67"_s)
            audio = true; // no HE-AAC, the muxer cannot carry it
        else
            return false;
    }
    return video || audio;
}

class WebSixMediaSourcePrivate;

class WebSixSourceBufferPrivate final : public SourceBufferPrivate {
public:
    static Ref<WebSixSourceBufferPrivate> create(WebSixMediaSourcePrivate&, Ref<MseSession>&&);
    ~WebSixSourceBufferPrivate();

    constexpr MediaPlatformType platformType() const final { return MediaPlatformType::WebSix; }

private:
    WebSixSourceBufferPrivate(WebSixMediaSourcePrivate&, Ref<MseSession>&&);

    Ref<MediaPromise> appendInternal(Ref<SharedBuffer>&&) final;
    void resetParserStateInternal() final;
    bool canSwitchToType(const ContentType&) final;
    void flush(TrackID track) final { m_session->flush(track == m_videoTrack); }
    void allSamplesInTrackEnqueued(TrackID track) final { m_session->trackDone(track == m_videoTrack); }
    void enqueueSample(Ref<MediaSample>&&, TrackID) final;
    // the stream takes every sample at once, they wait in memory in the segments and the player trims what
    // lies behind the position
    bool isReadyForMoreSamples(TrackID) final { return true; }

    static int initialized(void* context, const websix_mp4_track* tracks, unsigned count);
    static int sampled(void* context, const websix_mp4_track* track, const websix_mp4_sample* sample);

#if !RELEASE_LOG_DISABLED
    const Logger& logger() const final { return m_logger.get(); }
    ASCIILiteral logClassName() const override { return "WebSixSourceBufferPrivate"_s; }
    uint64_t logIdentifier() const final { return m_logIdentifier; }
    WTFLogChannel& logChannel() const final { return LogMediaSource; }
    const Logger& sourceBufferLogger() const final { return m_logger.get(); }
    uint64_t sourceBufferLogIdentifier() final { return logIdentifier(); }
    const Ref<const Logger> m_logger;
    const uint64_t m_logIdentifier;
#endif

    Ref<MseSession> m_session;
    websix_mp4* m_parser { nullptr };
    std::optional<TrackID> m_videoTrack;
    RefPtr<MseVideoConfig> m_videoConfig;
};

class WebSixMediaSourcePrivate final : public MediaSourcePrivate
#if !RELEASE_LOG_DISABLED
    , private LoggerHelper
#endif
{
public:
    static Ref<WebSixMediaSourcePrivate> create(MsePlayer& player, MediaSourcePrivateClient& client, Ref<MseSession>&& session)
    {
        Ref source = adoptRef(*new WebSixMediaSourcePrivate(player, client, WTF::move(session)));
        client.setPrivateAndOpen(source.copyRef());
        return source;
    }

    constexpr MediaPlatformType platformType() const final { return MediaPlatformType::WebSix; }
    RefPtr<MediaPlayerPrivateInterface> player() const final { return m_player.get(); }
    void setPlayer(MediaPlayerPrivateInterface* player) final { m_player = static_cast<MsePlayer*>(player); }

#if !RELEASE_LOG_DISABLED
    const Logger& logger() const final { return m_logger.get(); }
    ASCIILiteral logClassName() const override { return "WebSixMediaSourcePrivate"_s; }
    uint64_t logIdentifier() const final { return m_logIdentifier; }
    WTFLogChannel& logChannel() const final { return LogMediaSource; }
    uint64_t nextSourceBufferLogIdentifier() { return childLogIdentifier(m_logIdentifier, ++m_nextSourceBufferID); }
#endif

private:
    WebSixMediaSourcePrivate(MsePlayer& player, MediaSourcePrivateClient& client, Ref<MseSession>&& session)
        : MediaSourcePrivate(client)
        , m_player(&player)
        , m_session(WTF::move(session))
#if !RELEASE_LOG_DISABLED
        , m_logger(Logger::create(this))
        , m_logIdentifier(LoggerHelper::uniqueLogIdentifier())
#endif
    {
    }

    AddStatus addSourceBuffer(const ContentType& type, const MediaSourceConfiguration&, RefPtr<SourceBufferPrivate>& out) final
    {
        bool video = false, audio = false;
        if (!supported(type, video, audio))
            return AddStatus::NotSupported;
        // one video buffer and one audio buffer is the usual case and an epoch stream needs both known before
        // it starts
        websix_log(WEBSIX_LOG_INFO, "mse", "source buffer added: %s (video %d, audio %d)", type.raw().utf8().data(), video ? 1 : 0, audio ? 1 : 0);
        m_session->wantTracks(video, audio);
        {
            Locker locker { m_lock };
            m_sourceBuffers.append(WebSixSourceBufferPrivate::create(*this, m_session.copyRef()));
            out = m_sourceBuffers.last();
        }
        out->setMediaSourceDuration(duration());
        return AddStatus::Ok;
    }

    void durationChanged(const MediaTime& duration) final
    {
        MediaSourcePrivate::durationChanged(duration);
        if (RefPtr player = m_player.get())
            player->mseDurationChanged(duration);
    }

    void markEndOfStream(EndOfStreamStatus status) final
    {
        MediaSourcePrivate::markEndOfStream(status);
        // the data is all there: the last segment is cut and the playlist ends, so the system player knows where the stream stops
        if (status == EndOfStreamStatus::NoError)
            m_session->end();
    }

    void notifyActiveSourceBuffersChanged() final
    {
        if (RefPtr player = m_player.get())
            player->mseActiveSourceBuffersChanged();
    }

    friend class WebSixSourceBufferPrivate;

    WeakPtr<MsePlayer> m_player;
    Ref<MseSession> m_session;
#if !RELEASE_LOG_DISABLED
    const Ref<const Logger> m_logger;
    const uint64_t m_logIdentifier;
    uint64_t m_nextSourceBufferID { 0 };
#endif
};

Ref<WebSixSourceBufferPrivate> WebSixSourceBufferPrivate::create(WebSixMediaSourcePrivate& parent, Ref<MseSession>&& session)
{
    return adoptRef(*new WebSixSourceBufferPrivate(parent, WTF::move(session)));
}

WebSixSourceBufferPrivate::WebSixSourceBufferPrivate(WebSixMediaSourcePrivate& parent, Ref<MseSession>&& session)
    : SourceBufferPrivate(parent)
#if !RELEASE_LOG_DISABLED
    , m_logger(parent.logger())
    , m_logIdentifier(parent.nextSourceBufferLogIdentifier())
#endif
    , m_session(WTF::move(session))
{
    websix_mp4_sink sink { initialized, sampled, this };
    if (websix_mp4_create(&sink, &m_parser) != WEBSIX_MP4_OK)
        m_parser = nullptr;
}

WebSixSourceBufferPrivate::~WebSixSourceBufferPrivate()
{
    websix_mp4_destroy(m_parser);
}

bool WebSixSourceBufferPrivate::canSwitchToType(const ContentType& type)
{
    bool video, audio;
    return supported(type, video, audio);
}

void WebSixSourceBufferPrivate::resetParserStateInternal()
{
    websix_mp4_reset(m_parser);
}

int WebSixSourceBufferPrivate::initialized(void* context, const websix_mp4_track* tracks, unsigned count)
{
    auto& self = *static_cast<WebSixSourceBufferPrivate*>(context);
    InitializationSegment segment;
    // the length of the media is not in an initialization segment of a fragmented file, the page sets it
    segment.duration = MediaTime::invalidTime();
    for (unsigned i = 0; i < count; ++i) {
        const auto& track = tracks[i];
        char codec[40];
        if (!websix_mp4_track_codec_string(&track, codec, sizeof codec))
            return 1;
        if (track.kind == WEBSIX_MP4_TRACK_VIDEO) {
            InitializationSegment::VideoTrackInformation info;
            info.track = WebSixVideoTrack::create(track.id);
            info.description = WebSixMediaDescription::create(String::fromLatin1(codec), true);
            segment.videoTracks.append(WTF::move(info));
            self.m_videoTrack = track.id;
            self.m_videoConfig = adoptRef(*new MseVideoConfig(Vector<uint8_t>(std::span { track.config, track.config_size })));
            self.m_session->setVideo(Ref { *self.m_videoConfig }, track.width, track.height);
        } else if (track.kind == WEBSIX_MP4_TRACK_AUDIO) {
            InitializationSegment::AudioTrackInformation info;
            info.track = WebSixAudioTrack::create(track.id);
            info.description = WebSixMediaDescription::create(String::fromLatin1(codec), false);
            segment.audioTracks.append(WTF::move(info));
            self.m_session->setAudio(Vector<uint8_t>(std::span { track.config, track.config_size }));
        }
    }
    websix_log(WEBSIX_LOG_INFO, "mse", "init segment: %u tracks", count);
    self.didReceiveInitializationSegment(WTF::move(segment));
    return 0;
}

int WebSixSourceBufferPrivate::sampled(void* context, const websix_mp4_track* track, const websix_mp4_sample* sample)
{
    auto& self = *static_cast<WebSixSourceBufferPrivate*>(context);
    bool video = track->kind == WEBSIX_MP4_TRACK_VIDEO;
    FloatSize size = video ? FloatSize(track->width, track->height) : FloatSize();
    self.didReceiveSample(WebSixMediaSample::create(track->id, MediaTime(sample->pts, track->timescale), MediaTime(sample->dts, track->timescale),
        MediaTime(sample->duration, track->timescale), sample->sync != 0, size, video ? self.m_videoConfig : nullptr, Vector<uint8_t>(std::span { sample->data, sample->size })));
    return 0;
}

Ref<MediaPromise> WebSixSourceBufferPrivate::appendInternal(Ref<SharedBuffer>&& data)
{
    if (!m_parser)
        return MediaPromise::createAndReject(PlatformMediaError::MemoryError);
    auto bytes = data->extractData();
    auto status = websix_mp4_feed(m_parser, bytes.span().data(), bytes.size());
    if (status == WEBSIX_MP4_OK)
        return MediaPromise::createAndResolve();
    // the bytes of a box that did not parse are dropped, the next append starts at a box boundary
    websix_mp4_reset(m_parser);
    websix_log(WEBSIX_LOG_ERROR, "mse", "append refused by the parser (status %d)", static_cast<int>(status));
    return MediaPromise::createAndReject(status == WEBSIX_MP4_NO_MEMORY ? PlatformMediaError::MemoryError : PlatformMediaError::ParsingError);
}

void WebSixSourceBufferPrivate::enqueueSample(Ref<MediaSample>&& sample, TrackID)
{
    if (sample->type() != MediaSample::Type::WebSix)
        return;
    auto& own = static_cast<WebSixMediaSample&>(sample.get());
    auto bytes = own.bytes();
    int64_t pts = toHlsTime(sample->presentationTime());
    int64_t dts = toHlsTime(sample->decodeTime());
    // a sample with a size is a picture, the tracks of this engine are told apart by their size
    if (sample->presentationSize().isEmpty())
        m_session->addAudio(pts, bytes.data(), bytes.size());
    else
        m_session->addVideo(dts, pts, sample->isSync(), own.config(), bytes.data(), bytes.size());
}

}

RefPtr<WebCore::MediaSourcePrivate> createMediaSourcePrivate(MsePlayer& player, WebCore::MediaSourcePrivateClient& client, Ref<MseSession>&& session)
{
    return WebSixMediaSourcePrivate::create(player, client, WTF::move(session));
}

}

#endif
