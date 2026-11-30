#include <string.h>

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n >= 4 && (((uintptr_t)d | (uintptr_t)s) & 3U) == 0) {
        *(uint32_t *)d = *(const uint32_t *)s;
        d += 4;
        s += 4;
        n -= 4;
    }
    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) {
        return dst;
    }
    if (d < s) {
        while (n--) {
            *d++ = *s++;
        }
    } else {
        d += n;
        s += n;
        while (n--) {
            *--d = *--s;
        }
    }
    return dst;
}

void *memset(void *dst, int val, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    uint8_t b = (uint8_t)(val & 0xFF);
    uint32_t w = ((uint32_t)b << 24) | ((uint32_t)b << 16) | ((uint32_t)b << 8) | (uint32_t)b;
    while (n && ((uintptr_t)d & 3U)) {
        *d++ = b;
        n--;
    }
    while (n >= 4) {
        *(uint32_t *)d = w;
        d += 4;
        n -= 4;
    }
    while (n--) {
        *d++ = b;
    }
    return dst;
}

void *memset32(uint32_t *dst, uint32_t val, size_t count) {
    uint32_t *p = dst;
    while (count--) {
        *p++ = val;
    }
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    while (n--) {
        if (*pa != *pb) {
            return (int)*pa - (int)*pb;
        }
        pa++;
        pb++;
    }
    return 0;
}

size_t strlen(const char *s) {
    size_t len = 0;
    if (!s) return 0;
    while (s[len]) {
        len++;
    }
    return len;
}

int strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    if (n == 0) return 0;
    while (n-- > 1 && *a && (*a == *b)) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

char tolower_c(char c) {
    if (c >= 'A' && c <= 'Z') return (char)(c + ('a' - 'A'));
    return c;
}

char toupper_c(char c) {
    if (c >= 'a' && c <= 'z') return (char)(c - ('a' - 'A'));
    return c;
}

int isdigit_c(char c) {
    return (c >= '0' && c <= '9');
}

int isalpha_c(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

int isspace_c(char c) {
    return (c == ' ' || c == '\t' || c == '\n' || c == '\r');
}

int strcasecmp(const char *a, const char *b) {
    while (*a && (tolower_c(*a) == tolower_c(*b))) {
        a++;
        b++;
    }
    return (int)(uint8_t)tolower_c(*a) - (int)(uint8_t)tolower_c(*b);
}

int strncasecmp(const char *a, const char *b, size_t n) {
    if (n == 0) return 0;
    while (n-- > 1 && *a && (tolower_c(*a) == tolower_c(*b))) {
        a++;
        b++;
    }
    return (int)(uint8_t)tolower_c(*a) - (int)(uint8_t)tolower_c(*b);
}

char *strcpy(char *dst, const char *src) {
    char *ret = dst;
    while ((*dst++ = *src++) != '\0') {}
    return ret;
}

char *strncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    for (; i < n; i++) {
        dst[i] = '\0';
    }
    return dst;
}

char *strcat(char *dst, const char *src) {
    char *p = dst + strlen(dst);
    while ((*p++ = *src++) != '\0') {}
    return dst;
}

char *strncat(char *dst, const char *src, size_t n) {
    char *p = dst + strlen(dst);
    size_t i = 0;
    for (; i < n && src[i] != '\0'; i++) {
        p[i] = src[i];
    }
    p[i] = '\0';
    return dst;
}

char *strchr(const char *s, int c) {
    char ch = (char)c;
    while (*s) {
        if (*s == ch) return (char *)s;
        s++;
    }
    if (ch == '\0') return (char *)s;
    return NULL;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    char ch = (char)c;
    while (*s) {
        if (*s == ch) last = s;
        s++;
    }
    if (ch == '\0') return (char *)s;
    return (char *)last;
}

char *strstr(const char *haystack, const char *needle) {
    size_t nlen;
    if (!*needle) return (char *)haystack;
    nlen = strlen(needle);
    while (*haystack) {
        if (*haystack == *needle && strncmp(haystack, needle, nlen) == 0) {
            return (char *)haystack;
        }
        haystack++;
    }
    return NULL;
}

int atoi(const char *s) {
    int sign = 1;
    int val = 0;
    if (!s) return 0;
    while (isspace_c(*s)) s++;
    if (*s == '-') {
        sign = -1;
        s++;
    } else if (*s == '+') {
        s++;
    }
    while (isdigit_c(*s)) {
        val = val * 10 + (*s - '0');
        s++;
    }
    return val * sign;
}

uint32_t strtoul_hex(const char *s) {
    uint32_t val = 0;
    if (!s) return 0;
    while (isspace_c(*s)) s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (*s) {
        char c = *s++;
        if (c >= '0' && c <= '9') val = (val << 4) | (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') val = (val << 4) | (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') val = (val << 4) | (uint32_t)(c - 'A' + 10);
        else break;
    }
    return val;
}

