#include "speedhq-rows.h"

#include <array>

// VLC tables shared with the pinned FFmpeg SpeedHQ decoder.
extern "C" {
extern const uint16_t ff_speedhq_vlc_table[123][2];
extern const uint8_t ff_speedhq_run[121];
extern const uint16_t ff_mpeg12_vlc_dc_lum_code[12], ff_mpeg12_vlc_dc_chroma_code[12];
extern const uint8_t ff_mpeg12_vlc_dc_lum_bits[12], ff_mpeg12_vlc_dc_chroma_bits[12];
}

namespace {
uint32_t read24(const uint8_t *p) {
    return p[0] | (p[1] << 8) | (p[2] << 16);
}

void write24(uint8_t *p, size_t value) {
    p[0] = value;
    p[1] = value >> 8;
    p[2] = value >> 16;
}

struct Bits {
    const uint8_t *data;
    size_t size, position = 0;
    bool valid = true;

    unsigned peek(unsigned count) const {
        size_t byte = position / 8;
        unsigned value = 0;
        for (unsigned i = 0; i < 4 && byte + i < size; ++i)
            value |= unsigned(data[byte + i]) << (8 * i);
        return (value >> (position % 8)) & ((1U << count) - 1);
    }

    unsigned read(unsigned count) {
        if (count > size * 8 - position) {
            valid = false;
            return 0;
        }
        unsigned value = peek(count);
        position += count;
        return value;
    }
};

struct Slice {
    std::vector<uint8_t> bytes{0, 0, 0};
    unsigned pending = 0, count = 0;

    void put(unsigned value, unsigned bits) {
        pending |= value << count;
        count += bits;
        while (count >= 8) {
            bytes.push_back(pending);
            pending >>= 8;
            count -= 8;
        }
    }

    void finish() {
        if (count) bytes.push_back(pending);
        write24(bytes.data(), bytes.size());
    }
};

struct Vlc {
    uint8_t length = 0;
    uint8_t index = 0;
};

unsigned reverse(unsigned code, unsigned length) {
    unsigned result = 0;
    for (unsigned i = 0; i < length; ++i)
        result = (result << 1) | ((code >> i) & 1);
    return result;
}

template <size_t Size>
void addVlc(std::array<Vlc, Size> &table, unsigned code, unsigned length, unsigned index) {
    for (unsigned i = code; i < Size; i += 1U << length)
        table[i] = {static_cast<uint8_t>(length), static_cast<uint8_t>(index)};
}

struct Tables {
    std::array<Vlc, 1024> dc[2]{};
    std::array<Vlc, 65536> ac{};

    Tables() {
        for (unsigned i = 0; i < 12; ++i) {
            unsigned luma = ff_mpeg12_vlc_dc_lum_bits[i];
            unsigned chroma = ff_mpeg12_vlc_dc_chroma_bits[i];
            addVlc(dc[0], reverse(ff_mpeg12_vlc_dc_lum_code[i], luma), luma, i);
            addVlc(dc[1], reverse(ff_mpeg12_vlc_dc_chroma_code[i], chroma), chroma, i);
        }
        for (unsigned i = 0; i < 123; ++i)
            addVlc(ac, ff_speedhq_vlc_table[i][0], ff_speedhq_vlc_table[i][1], i);
    }
};

bool copyBits(Bits &input, Slice &out, unsigned count) {
    unsigned value = input.read(count);
    if (!input.valid) return false;
    out.put(value, count);
    return true;
}

bool copyBlock(Bits &input, Slice &out, const Tables &tables, bool chroma,
               bool dcOnly, bool skipped) {
    if (skipped || (dcOnly && !input.read(1))) {
        // Zero DC difference and end-of-block. The decoder keeps the DC predictor.
        out.put(chroma ? 0 : 1, chroma ? 2 : 3);
    } else {
        const auto dc = tables.dc[chroma][input.peek(10)];
        if (!dc.length || !copyBits(input, out, dc.length + dc.index)) return false;
    }
    if (dcOnly || skipped) {
        out.put(6, 4);
        return input.valid;
    }
    unsigned position = 0;
    for (;;) {
        auto ac = tables.ac[input.peek(16)];
        if (!ac.length || !copyBits(input, out, ac.length)) return false;
        if (ac.index == 122) return true;
        if (ac.index == 121) {
            position += input.peek(6) + 1;
            if (!copyBits(input, out, 18)) return false;
        } else {
            position += ff_speedhq_run[ac.index] + 1;
            if (!copyBits(input, out, 1)) return false;
        }
        if (position > 63) return false;
    }
}

bool unpackRow(Bits &input, Slice &slice, const Tables &tables, unsigned blocks) {
    while (blocks) {
        unsigned skipped = 0;
        // A five-zero prefix adds 31 to the skip count. The final group is
        // an Exp-Golomb code with its suffix stored least-significant bit first.
        for (;;) {
            unsigned zeros = 0;
            while (zeros < 5 && !input.read(1)) ++zeros;
            skipped += zeros == 5 ? 31 : (1U << zeros) - 1 + input.read(zeros);
            if (!input.valid || skipped > blocks) return false;
            if (zeros < 5) break;
        }
        for (unsigned i = 0; i < skipped; ++i)
            for (unsigned block = 0; block < 8; ++block)
                if (!copyBlock(input, slice, tables, block >= 4, true, true)) return false;
        blocks -= skipped;
        if (!blocks) break;
        bool classic = input.read(1);
        for (unsigned block = 0; block < 8; ++block) {
            bool dcOnly = !classic && input.read(1);
            if (!copyBlock(input, slice, tables, block >= 4, dcOnly, false)) return false;
        }
        --blocks;
    }
    return input.valid && input.size * 8 - input.position < 8;
}
}

bool unpackSpeedHqRows(const uint8_t *input, size_t size, int width, int height,
                       std::vector<uint8_t> &output) {
    if (size < 8 || input[0] < 128 || input[0] >= 200
            || width <= 0 || width % 16 || height <= 0
            || (input[1] | (input[2] << 8)) != width || (input[3] | (input[4] << 8)) != height
            || read24(input + 5) != 32)
        return false;

    static const Tables tables;
    std::array<Slice, 4> slices;
    size_t offset = 8;
    for (int row = 0; row < (height + 15) / 16; ++row) {
        if (size - offset < 3) return false;
        size_t length = read24(input + offset);
        if (length < 3 || length > size - offset) return false;
        Bits bits{input + offset + 3, length - 3};
        if (!unpackRow(bits, slices[row % 4], tables, width / 16)) return false;
        offset += length;
    }
    if (offset != size) return false;

    output = {static_cast<uint8_t>(input[0] - 100), 4, 0, 0};
    for (auto &slice : slices) {
        if (slice.bytes.size() >= 0xffffff) return false;
        slice.finish();
        output.insert(output.end(), slice.bytes.begin(), slice.bytes.end());
    }
    return true;
}
