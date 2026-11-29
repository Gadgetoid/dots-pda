#include "png.h"

#include <stdio.h>
#include <stdlib.h>

static uint32_t crc_table[256];

static void crc_init(void) {
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) {
            c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
        }
        crc_table[n] = c;
    }
}

static uint32_t crc(uint32_t value, const uint8_t *data, size_t length) {
    value ^= 0xffffffffu;
    for (size_t index = 0; index < length; index++) {
        value = crc_table[(value ^ data[index]) & 0xff] ^ (value >> 8);
    }
    return value ^ 0xffffffffu;
}

static void put32(uint8_t *out, uint32_t value) {
    out[0] = (uint8_t)(value >> 24);
    out[1] = (uint8_t)(value >> 16);
    out[2] = (uint8_t)(value >> 8);
    out[3] = (uint8_t)value;
}

static void chunk(FILE *file, const char *type, const uint8_t *data, uint32_t length) {
    uint8_t header[8];
    put32(header, length);
    header[4] = (uint8_t)type[0];
    header[5] = (uint8_t)type[1];
    header[6] = (uint8_t)type[2];
    header[7] = (uint8_t)type[3];
    fwrite(header, 1, 8, file);
    if (length) {
        fwrite(data, 1, length, file);
    }
    uint32_t value = crc(0, header + 4, 4);
    value = crc(value, data, length);
    uint8_t tail[4];
    put32(tail, value);
    fwrite(tail, 1, 4, file);
}

int png_write(const char *path, const uint16_t *pixels, int width, int height, int stride) {
    crc_init();
    size_t raw_length = (size_t)(width * 3 + 1) * height;
    uint8_t *raw = malloc(raw_length);
    for (int y = 0; y < height; y++) {
        uint8_t *row = raw + (size_t)y * (width * 3 + 1);
        row[0] = 0;
        for (int x = 0; x < width; x++) {
            uint16_t value = pixels[y * stride + x];
            int r = value >> 11, g = (value >> 5) & 63, b = value & 31;
            row[1 + x * 3] = (uint8_t)((r << 3) | (r >> 2));
            row[2 + x * 3] = (uint8_t)((g << 2) | (g >> 4));
            row[3 + x * 3] = (uint8_t)((b << 3) | (b >> 2));
        }
    }
    size_t blocks = (raw_length + 65534) / 65535;
    size_t zlib_length = 2 + blocks * 5 + raw_length + 4;
    uint8_t *zlib = malloc(zlib_length);
    size_t at = 0;
    zlib[at++] = 0x78;
    zlib[at++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t offset = 0; offset < raw_length; offset += 65535) {
        size_t length = raw_length - offset < 65535 ? raw_length - offset : 65535;
        zlib[at++] = offset + length == raw_length ? 1 : 0;
        zlib[at++] = (uint8_t)length;
        zlib[at++] = (uint8_t)(length >> 8);
        zlib[at++] = (uint8_t)~length;
        zlib[at++] = (uint8_t)(~length >> 8);
        for (size_t index = 0; index < length; index++) {
            uint8_t value = raw[offset + index];
            zlib[at++] = value;
            a = (a + value) % 65521;
            b = (b + a) % 65521;
        }
    }
    put32(zlib + at, (b << 16) | a);
    at += 4;
    FILE *file = fopen(path, "wb");
    if (!file) {
        free(raw);
        free(zlib);
        return 0;
    }
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    fwrite(signature, 1, 8, file);
    uint8_t header[13];
    put32(header, (uint32_t)width);
    put32(header + 4, (uint32_t)height);
    header[8] = 8;
    header[9] = 2;
    header[10] = 0;
    header[11] = 0;
    header[12] = 0;
    chunk(file, "IHDR", header, 13);
    chunk(file, "IDAT", zlib, (uint32_t)at);
    chunk(file, "IEND", 0, 0);
    fclose(file);
    free(raw);
    free(zlib);
    return 1;
}
