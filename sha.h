/* HATCHERY - a file's fingerprint (SHA-256), as 64 letters */
#ifndef SHA_H
#define SHA_H
void sha_hex(const unsigned char *d, unsigned long n, char out[65]);
#endif
