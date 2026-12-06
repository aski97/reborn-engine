#include "wav_bytes.h"

#include <string.h>

void test_wav_put_u16(u8 *p, u32 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

void test_wav_put_u24(u8 *p, u32 v) {
    test_wav_put_u16(p, v);
    p[2] = (u8)(v >> 16);
}

void test_wav_put_u32(u8 *p, u32 v) {
    test_wav_put_u24(p, v);
    p[3] = (u8)(v >> 24);
}

void test_wav_put_f32(u8 *p, f32 v) {
    u32 bits;
    memcpy(&bits, &v, sizeof(bits));
    test_wav_put_u32(p, bits);
}

typedef struct wav_writer {
    u8   *out;
    usize capacity;
    usize size;
    bool  overflow;
} wav_writer;

static u8 *wav_take(wav_writer *w, usize n) {
    if (w->overflow || w->capacity - w->size < n) {
        w->overflow = true;
        return NULL;
    }
    u8 *p = w->out + w->size;
    w->size += n;
    return p;
}

static void wav_tag(wav_writer *w, const char *tag, u32 size) {
    u8 *p = wav_take(w, 8);
    if (p != NULL) {
        memcpy(p, tag, 4);
        test_wav_put_u32(p + 4, size);
    }
}

static void wav_bytes(wav_writer *w, const void *bytes, usize n) {
    u8 *p = wav_take(w, n);
    if (p != NULL && n > 0) {
        memcpy(p, bytes, n);
    }
}

static void wav_format(wav_writer *w, const test_wav_desc *desc) {
    u32 block = desc->block != 0 ? desc->block : desc->channels * desc->bits / 8;
    u8  fmt[40] = {0};
    test_wav_put_u16(fmt, desc->extensible ? 0xFFFEu : desc->format);
    test_wav_put_u16(fmt + 2, desc->channels);
    test_wav_put_u32(fmt + 4, desc->rate);
    test_wav_put_u32(fmt + 8, desc->rate * block);
    test_wav_put_u16(fmt + 12, block);
    test_wav_put_u16(fmt + 14, desc->bits);
    if (!desc->extensible) {
        wav_tag(w, "fmt ", 16);
        wav_bytes(w, fmt, 16);
        return;
    }
    static const u8 tail[14] = {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80,
                                0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};
    test_wav_put_u16(fmt + 16, 22);
    test_wav_put_u16(fmt + 18, desc->bits);
    test_wav_put_u32(fmt + 20, desc->channels == 2 ? 3u : 4u); /* front left/right, or centre */
    test_wav_put_u16(fmt + 24, desc->format);
    memcpy(fmt + 26, tail, sizeof(tail));
    if (desc->bad_guid) {
        fmt[39] ^= 0xFF;
    }
    wav_tag(w, "fmt ", 40);
    wav_bytes(w, fmt, 40);
}

static void wav_data(wav_writer *w, const test_wav_desc *desc) {
    wav_tag(w, "data", desc->data_size_field != 0 ? desc->data_size_field : desc->data_size);
    wav_bytes(w, desc->data, desc->data_size);
    if (desc->data_size & 1u) {
        wav_bytes(w, "", 1);
    }
}

usize test_wav_build(u8 *out, usize capacity, const test_wav_desc *desc) {
    wav_writer w = {.out = out, .capacity = capacity};
    wav_tag(&w, "RIFF", 0);
    wav_bytes(&w, "WAVE", 4);
    if (desc->extra_chunks) {
        wav_tag(&w, "LIST", 4);
        wav_bytes(&w, "INFO", 4);
    }
    if (desc->data_first && !desc->no_data) {
        wav_data(&w, desc);
    }
    if (!desc->no_format) {
        wav_format(&w, desc);
    }
    if (desc->extra_chunks) {
        wav_tag(&w, "junk", 3); /* odd: a padding byte follows */
        wav_bytes(&w, "abc", 4);
    }
    if (!desc->data_first && !desc->no_data) {
        wav_data(&w, desc);
    }
    if (w.overflow) {
        return 0;
    }
    test_wav_put_u32(out + 4,
                     desc->riff_size_field != 0 ? desc->riff_size_field : (u32)(w.size - 8));
    return w.size;
}
