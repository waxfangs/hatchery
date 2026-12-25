/* HATCHERY - https (see net.h), from WAND. Mbed TLS is built in, so it doesn't depend on what the Brick has */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "log.h"
#include "net.h"
#include "version.h"
#ifndef WITH_TLS
int net_get(const char *host, const char *path, unsigned char **out, long *n, long max, atomic_long *count, atomic_int *stop)
{
    (void)host; (void)path; (void)max; (void)count; (void)stop;
    *out = NULL; *n = 0;
    nlog("no internet in this build");
    return N_OFFLINE;
}
#else
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

int net_get(const char *host, const char *path, unsigned char **out, long *len, long max, atomic_long *count, atomic_int *stop)
{
    mbedtls_x509_crt ca; mbedtls_net_context net; mbedtls_ssl_context ssl; mbedtls_ssl_config conf; mbedtls_entropy_context ent; mbedtls_ctr_drbg_context rng;
    int r = -1, result = N_SITE, status = 0;
    long cap = max + 16384, n = 0, start = 0, want = -1;
    char q[600];
    unsigned char *all = malloc((size_t)cap + 1);
    const char *step = "memory";
    *out = NULL; *len = 0;
    mbedtls_x509_crt_init(&ca); mbedtls_net_init(&net); mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf); mbedtls_entropy_init(&ent); mbedtls_ctr_drbg_init(&rng);
#define TRY(what, call) do { step = what; if (*stop) goto out; if ((r = (call)) != 0) goto out; } while (0)
    if (!all) goto out;
    step = "certs.pem"; if (mbedtls_x509_crt_parse_file(&ca, "certs.pem") < 0) goto out;
    result = N_OFFLINE;
    TRY("not online", mbedtls_net_connect(&net, host, "443", MBEDTLS_NET_PROTO_TCP));
    result = N_SITE;
    TRY("random", mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &ent, NULL, 0));
    TRY("setup", mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT));
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_OPTIONAL);       /* checked by hand just below */
    mbedtls_ssl_conf_ca_chain(&conf, &ca, NULL);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &rng);
    mbedtls_ssl_conf_read_timeout(&conf, 12000);
    TRY("setup", mbedtls_ssl_setup(&ssl, &conf));
    TRY("setup", mbedtls_ssl_set_hostname(&ssl, host));
    mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, NULL, mbedtls_net_recv_timeout);
    TRY("it didn't answer", mbedtls_ssl_handshake(&ssl));
    /* the right site? A wrong date is forgiven: the Brick's clock is often off */
    TRY("not sure it's the right site", (int)(mbedtls_ssl_get_verify_result(&ssl) & ~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE)));
    int l = snprintf(q, sizeof(q), "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: HATCHERY/" VERSION " (https://github.com/waxfangs/hatchery)\r\nConnection: close\r\n\r\n", path, host);
    step = "asking";
    for (int at = 0; at < l; at += r) if ((r = mbedtls_ssl_write(&ssl, (unsigned char *)q + at, (size_t)(l - at))) <= 0) goto out;
    step = "reading";
    while (n < cap) {
        if (*stop) goto out;
        r = mbedtls_ssl_read(&ssl, all + n, (size_t)(cap - n));
        if (r <= 0) break;
        n += r; all[n] = 0;
        if (!start) {                                                    /* still in the answer's own heading */
            char *b = strstr((char *)all, "\r\n\r\n");
            if (!b) continue;
            start = (long)(b - (char *)all) + 4;
            *b = 0;
            if (sscanf((char *)all, "HTTP/%*s %d", &status) != 1) goto out;
            for (char *h = strstr((char *)all, "\r\n"); h; h = strstr(h + 2, "\r\n")) if (!strncasecmp(h + 2, "Content-Length:", 15)) want = atol(h + 17);
            if (count) *count += n - start;
        } else if (count) *count += r;
        if (want >= 0 && n - start >= want) break;
    }
    if (*stop) goto out;
    step = "the answer"; r = status;
    if (status != 200) goto out;
    step = "cut short"; r = (int)(n - start);
    if (want >= 0 ? n - start != want : n >= cap) goto out;
    *len = n - start;
    memmove(all, all + start, (size_t)*len); all[*len] = 0;
    *out = all; all = NULL;
    result = N_OK;
out:
    if (*stop && result != N_OK) result = N_STOPPED;
    if (result != N_OK) nlog("%s%s: %s (%d)", host, path, step, r);
    mbedtls_ssl_close_notify(&ssl);
    mbedtls_net_free(&net); mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&ent); mbedtls_x509_crt_free(&ca);
    free(all);
    return result;
}
#endif
