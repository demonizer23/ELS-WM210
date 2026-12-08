#include <string.h>
#include "util.h"

char *ftoa_s(char *buf, float v, int dec)
{
    static const uint32_t p10[] = { 1, 10, 100, 1000, 10000 };
    if (dec < 0) dec = 0;
    if (dec > 4) dec = 4;
    char *p = buf;
    if (v < 0) { v = -v; *p++ = '-'; }
    uint32_t m = p10[dec];
    uint32_t n = (uint32_t)(v * (float)m + 0.5f);
    uint32_t ip = n / m, fp = n % m;
    char t[12];
    int k = 0;
    do { t[k++] = (char)('0' + ip % 10); ip /= 10; } while (ip);
    while (k) *p++ = t[--k];
    if (dec) {
        *p++ = '.';
        for (int i = dec - 1; i >= 0; i--) { p[i] = (char)('0' + fp % 10); fp /= 10; }
        p += dec;
    }
    *p = 0;
    /* «-0.00» -> «0.00» */
    if (buf[0] == '-') {
        bool z = true;
        for (char *q = buf + 1; *q; q++) if (*q >= '1' && *q <= '9') z = false;
        if (z) memmove(buf, buf + 1, strlen(buf));
    }
    return buf;
}

float atof_s(const char *s, bool *ok)
{
    float sign = 1, v = 0, fr = 0.1f;
    bool dig = false;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { sign = -1; s++; } else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (float)(*s++ - '0'); dig = true; }
    if (*s == '.' || *s == ',') {
        s++;
        while (*s >= '0' && *s <= '9') { v += fr * (float)(*s++ - '0'); fr *= 0.1f; dig = true; }
    }
    if (ok) *ok = dig;
    return sign * v;
}

bool utf8_valid(const char *s)
{
    const uint8_t *p = (const uint8_t *)s;
    while (*p) {
        if (*p < 0x80) { p++; continue; }
        int n = (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0) return false;
        for (int i = 1; i <= n; i++) if ((p[i] & 0xC0) != 0x80) return false;
        p += n + 1;
    }
    return true;
}

static void put_u(char *out, int *o, uint16_t c)
{
    if (c < 0x80) out[(*o)++] = (char)c;
    else if (c < 0x800) { out[(*o)++] = (char)(0xC0 | (c >> 6)); out[(*o)++] = (char)(0x80 | (c & 0x3F)); }
    else { out[(*o)++] = (char)(0xE0 | (c >> 12)); out[(*o)++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[(*o)++] = (char)(0x80 | (c & 0x3F)); }
}

void cp866_to_utf8(const char *in, char *out, int max)
{
    const uint8_t *p = (const uint8_t *)in;
    int o = 0;
    while (*p && o < max - 3) {
        uint16_t c = *p++;
        if (c >= 0x80 && c <= 0xAF) c = (uint16_t)(0x410 + (c - 0x80));
        else if (c >= 0xE0 && c <= 0xEF) c = (uint16_t)(0x440 + (c - 0xE0));
        else if (c == 0xF0) c = 0x401;
        else if (c == 0xF1) c = 0x451;
        else if (c >= 0x80) c = '?';
        put_u(out, &o, c);
    }
    out[o] = 0;
}

void cp1251_to_utf8(const char *in, char *out, int max)
{
    const uint8_t *p = (const uint8_t *)in;
    int o = 0;
    while (*p && o < max - 3) {
        uint16_t c = *p++;
        if (c >= 0xC0) c = (uint16_t)(0x410 + (c - 0xC0));
        else if (c == 0xA8) c = 0x401;
        else if (c == 0xB8) c = 0x451;
        else if (c == 0xB9) c = 0x2116;
        else if (c >= 0x80) c = '?';
        put_u(out, &o, c);
    }
    out[o] = 0;
}

void str_trim(char *s)
{
    char *b = s;
    while (*b == ' ' || *b == '\t' || *b == '"') b++;
    if (b != s) memmove(s, b, strlen(b) + 1);
    int n = (int)strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == '"')) s[--n] = 0;
}