static void buf_putc(char *buf, size_t size, size_t *pos, char c) {
    if (size > 0 && *pos + 1 < size) {
        buf[*pos] = c;
    }
    (*pos)++;
}

static int u32_to_str(uint32_t val, uint32_t base, int upper, char *tmp) {
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char rev[32];
    int i = 0;
    int len = 0;
    if (val == 0) {
        tmp[0] = '0';
        tmp[1] = '\0';
        return 1;
    }
    while (val > 0) {
        rev[i++] = digits[val % base];
        val /= base;
    }
    while (i > 0) {
        tmp[len++] = rev[--i];
    }
    tmp[len] = '\0';
    return len;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    size_t pos = 0;
    if (!fmt) {
        if (size > 0) buf[0] = '\0';
        return 0;
    }

    while (*fmt) {
        if (*fmt != '%') {
            buf_putc(buf, size, &pos, *fmt++);
            continue;
        }
        fmt++; /* skip '%' */

        int left_align = 0;
        int zero_pad = 0;
        int width = 0;
        int precision = -1;

        while (*fmt == '-' || *fmt == '0') {
            if (*fmt == '-') left_align = 1;
            if (*fmt == '0') zero_pad = 1;
            fmt++;
        }
        if (left_align) zero_pad = 0;

        while (isdigit_c(*fmt)) {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }

        if (*fmt == '.') {
            fmt++;
            precision = 0;
            while (isdigit_c(*fmt)) {
                precision = precision * 10 + (*fmt - '0');
                fmt++;
            }
        }

        /* Skip optional 'l' or 'h' length modifiers (32-bit on i386) */
        if (*fmt == 'l' || *fmt == 'h' || *fmt == 'z') {
            fmt++;
        }

        char spec = *fmt ? *fmt++ : '\0';
        if (spec == '\0') break;

        if (spec == '%') {
            buf_putc(buf, size, &pos, '%');
        } else if (spec == 'c') {
            char c = (char)va_arg(ap, int);
            if (!left_align) {
                for (int p = 1; p < width; p++) buf_putc(buf, size, &pos, ' ');
            }
            buf_putc(buf, size, &pos, c);
            if (left_align) {
                for (int p = 1; p < width; p++) buf_putc(buf, size, &pos, ' ');
            }
        } else if (spec == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int slen = (int)strlen(s);
            if (precision >= 0 && slen > precision) slen = precision;
            if (!left_align) {
                for (int p = slen; p < width; p++) buf_putc(buf, size, &pos, ' ');
            }
            for (int i = 0; i < slen; i++) {
                buf_putc(buf, size, &pos, s[i]);
            }
            if (left_align) {
                for (int p = slen; p < width; p++) buf_putc(buf, size, &pos, ' ');
            }
        } else if (spec == 'd' || spec == 'i') {
            int32_t v = va_arg(ap, int32_t);
            uint32_t uv;
            int neg = 0;
            char num[32];
            if (v < 0) {
                neg = 1;
                uv = (uint32_t)(-(v + 1)) + 1U;
            } else {
                uv = (uint32_t)v;
            }
            int nlen = u32_to_str(uv, 10, 0, num);
            int total = nlen + neg;
            if (!left_align && !zero_pad) {
                for (int p = total; p < width; p++) buf_putc(buf, size, &pos, ' ');
            }
            if (neg) buf_putc(buf, size, &pos, '-');
            if (!left_align && zero_pad) {
                for (int p = total; p < width; p++) buf_putc(buf, size, &pos, '0');
            }
            for (int i = 0; i < nlen; i++) buf_putc(buf, size, &pos, num[i]);
            if (left_align) {
                for (int p = total; p < width; p++) buf_putc(buf, size, &pos, ' ');
            }
        } else if (spec == 'u' || spec == 'x' || spec == 'X' || spec == 'p') {
            uint32_t uv = va_arg(ap, uint32_t);
            uint32_t base = (spec == 'u') ? 10U : 16U;
            int upper = (spec == 'X');
            char num[32];
            if (spec == 'p') {
                buf_putc(buf, size, &pos, '0');
                buf_putc(buf, size, &pos, 'x');
                width = 8;
                zero_pad = 1;
            }
            int nlen = u32_to_str(uv, base, upper, num);
            char padc = zero_pad ? '0' : ' ';
            if (!left_align) {
                for (int p = nlen; p < width; p++) buf_putc(buf, size, &pos, padc);
            }
            for (int i = 0; i < nlen; i++) buf_putc(buf, size, &pos, num[i]);
            if (left_align) {
                for (int p = nlen; p < width; p++) buf_putc(buf, size, &pos, ' ');
            }
        } else {
            buf_putc(buf, size, &pos, '%');
            buf_putc(buf, size, &pos, spec);
        }
    }

    if (size > 0) {
        buf[(pos < size) ? pos : (size - 1)] = '\0';
    }
    return (int)pos;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int ret = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return ret;
}
