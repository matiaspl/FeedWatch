// SPDX-License-Identifier: LGPL-2.1-or-later
/*****************************************************************************
 * discovery.c: service discovery implementation
 *****************************************************************************
 * Copyright © 2025 libnoidea authors and VideoLAN
 *
 * Authors: Jean-Baptiste Kempf
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

/**
 * Service discovery implementation using libmicrodns
 */
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

#ifdef _WIN32
#define sleep(x) Sleep((x) * 1000)
#endif

#include <microdns/microdns.h>
#include <extensions/discovery.h>

typedef struct internal_discovery_ctx {
    noidea_discovery_cb cb;
    struct mdns_ctx *mctx;
    pthread_t thread;
    pthread_mutex_t mutex;
    int stopped;
    void *user_data;
} internal_discovery_ctx_t;

noidea_discovery_ctx_t noidea_discovery_create(noidea_discovery_cb callback, void *user_data) {
    internal_discovery_ctx_t *ctx = calloc(1, sizeof(internal_discovery_ctx_t));

    if (!ctx) {
        fprintf(stderr, "Failed to allocate discovery context\n");
        return NULL;
    }

    if (pthread_mutex_init(&ctx->mutex, NULL) != 0) {
        fprintf(stderr, "Failed to initialize mutex\n");
        goto cleanup_create;
    }

    if (mdns_init(&ctx->mctx, MDNS_ADDR_IPV4, MDNS_PORT) != 0) {
        fprintf(stderr, "Failed to initialize mDNS context\n");
        pthread_mutex_destroy(&ctx->mutex);
        goto cleanup_create;
    }

    ctx->cb = callback;
    ctx->user_data = user_data;
    ctx->stopped = true;

    return ctx;

cleanup_create:
    free(ctx);
    return NULL;
}

static bool cb_mdns_should_stop(void *p_cookie) {
    internal_discovery_ctx_t *ctx = p_cookie;
    pthread_mutex_lock(&ctx->mutex);
    bool stop = ctx->stopped;
    pthread_mutex_unlock(&ctx->mutex);
    return stop;
}

static void cb_mdns(void *p_cookie, int status, const struct rr_entry *entries) {
    internal_discovery_ctx_t *ctx = p_cookie;

    if (status < 0) {
        fprintf(stderr, "mDNS error: %d\n", status);
        return;
    }

    noidea_source_t *source = calloc(1, sizeof(*source));
    if (!source) {
        fprintf(stderr, "Failed to allocate source\n");
        return;
    }

    for (const struct rr_entry *e = entries; e != NULL; e = e->next) {
        switch (e->type) {
        case RR_A: {
            source->name = strdup(e->name);
            source->ip = strdup(e->data.A.addr_str);
            break;
        }
        case RR_SRV: {
            source->port = e->data.SRV.port;
            break;
        }
        case RR_PTR: {
            // The PTR domain is "<instance>._ndi._tcp.local"; keep <instance>
            static const char suffix[] = "._ndi._tcp.local";
            const size_t suffix_len = sizeof(suffix) - 1;
            const char *domain = e->data.PTR.domain;
            size_t len = domain ? strlen(domain) : 0;

            // Tolerate a fully qualified name ending with a dot
            if (len > 0 && domain[len - 1] == '.')
                len--;
            if (len <= suffix_len ||
                memcmp(domain + len - suffix_len, suffix, suffix_len) != 0)
                break;
            len -= suffix_len;

            char *instance = malloc(len + 1);
            if (instance) {
                memcpy(instance, domain, len);
                instance[len] = '\0';
                source->source_name = instance;
            }
            break;
        }
        default:
            // Skip entry types we do not handle
            continue;
        }
    }

    ctx->cb(source, ctx->user_data);

    free(source->source_name);
    free(source->ip);
    free(source->name);
    free(source);
}

static void *discovery_thread_func(void *data) {
    internal_discovery_ctx_t *ctx = data;

    static const char *names = "_ndi._tcp.local";
    if (mdns_listen(ctx->mctx, &names, 1, RR_PTR, 5, cb_mdns_should_stop, cb_mdns, ctx) != 0) {
        fprintf(stderr, "Failed to start mDNS listener\n");
        return NULL;
    }

    return NULL;
}

int noidea_discovery_start(noidea_discovery_ctx_t ctx) {
    internal_discovery_ctx_t *ictx = ctx;
    assert(ictx != NULL);

    pthread_mutex_lock(&ictx->mutex);
    bool stop = ictx->stopped;
    ictx->stopped = false;
    pthread_mutex_unlock(&ictx->mutex);

    // Check if already running
    if (!stop)
        return -1;

    if (pthread_create(&ictx->thread, NULL, discovery_thread_func, ictx) != 0)
        return -1;
    return 0;
}

int noidea_discovery_stop(noidea_discovery_ctx_t ctx) {
    internal_discovery_ctx_t *ictx = ctx;
    assert(ictx != NULL);

    pthread_mutex_lock(&ictx->mutex);
    bool stop = ictx->stopped;
    ictx->stopped = true;
    pthread_mutex_unlock(&ictx->mutex);

    // Check if we are already stopped
    if (stop)
        return -1;

    pthread_join(ictx->thread, NULL);
    return 0;
}

void noidea_discovery_destroy(noidea_discovery_ctx_t ctx) {
    internal_discovery_ctx_t *ictx = ctx;
    noidea_discovery_stop(ictx);
    mdns_destroy(ictx->mctx);
    pthread_mutex_destroy(&ictx->mutex);
    free(ictx);
}

void noidea_list_sources(noidea_discovery_ctx_t ctx) {
    internal_discovery_ctx_t *ictx = ctx;
    if (!ictx) {
        fprintf(stderr, "No discovery context\n");
        return;
    }

    if (noidea_discovery_start(ictx) != 0) {
        fprintf(stderr, "Failed to start discovery\n");
        noidea_discovery_destroy(ictx);
        return;
    }

    sleep(5);

    noidea_discovery_destroy(ictx);
}
