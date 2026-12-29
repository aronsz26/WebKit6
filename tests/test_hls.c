#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "websix_hls.h"
#include "websix_ts.h"

static int failures;
#define CHECK(condition) do { if (!(condition)) { fprintf(stderr, "test_hls: %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

/* an avcC with one SPS and one PPS, and an AAC-LC 44100 Hz stereo config */
static const uint8_t avcc[] = { 1, 0x64, 0, 0x1f, 0xff, 0xe1, 0, 4, 0x67, 0x64, 0, 0x1f, 1, 0, 2, 0x68, 0xeb };
static const uint8_t asc[] = { 0x12, 0x10 };
/* one NAL unit of four bytes with its length prefix */
static const uint8_t nal[] = { 0, 0, 0, 4, 0x65, 1, 2, 3 };
static const uint8_t frame[] = { 0x21, 0x10, 0x04, 0x60 };

#define SECOND 90000

static websix_hls *make(int video, int audio)
{
    websix_hls *hls = NULL;
    CHECK(websix_hls_create(video, audio, &hls) == WEBSIX_HLS_OK);
    if (video)
        CHECK(websix_hls_set_video(hls, avcc, sizeof avcc) == WEBSIX_HLS_OK);
    if (audio)
        CHECK(websix_hls_set_audio(hls, asc, sizeof asc) == WEBSIX_HLS_OK);
    return hls;
}

static char *read_all(websix_hls *hls, const char *name, uint64_t *total, websix_hls_read_status *status)
{
    static uint8_t buffer[1 << 20];
    size_t got = 0;
    const char *type = NULL;
    *status = websix_hls_read(hls, name, 0, buffer, sizeof buffer - 1, &got, total, &type);
    buffer[got] = 0;
    return (char *)buffer;
}

/* video: a key frame every second, 25 frames a second; audio: a frame every 1024 samples at 44100 Hz */
static void feed(websix_hls *hls, int video, int audio, int64_t from, int64_t to, int sync_every_frames)
{
    int64_t frame_step = SECOND / 25;
    int64_t index = 0;
    for (int64_t t = from; t < to; t += frame_step, ++index) {
        if (video)
            CHECK(websix_hls_add_video(hls, t, t + 2 * frame_step, sync_every_frames ? index % sync_every_frames == 0 : 0, nal, sizeof nal) == WEBSIX_HLS_OK);
    }
    if (audio) {
        for (int64_t t = from; t < to; t += 2090)
            CHECK(websix_hls_add_audio(hls, t, frame, sizeof frame) == WEBSIX_HLS_OK);
    }
}

static int count_packets_with_pid(const uint8_t *data, size_t size, unsigned pid)
{
    int count = 0;
    for (size_t i = 0; i + 188 <= size; i += 188) {
        if (data[i] != 0x47)
            return -1;
        if ((unsigned)(((data[i + 1] & 0x1f) << 8) | data[i + 2]) == pid)
            ++count;
    }
    return count;
}

