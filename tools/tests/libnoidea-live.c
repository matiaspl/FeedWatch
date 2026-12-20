/* Live NDI receiver probe. Usage: probe host port high|low */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <noidea/recv.h>

static int frames;
static int on_packet(noidea_packet_t *p, void *unused) {
    (void)unused;
    if (p->type == NDI_DATA_VIDEO) {
        noidea_packet_video_t *v = p->packet;
        fprintf(stdout, "video %c%c%c%c %ux%u %zu bytes\n",
            v->fourcc & 255, (v->fourcc >> 8) & 255,
            (v->fourcc >> 16) & 255, (v->fourcc >> 24) & 255,
            v->width, v->height, v->size);
        fflush(stdout);
        frames++;
    }
    return 0;
}
int main(int argc, char **argv) {
    if (argc != 4) return 2;
    alarm(12);
    noidea_opts opts = {argv[1], (unsigned short)atoi(argv[2]), NDI_TALLY_NONE};
    noidea_recv_ctx_t ctx = noidea_recv_create(&opts, on_packet, NULL, 0);
    if (!ctx) return 3;
    if (!strcmp(argv[3], "low") && noidea_recv_set_low_bandwidth(ctx)) return 4;
    if (noidea_recv_connect(ctx) || noidea_recv_send_metadata(ctx)) return 5;
    while (frames < 5) if (noidea_recv_capture(ctx) < 0) break;
    noidea_recv_close(ctx);
    return frames >= 5 ? 0 : 6;
}
