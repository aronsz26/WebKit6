#ifndef WEBSIX_HLS_H
#define WEBSIX_HLS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a MediaSource as an HLS stream for the ios 5 and 6 system player, which plays nothing a page appends:
   samples of one playback epoch are cut into MPEG-TS segments at key frames and served from memory as an
   EVENT playlist that only grows. a seek that leaves what is held starts a new epoch and object. a segment is
   cut when the next key frame is known and the audio reaches past it, so each holds both tracks. reference
   counted, every call safe from any thread, times in 90 kHz units of page media time */

typedef struct websix_hls websix_hls;

typedef enum {
    WEBSIX_HLS_OK = 0,
    WEBSIX_HLS_BAD_ARGUMENT,
    /* an avcC box or an AudioSpecificConfig that the muxer refuses, or a track that was not asked for */
    WEBSIX_HLS_BAD_CONFIG,
    /* a presentation time before its decode time, or bytes that are no NAL units */
    WEBSIX_HLS_BAD_SAMPLE,
    WEBSIX_HLS_NO_MEMORY,
    /* the samples waiting for a segment, or the segments, past the limits */
    WEBSIX_HLS_TOO_LARGE,
    /* after websix_hls_end */
    WEBSIX_HLS_ENDED
} websix_hls_status;

#define WEBSIX_HLS_MAX_PENDING_BYTES (24u * 1024u * 1024u)
#define WEBSIX_HLS_MAX_SEGMENTS 8192u
/* a segment is not cut before it holds this much, so a stream of key frames at every frame does not make a file of each */
#define WEBSIX_HLS_MIN_SEGMENT 45000
/* a gop that never ends is cut at the next key frame after the limit, an error when there is none for twice
   as long */
#define WEBSIX_HLS_MAX_SEGMENT (60 * 90000)
#define WEBSIX_HLS_OFFSET 900000

/* want_video and want_audio say which tracks the epoch has: no segment is cut before the config of each of them was given */
websix_hls_status websix_hls_create(int want_video, int want_audio, websix_hls **out);
void websix_hls_retain(websix_hls *hls);
void websix_hls_release(websix_hls *hls);

/* may be called again when the page switches the quality, the samples after it use the new parameters */
websix_hls_status websix_hls_set_video(websix_hls *hls, const uint8_t *avcc, size_t size);
websix_hls_status websix_hls_set_audio(websix_hls *hls, const uint8_t *asc, size_t size);
websix_hls_status websix_hls_add_video(websix_hls *hls, int64_t dts, int64_t pts, int sync, const uint8_t *data, size_t size);
websix_hls_status websix_hls_add_audio(websix_hls *hls, int64_t pts, const uint8_t *data, size_t size);
/* the video comes again from an earlier key frame (WebCore refills a track after an overlap or a removal): what is
   held is skipped, other pictures replace the part that no segment has yet. audio does this by itself */
void websix_hls_resync(websix_hls *hls);
/* whether a segment still in memory has this media time */
int websix_hls_holds(websix_hls *hls, int64_t time);
/* no more samples: what is left is cut into a last segment and the playlist gets its end */
websix_hls_status websix_hls_end(websix_hls *hls);

/* the media time of the start of the playlist, 0 until the first key frame came */
int64_t websix_hls_origin(websix_hls *hls);
/* the length of the segments that are cut, in 90 kHz units */
int64_t websix_hls_duration(websix_hls *hls);
unsigned websix_hls_segment_count(websix_hls *hls);
int websix_hls_ended(websix_hls *hls);
/* frees segment bytes that end before the time (from the playlist start), the playlist still names them and a
   request for one is a 404. the player calls it as the position moves so a long video does not stay in memory */
void websix_hls_trim(websix_hls *hls, int64_t before);
/* the bytes that the segments and the samples waiting hold */
size_t websix_hls_memory(websix_hls *hls);

typedef enum {
    WEBSIX_HLS_READ_OK = 0,
    WEBSIX_HLS_READ_NOT_FOUND,
    /* an offset past the end */
    WEBSIX_HLS_READ_RANGE
} websix_hls_read_status;

#define WEBSIX_HLS_NAME_PLAYLIST "index.m3u8"
/* reads a file of the stream, "index.m3u8" or "seg<N>.ts", from offset at most capacity bytes into out.
   *total is the length of the whole file, content_type is a static string */
websix_hls_read_status websix_hls_read(websix_hls *hls, const char *name, uint64_t offset, uint8_t *out, size_t capacity, size_t *got, uint64_t *total,
                                       const char **content_type);

/* one fragmented mp4 media segment as an mpeg-ts segment, h264 and aac only, the caller frees *out */
typedef enum {
    WEBSIX_FMP4_OK = 0,
    WEBSIX_FMP4_BAD_ARGUMENT,
    WEBSIX_FMP4_MALFORMED,
    WEBSIX_FMP4_UNSUPPORTED,
    WEBSIX_FMP4_TOO_LARGE,
    WEBSIX_FMP4_NO_MEMORY
} websix_fmp4_status;
#define WEBSIX_FMP4_MAX_INPUT (24u * 1024u * 1024u)
websix_fmp4_status websix_fmp4_to_ts(const uint8_t *init, size_t init_size, const uint8_t *segment, size_t segment_size, uint8_t **out, size_t *out_size);

#ifdef __cplusplus
}
#endif
#endif