static void segmenting(void)
{
    websix_hls *hls = make(1, 1);
    /* nothing is cut before the epoch holds a segment and the audio reaches past its end: one second of video
       with a key frame at its start */
    feed(hls, 1, 1, 10 * SECOND, 11 * SECOND, 25);
    CHECK(websix_hls_segment_count(hls) == 0);
    CHECK(websix_hls_origin(hls) == 10 * SECOND);
    /* the key frame at 11 s ends the first segment, but the audio stops at 11 s minus a frame: still waiting */
    CHECK(websix_hls_add_video(hls, 11 * SECOND, 11 * SECOND + 7200, 1, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_segment_count(hls) == 0);
    CHECK(websix_hls_add_audio(hls, 11 * SECOND + 100, frame, sizeof frame) == WEBSIX_HLS_OK);
    CHECK(websix_hls_segment_count(hls) == 1);
    CHECK(websix_hls_duration(hls) == SECOND);

    uint64_t total;
    websix_hls_read_status status;
    char *text = read_all(hls, "index.m3u8", &total, &status);
    CHECK(status == WEBSIX_HLS_READ_OK && total == strlen(text));
    CHECK(strstr(text, "#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-PLAYLIST-TYPE:EVENT\n#EXT-X-TARGETDURATION:3\n#EXT-X-MEDIA-SEQUENCE:0\n#EXTINF:1.000,\nseg0.ts\n"));
    CHECK(!strstr(text, "ENDLIST"));

    static uint8_t segment[1 << 16];
    size_t got = 0;
    const char *type = NULL;
    CHECK(websix_hls_read(hls, "seg0.ts", 0, segment, sizeof segment, &got, &total, &type) == WEBSIX_HLS_READ_OK);
    CHECK(total == got && got % 188 == 0 && !strcmp(type, "video/mp2t"));
    /* the tables, 25 video frames (one packet each, they are tiny) and the audio frames of that second */
    CHECK(count_packets_with_pid(segment, got, 0) == 1 && count_packets_with_pid(segment, got, WEBSIX_TS_PID_PMT) == 1);
    CHECK(count_packets_with_pid(segment, got, WEBSIX_TS_PID_VIDEO) == 25);
    int audio = count_packets_with_pid(segment, got, WEBSIX_TS_PID_AUDIO);
    CHECK(audio >= 42 && audio <= 44);
    /* the first packet after the tables is video: its time is the offset, 0 from the origin */
    CHECK(segment[2 * 188] == 0x47 && (((segment[2 * 188 + 1] & 0x1f) << 8) | segment[2 * 188 + 2]) == WEBSIX_TS_PID_VIDEO);

    /* a range inside a segment, and past its end */
    CHECK(websix_hls_read(hls, "seg0.ts", 188, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_OK && got == 188 && segment[0] == 0x47);
    CHECK(websix_hls_read(hls, "seg0.ts", total, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_RANGE);
    /* names that are not segments of the stream */
    CHECK(websix_hls_read(hls, "seg1.ts", 0, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);
    CHECK(websix_hls_read(hls, "seg00.ts", 0, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);
    CHECK(websix_hls_read(hls, "seg-1.ts", 0, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);
    CHECK(websix_hls_read(hls, "seg0.ts/../x", 0, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);
    CHECK(websix_hls_read(hls, "seg99999999999999999999.ts", 0, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);
    CHECK(websix_hls_read(hls, "", 0, segment, 188, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);

    /* more seconds, then the end of the stream: the samples that were waiting are cut with an estimated end, the playlist closes */
    feed(hls, 1, 1, 11 * SECOND + 3600, 14 * SECOND, 25);
    unsigned before = websix_hls_segment_count(hls);
    CHECK(before >= 2);
    CHECK(websix_hls_end(hls) == WEBSIX_HLS_OK);
    CHECK(websix_hls_ended(hls) && websix_hls_segment_count(hls) > before);
    text = read_all(hls, "index.m3u8", &total, &status);
    CHECK(strstr(text, "#EXT-X-ENDLIST\n"));
    CHECK(websix_hls_add_video(hls, 20 * SECOND, 20 * SECOND, 1, nal, sizeof nal) == WEBSIX_HLS_ENDED);
    CHECK(websix_hls_end(hls) == WEBSIX_HLS_OK);
    websix_hls_release(hls);
}

static void ordering(void)
{
    websix_hls *hls = make(1, 1);
    /* samples before the first key frame are dropped, audio before it too */
    CHECK(websix_hls_add_audio(hls, 500, frame, sizeof frame) == WEBSIX_HLS_OK);
    CHECK(websix_hls_add_video(hls, 1000, 1000, 0, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_origin(hls) == 0);
    CHECK(websix_hls_add_video(hls, 3000, 3000, 1, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_origin(hls) == 3000);
    CHECK(websix_hls_add_audio(hls, 3500, frame, sizeof frame) == WEBSIX_HLS_OK);
    /* what goes back in time is skipped, a presentation time cannot be before its decode time */
    CHECK(websix_hls_add_video(hls, 2000, 2000, 0, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_add_video(hls, 4000, 3900, 0, nal, sizeof nal) == WEBSIX_HLS_BAD_SAMPLE);
    CHECK(websix_hls_add_audio(hls, 3000, frame, sizeof frame) == WEBSIX_HLS_OK);
    /* an audio sample before the start of the epoch is ignored without an error */
    CHECK(websix_hls_add_audio(hls, 3500, frame, sizeof frame) == WEBSIX_HLS_OK);
    websix_hls_release(hls);

    /* audio first, then the key frame that cuts its early part */
    hls = make(1, 1);
    for (int i = 0; i < 4; ++i)
        CHECK(websix_hls_add_audio(hls, 1000 + i * 2090, frame, sizeof frame) == WEBSIX_HLS_OK);
    CHECK(websix_hls_add_video(hls, 5000, 5000, 1, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_origin(hls) == 5000);
    websix_hls_release(hls);
}

static void configuring(void)
{
    websix_hls *hls = NULL;
    CHECK(websix_hls_create(0, 0, &hls) == WEBSIX_HLS_BAD_ARGUMENT);
    CHECK(websix_hls_create(1, 1, NULL) == WEBSIX_HLS_BAD_ARGUMENT);
    CHECK(websix_hls_create(1, 0, &hls) == WEBSIX_HLS_OK);
    /* no segment before the config of the video, a config for a track that is not wanted, a broken config, the same config twice is fine */
    CHECK(websix_hls_add_audio(hls, 0, frame, sizeof frame) == WEBSIX_HLS_BAD_CONFIG);
    CHECK(websix_hls_set_audio(hls, asc, sizeof asc) == WEBSIX_HLS_BAD_CONFIG);
    CHECK(websix_hls_set_video(hls, avcc, 3) == WEBSIX_HLS_BAD_CONFIG);
    CHECK(websix_hls_add_video(hls, 0, 0, 1, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_add_video(hls, 3600, 3600, 1, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_segment_count(hls) == 0);
    CHECK(websix_hls_set_video(hls, avcc, sizeof avcc) == WEBSIX_HLS_OK);
    CHECK(websix_hls_set_video(hls, avcc, sizeof avcc) == WEBSIX_HLS_OK);
    CHECK(websix_hls_add_video(hls, 3601, 3601, 1, nal, sizeof nal) == WEBSIX_HLS_OK);
    /* a key frame every 3600 units is closer than the minimum segment: nothing is cut yet */
    CHECK(websix_hls_segment_count(hls) == 0);
    for (int i = 0; i < 20; ++i)
        CHECK(websix_hls_add_video(hls, 7200 + i * 3600, 7200 + i * 3600, 1, nal, sizeof nal) == WEBSIX_HLS_OK);
    CHECK(websix_hls_segment_count(hls) >= 1);
    /* a NAL unit that does not add up is refused by the muxer when the segment is cut */
    static const uint8_t broken[] = { 0, 0, 0, 9, 0x65 };
    CHECK(websix_hls_add_video(hls, 900000, 900000, 1, broken, sizeof broken) == WEBSIX_HLS_OK);
    CHECK(websix_hls_add_video(hls, 900000 + 5 * SECOND, 900000 + 5 * SECOND, 1, nal, sizeof nal) == WEBSIX_HLS_BAD_SAMPLE);
    CHECK(websix_hls_add_video(NULL, 0, 0, 1, nal, sizeof nal) == WEBSIX_HLS_BAD_ARGUMENT);
    CHECK(websix_hls_add_audio(hls, 0, frame, 0) == WEBSIX_HLS_BAD_ARGUMENT);
    websix_hls_release(hls);
}

static void audio_only(void)
{
    websix_hls *hls = make(0, 1);
    /* four seconds of audio: segments of two seconds are cut as the audio reaches past them */
    for (int64_t t = 0; t < 5 * SECOND; t += 2090)
        CHECK(websix_hls_add_audio(hls, t, frame, sizeof frame) == WEBSIX_HLS_OK);
    CHECK(websix_hls_segment_count(hls) == 2);
    /* the cuts fall on audio frames: the first frame past 2 s is number 87 (181830), past 4 s from there number 174 (363660) */
    CHECK(websix_hls_origin(hls) == 0 && websix_hls_duration(hls) == 174 * 2090);
    CHECK(websix_hls_end(hls) == WEBSIX_HLS_OK);
    CHECK(websix_hls_segment_count(hls) == 3);
    uint64_t total;
    websix_hls_read_status status;
    char *text = read_all(hls, "index.m3u8", &total, &status);
    CHECK(strstr(text, "#EXTINF:2.020,\nseg0.ts\n#EXTINF:2.020,\nseg1.ts\n#EXTINF:"));
    websix_hls_release(hls);
}

static void trimming(void)
{
    websix_hls *hls = make(1, 0);
    feed(hls, 1, 0, 0, 6 * SECOND, 25);
    CHECK(websix_hls_end(hls) == WEBSIX_HLS_OK);
    unsigned count = websix_hls_segment_count(hls);
    CHECK(count == 6);
    size_t before = websix_hls_memory(hls);
    CHECK(before > 0);
    websix_hls_trim(hls, 3 * SECOND);
    CHECK(websix_hls_memory(hls) < before);
    static uint8_t buffer[1 << 16];
    size_t got;
    uint64_t total;
    const char *type;
    /* the segments before 3 s are gone, the playlist still names them */
    CHECK(websix_hls_read(hls, "seg0.ts", 0, buffer, sizeof buffer, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);
    CHECK(websix_hls_read(hls, "seg2.ts", 0, buffer, sizeof buffer, &got, &total, &type) == WEBSIX_HLS_READ_NOT_FOUND);
    CHECK(websix_hls_read(hls, "seg3.ts", 0, buffer, sizeof buffer, &got, &total, &type) == WEBSIX_HLS_READ_OK);
    websix_hls_read_status status;
    char *text = read_all(hls, "index.m3u8", &total, &status);
    CHECK(strstr(text, "seg0.ts") && strstr(text, "seg5.ts"));
    /* the last segment is kept whatever the time */
    websix_hls_trim(hls, 1000 * SECOND);
    CHECK(websix_hls_read(hls, "seg5.ts", 0, buffer, sizeof buffer, &got, &total, &type) == WEBSIX_HLS_READ_OK);
    websix_hls_release(hls);
}

static void references(void)
{
    websix_hls *hls = make(1, 0);
    websix_hls_retain(hls);
    websix_hls_release(hls);
    CHECK(websix_hls_segment_count(hls) == 0);
    websix_hls_release(hls);
    websix_hls_release(NULL);
    websix_hls_retain(NULL);
}

/* one gop of 25 frames from t, the pictures carry the mark */
static void gop(websix_hls *hls, int64_t t, int from, int to, uint8_t mark)
{
    uint8_t picture[] = { 0, 0, 0, 4, 0x65, mark, 2, 3 };
    for (int i = from; i < to; ++i)
        CHECK(websix_hls_add_video(hls, t + i * 3600, t + i * 3600, i == 0, picture, sizeof picture) == WEBSIX_HLS_OK);
}

static int count_mark(websix_hls *hls, const char *name, uint8_t mark)
{
    uint64_t total;
    websix_hls_read_status status;
    const uint8_t *data = (const uint8_t *)read_all(hls, name, &total, &status);
    const uint8_t picture[] = { 0, 0, 0, 1, 0x65, mark, 2, 3 };
    int count = 0;
    for (size_t i = 0; status == WEBSIX_HLS_READ_OK && i + sizeof picture <= total; ++i)
        count += !memcmp(data + i, picture, sizeof picture);
    return count;
}

/* a track that is filled again does not lose the stream */
static void resending(void)
{
    websix_hls *hls = make(1, 0);
    gop(hls, 0, 0, 25, 1);
    gop(hls, SECOND, 0, 25, 1);
    gop(hls, 2 * SECOND, 0, 10, 1);
    CHECK(websix_hls_segment_count(hls) == 2);
    /* the same samples again, then the rest of the gop */
    websix_hls_resync(hls);
    gop(hls, SECOND, 0, 25, 1);
    gop(hls, 2 * SECOND, 0, 25, 1);
    gop(hls, 3 * SECOND, 0, 1, 1);
    CHECK(websix_hls_segment_count(hls) == 3);
    CHECK(count_mark(hls, "seg1.ts", 1) == 25);
    CHECK(count_mark(hls, "seg2.ts", 1) == 25);
    CHECK(websix_hls_holds(hls, SECOND) && websix_hls_holds(hls, 3 * SECOND - 1) && !websix_hls_holds(hls, 3 * SECOND) && !websix_hls_holds(hls, -1));

    /* other pictures: the cut segment stays, the open part is replaced and gets its own parameters */
    static const uint8_t other[] = { 1, 0x4d, 0, 0x1e, 0xff, 0xe1, 0, 4, 0x67, 0x4d, 0, 0x1e, 1, 0, 2, 0x68, 0xea };
    gop(hls, 3 * SECOND, 1, 25, 1);
    CHECK(websix_hls_set_video(hls, other, sizeof other) == WEBSIX_HLS_OK);
    websix_hls_resync(hls);
    gop(hls, 2 * SECOND, 0, 25, 9);
    gop(hls, 3 * SECOND, 0, 25, 9);
    gop(hls, 4 * SECOND, 0, 25, 9);
    CHECK(websix_hls_end(hls) == WEBSIX_HLS_OK);
    CHECK(websix_hls_segment_count(hls) == 5);
    CHECK(count_mark(hls, "seg2.ts", 1) == 25 && count_mark(hls, "seg2.ts", 9) == 0);
    CHECK(count_mark(hls, "seg3.ts", 1) == 0 && count_mark(hls, "seg3.ts", 9) == 25);
    CHECK(count_mark(hls, "seg4.ts", 9) == 25);
    uint64_t total;
    websix_hls_read_status status;
    char *text = read_all(hls, "index.m3u8", &total, &status);
    char *tag = strstr(text, "#EXT-X-DISCONTINUITY\n#EXTINF:1.000,\nseg3.ts\n");
    CHECK(tag && !strstr(tag + 1, "#EXT-X-DISCONTINUITY"));
    CHECK(strstr(text, "#EXT-X-DISCONTINUITY") == tag);
    websix_hls_release(hls);

    /* an overlap inside a cut segment without a word before: on at the next key frame, no error */
    hls = make(1, 0);
    gop(hls, 0, 0, 25, 1);
    gop(hls, SECOND, 0, 25, 1);
    gop(hls, SECOND / 2, 0, 25, 7);
    gop(hls, 2 * SECOND, 0, 25, 7);
    CHECK(websix_hls_end(hls) == WEBSIX_HLS_OK);
    CHECK(count_mark(hls, "seg1.ts", 1) == 25 && count_mark(hls, "seg1.ts", 7) == 0 && count_mark(hls, "seg2.ts", 7) == 25);
    websix_hls_release(hls);
}

int main(void)
{
    resending();
    segmenting();
    ordering();
    configuring();
    audio_only();
    trimming();
    references();
    if (failures) {
        fprintf(stderr, "test_hls: %d failures\n", failures);
        return 1;
    }
    puts("test_hls: ok");
    return 0;
}
