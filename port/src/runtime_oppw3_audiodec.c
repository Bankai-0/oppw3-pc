/* libSceAudiodec for One Piece: Pirate Warriors 3: ATRAC9 (LibAtrac9, as in the NGS2 mixer) and MP3 (minimp3, CC0).
 * Each Decode call consumes one ATRAC9 superframe or one MP3 frame and reports the bytes used and written. */
#include "runtime.h"
#include "third_party/LibAtrac9/C/src/libatrac9.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#pragma GCC diagnostic pop

enum { CODEC_AT9 = 1, CODEC_MP3 = 2, SLOTS = 64 };
#define E_API ((int32_t)0x807F0000)
#define E_TYPE ((int32_t)0x807F0001)
#define E_PARAM ((int32_t)0x807F0009)
#define E_HANDLE ((int32_t)0x807F000F)
#define E_AU_SIZE ((int32_t)0x807F0011)
#define E_PCM_SIZE ((int32_t)0x807F0012)

typedef struct { uint32_t size, reserved0; uint8_t *buf; uint32_t buf_size, reserved1; } Item;
typedef struct { uint8_t *param; uint32_t *bsi; Item *au, *pcm; } Ctrl;
typedef struct { int used, codec; void *at9; Atrac9CodecInfo info; uint8_t config[4]; mp3dec_t mp3; } Decoder;
static Decoder decoders[SLOTS];

static void put_bsi(uint32_t *bsi, unsigned index, uint32_t value) {   /* never write past the size the game gave */
    if (bsi && (index + 1) * 4 <= bsi[0]) bsi[index] = value;
}
static int at9_open(Decoder *d) {
    if (d->at9) Atrac9ReleaseHandle(d->at9);
    d->at9 = Atrac9GetHandle();
    return d->at9 && Atrac9InitDecoder(d->at9, d->config) == 0 && Atrac9GetCodecInfo(d->at9, &d->info) == 0;
}
ABI int32_t oppw3_audiodec_create(void *ctrl, uint32_t codec) {
    Ctrl *c = ctrl;
    if (!c || !c->param) return E_PARAM;
    if (codec != CODEC_AT9 && codec != CODEC_MP3) { printf("Audiodec: codec %u not supported\n", codec); return E_TYPE; }
    int slot = -1;
    for (int i = 0; i < SLOTS && slot < 0; ++i) {
        int expected = 0;
        if (__atomic_compare_exchange_n(&decoders[i].used, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) slot = i;
    }
    if (slot < 0) return E_API;
    Decoder *d = &decoders[slot];
    d->codec = (int)codec;
    if (codec == CODEC_MP3) mp3dec_init(&d->mp3);
    else {
        /* param = { size, pcm word length, config data[4] }; ATRAC9 config data starts with 0xFE */
        memcpy(d->config, c->param + 8, 4);
        if (d->config[0] != 0xFE || !at9_open(d)) {
            printf("Audiodec: unexpected ATRAC9 parameters:");
            for (int i = 0; i < 16; ++i) printf(" %02x", c->param[i]);
            printf("\n");
            __atomic_store_n(&d->used, 0, __ATOMIC_RELEASE);
            return E_PARAM;
        }
        put_bsi(c->bsi, 1, (uint32_t)d->info.channels);
        put_bsi(c->bsi, 2, (uint32_t)d->info.samplingRate);
        put_bsi(c->bsi, 3, (uint32_t)d->info.superframeSize);
        put_bsi(c->bsi, 4, (uint32_t)d->info.framesInSuperframe);
    }
    static int told[3];
    if (!told[codec]) { told[codec] = 1; printf("Audiodec: %s decoder in use\n", codec == CODEC_AT9 ? "ATRAC9" : "MP3"); }
    return slot + 1;
}
static Decoder *find(int32_t handle) {
    if (handle < 1 || handle > SLOTS || !__atomic_load_n(&decoders[handle - 1].used, __ATOMIC_ACQUIRE)) return NULL;
    return &decoders[handle - 1];
}
ABI int32_t oppw3_audiodec_decode(int32_t handle, void *ctrl) {
    Ctrl *c = ctrl;
    Decoder *d = find(handle);
    if (!d) return E_HANDLE;
    if (!c || !c->au || !c->pcm || !c->au->buf || !c->pcm->buf) return E_PARAM;
    const uint8_t *in = c->au->buf;
    uint32_t available = c->au->buf_size, room = c->pcm->buf_size;
    if (d->codec == CODEC_AT9) {
        uint32_t superframe = (uint32_t)d->info.superframeSize;
        uint32_t per_frame = (uint32_t)(d->info.frameSamples * d->info.channels);
        uint32_t bytes = per_frame * (uint32_t)d->info.framesInSuperframe * 2;
        if (available < superframe) return E_AU_SIZE;
        if (room < bytes) return E_PCM_SIZE;
        int16_t *out = (int16_t *)c->pcm->buf;
        uint32_t offset = 0;
        for (int f = 0; f < d->info.framesInSuperframe; ++f) {
            int used = 0;
            if (Atrac9Decode(d->at9, in + offset, out + (uint32_t)f * per_frame, &used) != 0) { memset(out, 0, bytes); break; }
            offset += (uint32_t)used;
        }
        c->au->buf_size = superframe;
        c->pcm->buf_size = bytes;
        return 0;
    }
    mp3d_sample_t samples[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_frame_info_t info;
    mp3dec_t before = d->mp3;                                 /* a failed call resets the bit reservoir */
    int count = mp3dec_decode_frame(&d->mp3, in, (int)available, samples, &info);
    /* Nothing decoded and little data: a frame still arriving. Ask for more instead of letting it be skipped. */
    if (info.frame_bytes == 0 || (count == 0 && available < 4096)) { d->mp3 = before; return E_AU_SIZE; }
    uint32_t bytes = (uint32_t)(count * info.channels) * 2;
    if (bytes > room) return E_PCM_SIZE;
    memcpy(c->pcm->buf, samples, bytes);
    c->au->buf_size = (uint32_t)info.frame_bytes;
    c->pcm->buf_size = bytes;
    return 0;
}
ABI int32_t oppw3_audiodec_delete(int32_t handle) {
    Decoder *d = find(handle);
    if (!d) return E_HANDLE;
    if (d->at9) { Atrac9ReleaseHandle(d->at9); d->at9 = NULL; }
    __atomic_store_n(&d->used, 0, __ATOMIC_RELEASE);
    return 0;
}
ABI int32_t oppw3_audiodec_clear(int32_t handle) {
    Decoder *d = find(handle);
    if (!d) return E_HANDLE;
    if (d->codec == CODEC_MP3) mp3dec_init(&d->mp3);
    else if (!at9_open(d)) return E_API;
    return 0;
}
