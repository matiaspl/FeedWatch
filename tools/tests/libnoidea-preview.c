/* POSIX loopback regression test for the vendored receiver. */
#include <assert.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../../third_party/libnoidea/src/recv.c"

static int videos;
static unsigned expected_field;
static int on_packet(noidea_packet_t *packet, void *unused) {
    (void)unused;
    assert(packet->type == NDI_DATA_VIDEO);
    noidea_packet_video_t *v = packet->packet;
    assert(v->fourcc == NDI_FOURCC_SPEEDHQ);
    assert(v->width == 640 && v->height == 360 && v->size == 4);
    assert(v->field == expected_field);
    videos++;
    return 0;
}

static void read_exact(int fd, void *data, size_t size) {
    unsigned char *p = data;
    while (size) {
        ssize_t n = read(fd, p, size);
        assert(n > 0);
        p += n;
        size -= n;
    }
}

int main(void) {
    int fd[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, fd) == 0);
    noidea_opts opts = {"127.0.0.1", 5960, NDI_TALLY_NONE};
    internal_recv_ctx_t *ctx = noidea_recv_create(&opts, on_packet, NULL, 0);
    assert(ctx);
    ctx->socket_fd = fd[0];
    assert(noidea_recv_set_low_bandwidth(ctx) == 0);
    assert(noidea_recv_send_metadata(ctx) == 0);
    assert(noidea_recv_set_low_bandwidth(ctx) < 0);
    for (int i = 0; i < 5; i++) {
        unsigned char header[12], body[512];
        read_exact(fd[1], header, sizeof header);
        unsigned len = GetDWLE(header, 8);
        assert(len + 8 <= sizeof body);
        read_exact(fd[1], body, len + 8);
        unscramble_type1(body, len + 8, len + 8);
        assert(body[8 + len - 1] == 0);
        if (i == 2) assert(strstr((char *)body + 8, "quality=\"low\""));
    }
    unsigned char frame[12 + 56 + 4] = {0};
    SetWLE(frame, 0, 0x8001);
    SetWLE(frame, 2, NDI_DATA_VIDEO);
    SetDWLE(frame, 4, 56);
    SetDWLE(frame, 8, 4);
    SetDWLE(frame + 12, 0, NDI_FOURCC('s','h','q','2'));
    SetDWLE(frame + 12, 4, 640);
    SetDWLE(frame + 12, 8, 360);
    unsigned char plain[56];
    memcpy(plain, frame + 12, sizeof plain);
    for (expected_field = 0; expected_field < 3; expected_field++) {
        memcpy(frame + 12, plain, sizeof plain);
        SetDWLE(frame + 12, 24, expected_field);
        scramble_type1(frame + 12, 56, 60);
        assert(write(fd[1], frame, 5) == 5);
        assert(write(fd[1], frame + 5, sizeof frame - 5) == sizeof frame - 5);
        assert(noidea_recv_capture(ctx) == 0 && videos == (int)expected_field + 1);
    }
    close(fd[1]);
    assert(noidea_recv_capture(ctx) < 0);
    noidea_recv_close(ctx);
    puts("Preview handshake and lowercase video passed");
    return 0;
}
