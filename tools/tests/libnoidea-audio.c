/* POSIX loopback regression test for the vendored receiver's audio path. */
#include <assert.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../../third_party/libnoidea/src/recv.c"

#define SAMPLES 4

static int packets;
static noidea_packet_audio_t last;
static float planes[2][SAMPLES];

static int on_packet(noidea_packet_t *packet, void *unused) {
    (void)unused;
    assert(packet->type == NDI_DATA_AUDIO);
    last = *(noidea_packet_audio_t *)packet->packet;
    if (last.fourcc == NDI_FOURCC_FOWT) {
        assert(last.num_channels == 2 && last.num_samples == SAMPLES);
        for (int i = 0; i < 2; i++)
            memcpy(planes[i], last.data[i], sizeof planes[i]);
    }
    packets++;
    return 0;
}

static void send_audio(int fd, uint32_t fourcc, uint32_t samples, uint32_t channels,
                       const void *body, uint32_t size) {
    unsigned char packet[12 + 33 + 64] = {0};
    assert(size <= 64);
    SetWLE(packet, 0, 0x8001);
    SetWLE(packet, 2, NDI_DATA_AUDIO);
    SetDWLE(packet, 4, 33);
    SetDWLE(packet, 8, size);
    SetDWLE(packet + 12, 0, fourcc);
    SetDWLE(packet + 12, 4, samples);
    SetDWLE(packet + 12, 8, channels);
    SetDWLE(packet + 12, 12, 48000);
    scramble_type1(packet + 12, 33, 33 + size);
    memcpy(packet + 45, body, size);
    assert(write(fd, packet, 45 + size) == (ssize_t)(45 + size));
}

int main(void) {
    int fd[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, fd) == 0);
    noidea_opts opts = {"127.0.0.1", 5960, NDI_TALLY_NONE};
    internal_recv_ctx_t *ctx = noidea_recv_create(&opts, on_packet, NULL, 0);
    assert(ctx);
    ctx->socket_fd = fd[0];
    assert(noidea_recv_send_metadata(ctx) == 0);

    /* A silent channel has a zero scale factor and no samples in the body. */
    for (int live = 0; live < 4; live++) {
        unsigned char body[8 + 2 * SAMPLES * 2] = {0};
        int channels = 0;
        for (int i = 0; i < 2; i++) {
            if (live >> i & 1) {
                SetDWLE(body, i * 4, 0x3f800000); /* 1.0f */
                channels++;
            }
        }
        for (int i = 0; i < channels * SAMPLES; i++)
            SetWLE(body + 8, i * 2, 32767);
        send_audio(fd[1], NDI_FOURCC_FOWT, SAMPLES, 2, body, 8 + channels * SAMPLES * 2);
        assert(noidea_recv_capture(ctx) == 0 && packets == live + 1);
        for (int i = 0; i < 2; i++)
            for (int j = 0; j < SAMPLES; j++)
                assert(planes[i][j] == (live >> i & 1 ? 1.0f : 0.0f));
    }
    puts("Silent channels passed");

    /* A refused packet must not leave its body to be read as the next one. */
    static const struct { uint32_t fourcc, samples, channels, size; } bad[] = {
        {NDI_FOURCC_SOWT, SAMPLES, 0, 16},
        {NDI_FOURCC_SOWT, SAMPLES, 17, 16},
        {NDI_FOURCC_SOWT, 0, 2, 16},
        {NDI_FOURCC_SOWT, 65537, 2, 16},
        {NDI_FOURCC_FOWT, SAMPLES, 2, 4},
        {NDI_FOURCC('n', 'o', 'n', 'e'), SAMPLES, 2, 16},
    };
    const unsigned char pcm[16] = {0};
    packets = 0;
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) {
        send_audio(fd[1], bad[i].fourcc, bad[i].samples, bad[i].channels, pcm, bad[i].size);
        send_audio(fd[1], NDI_FOURCC_SOWT, SAMPLES, 2, pcm, sizeof pcm);
        assert(noidea_recv_capture(ctx) < 0 && packets == (int)i);
        assert(noidea_recv_capture(ctx) == 0 && packets == (int)i + 1);
    }

    close(fd[1]);
    noidea_recv_close(ctx);
    puts("Refused audio packets passed");
    return 0;
}
