#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum jtype { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };

struct jval {
    enum jtype t;
    union {
        int b;
        double n;
        char *s;
        struct {
            struct jval **v;
            size_t len, cap;
        } arr;
        struct {
            char **k;
            struct jval **v;
            size_t len, cap;
        } obj;
    } u;
};

struct parser {
    const char *s;
    size_t i;
};

static struct jval *jnew(enum jtype t) {
    struct jval *v = calloc(1, sizeof(*v));
    if (v) v->t = t;
    return v;
}

static void jfree(struct jval *v) {
    if (!v) return;
    if (v->t == J_STR) {
        free(v->u.s);
    } else if (v->t == J_ARR) {
        for (size_t i = 0; i < v->u.arr.len; i++) jfree(v->u.arr.v[i]);
        free(v->u.arr.v);
    } else if (v->t == J_OBJ) {
        for (size_t i = 0; i < v->u.obj.len; i++) {
            free(v->u.obj.k[i]);
            jfree(v->u.obj.v[i]);
        }
        free(v->u.obj.k);
        free(v->u.obj.v);
    }
    free(v);
}

static void ws(struct parser *p) {
    while (p->s[p->i] == ' ' || p->s[p->i] == '\t' ||
           p->s[p->i] == '\n' || p->s[p->i] == '\r')
        p->i++;
}

static int hex4(const char *s, unsigned *out) {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}

static int push_ch(char **buf, size_t *len, size_t *cap, char c) {
    if (*len + 1 >= *cap) {
        size_t nc = *cap ? *cap * 2 : 32;
        char *nb = realloc(*buf, nc);
        if (!nb) return 0;
        *buf = nb;
        *cap = nc;
    }
    (*buf)[(*len)++] = c;
    (*buf)[*len] = '\0';
    return 1;
}

static int push_utf8(char **buf, size_t *len, size_t *cap, unsigned cp) {
    if (cp < 0x80) return push_ch(buf, len, cap, (char)cp);
    if (cp < 0x800) {
        return push_ch(buf, len, cap, (char)(0xC0 | (cp >> 6))) &&
               push_ch(buf, len, cap, (char)(0x80 | (cp & 0x3F)));
    }
    if (cp < 0x10000) {
        return push_ch(buf, len, cap, (char)(0xE0 | (cp >> 12))) &&
               push_ch(buf, len, cap, (char)(0x80 | ((cp >> 6) & 0x3F))) &&
               push_ch(buf, len, cap, (char)(0x80 | (cp & 0x3F)));
    }
    return push_ch(buf, len, cap, (char)(0xF0 | (cp >> 18))) &&
           push_ch(buf, len, cap, (char)(0x80 | ((cp >> 12) & 0x3F))) &&
           push_ch(buf, len, cap, (char)(0x80 | ((cp >> 6) & 0x3F))) &&
           push_ch(buf, len, cap, (char)(0x80 | (cp & 0x3F)));
}

static char *parse_str(struct parser *p) {
    if (p->s[p->i] != '"') return NULL;
    p->i++;
    char *buf = malloc(1);
    if (!buf) return NULL;
    buf[0] = '\0';
    size_t len = 0, cap = 1;

    while (p->s[p->i]) {
        unsigned char c = (unsigned char)p->s[p->i++];
        if (c == '"') return buf;
        if (c < 0x20) goto fail;
        if (c != '\\') {
            if (!push_ch(&buf, &len, &cap, (char)c)) goto fail;
            continue;
        }
        char e = p->s[p->i++];
        switch (e) {
        case '"': case '\\': case '/':
            if (!push_ch(&buf, &len, &cap, e)) goto fail;
            break;
        case 'b': if (!push_ch(&buf, &len, &cap, '\b')) goto fail; break;
        case 'f': if (!push_ch(&buf, &len, &cap, '\f')) goto fail; break;
        case 'n': if (!push_ch(&buf, &len, &cap, '\n')) goto fail; break;
        case 'r': if (!push_ch(&buf, &len, &cap, '\r')) goto fail; break;
        case 't': if (!push_ch(&buf, &len, &cap, '\t')) goto fail; break;
        case 'u': {
            unsigned cp = 0;
            if (!hex4(p->s + p->i, &cp)) goto fail;
            p->i += 4;
            if (cp >= 0xD800 && cp <= 0xDBFF) {
                if (p->s[p->i] != '\\' || p->s[p->i + 1] != 'u') goto fail;
                unsigned lo = 0;
                if (!hex4(p->s + p->i + 2, &lo) || lo < 0xDC00 || lo > 0xDFFF) goto fail;
                p->i += 6;
                cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
            }
            if (!push_utf8(&buf, &len, &cap, cp)) goto fail;
            break;
        }
        default:
            goto fail;
        }
    }
fail:
    free(buf);
    return NULL;
}

static struct jval *parse_num(struct parser *p) {
    size_t st = p->i;
    if (p->s[p->i] == '-') p->i++;
    if (p->s[p->i] == '0') {
        p->i++;
    } else if (isdigit((unsigned char)p->s[p->i])) {
        while (isdigit((unsigned char)p->s[p->i])) p->i++;
    } else {
        return NULL;
    }
    if (p->s[p->i] == '.') {
        p->i++;
        if (!isdigit((unsigned char)p->s[p->i])) return NULL;
        while (isdigit((unsigned char)p->s[p->i])) p->i++;
    }
    if (p->s[p->i] == 'e' || p->s[p->i] == 'E') {
        p->i++;
        if (p->s[p->i] == '+' || p->s[p->i] == '-') p->i++;
        if (!isdigit((unsigned char)p->s[p->i])) return NULL;
        while (isdigit((unsigned char)p->s[p->i])) p->i++;
    }
    char *end = NULL;
    double d = strtod(p->s + st, &end);
    if (end != p->s + p->i) return NULL;
    struct jval *v = jnew(J_NUM);
    if (v) v->u.n = d;
    return v;
}

static struct jval *parse_val(struct parser *p);

static struct jval *parse_arr(struct parser *p) {
    p->i++;
    struct jval *v = jnew(J_ARR);
    if (!v) return NULL;
    ws(p);
    if (p->s[p->i] == ']') {
        p->i++;
        return v;
    }
    for (;;) {
        ws(p);
        struct jval *el = parse_val(p);
        if (!el) goto fail;
        if (v->u.arr.len == v->u.arr.cap) {
            size_t nc = v->u.arr.cap ? v->u.arr.cap * 2 : 8;
            struct jval **nv = realloc(v->u.arr.v, nc * sizeof(*nv));
            if (!nv) {
                jfree(el);
                goto fail;
            }
            v->u.arr.v = nv;
            v->u.arr.cap = nc;
        }
        v->u.arr.v[v->u.arr.len++] = el;
        ws(p);
        if (p->s[p->i] == ',') {
            p->i++;
            continue;
        }
        if (p->s[p->i] == ']') {
            p->i++;
            return v;
        }
        goto fail;
    }
fail:
    jfree(v);
    return NULL;
}

static struct jval *parse_obj(struct parser *p) {
    p->i++;
    struct jval *v = jnew(J_OBJ);
    if (!v) return NULL;
    ws(p);
    if (p->s[p->i] == '}') {
        p->i++;
        return v;
    }
    for (;;) {
        ws(p);
        char *k = parse_str(p);
        if (!k) goto fail;
        ws(p);
        if (p->s[p->i] != ':') {
            free(k);
            goto fail;
        }
        p->i++;
        struct jval *el = parse_val(p);
        if (!el) {
            free(k);
            goto fail;
        }
        if (v->u.obj.len == v->u.obj.cap) {
            size_t nc = v->u.obj.cap ? v->u.obj.cap * 2 : 8;
            char **nk = realloc(v->u.obj.k, nc * sizeof(*nk));
            if (!nk) {
                free(k);
                jfree(el);
                goto fail;
            }
            v->u.obj.k = nk;
            struct jval **nv = realloc(v->u.obj.v, nc * sizeof(*nv));
            if (!nv) {
                free(k);
                jfree(el);
                goto fail;
            }
            v->u.obj.v = nv;
            v->u.obj.cap = nc;
        }
        v->u.obj.k[v->u.obj.len] = k;
        v->u.obj.v[v->u.obj.len] = el;
        v->u.obj.len++;
        ws(p);
        if (p->s[p->i] == ',') {
            p->i++;
            continue;
        }
        if (p->s[p->i] == '}') {
            p->i++;
            return v;
        }
        goto fail;
    }
fail:
    jfree(v);
    return NULL;
}

static struct jval *parse_val(struct parser *p) {
    ws(p);
    char c = p->s[p->i];
    if (c == '{') return parse_obj(p);
    if (c == '[') return parse_arr(p);
    if (c == '"') {
        char *s = parse_str(p);
        if (!s) return NULL;
        struct jval *v = jnew(J_STR);
        if (!v) {
            free(s);
            return NULL;
        }
        v->u.s = s;
        return v;
    }
    if (c == '-' || isdigit((unsigned char)c)) return parse_num(p);
    if (strncmp(p->s + p->i, "true", 4) == 0) {
        p->i += 4;
        struct jval *v = jnew(J_BOOL);
        if (v) v->u.b = 1;
        return v;
    }
    if (strncmp(p->s + p->i, "false", 5) == 0) {
        p->i += 5;
        struct jval *v = jnew(J_BOOL);
        if (v) v->u.b = 0;
        return v;
    }
    if (strncmp(p->s + p->i, "null", 4) == 0) {
        p->i += 4;
        return jnew(J_NULL);
    }
    return NULL;
}

static struct jval *jparse(const char *s) {
    struct parser p = {s, 0};
    struct jval *v = parse_val(&p);
    if (!v) return NULL;
    ws(&p);
    if (p.s[p.i] != '\0') {
        jfree(v);
        return NULL;
    }
    return v;
}

static void print_str(const char *s) {
    putchar('"');
    for (; *s; s++) {
        switch (*s) {
        case '"': fputs("\\\"", stdout); break;
        case '\\': fputs("\\\\", stdout); break;
        case '\b': fputs("\\b", stdout); break;
        case '\f': fputs("\\f", stdout); break;
        case '\n': fputs("\\n", stdout); break;
        case '\r': fputs("\\r", stdout); break;
        case '\t': fputs("\\t", stdout); break;
        default:
            if ((unsigned char)*s < 0x20) printf("\\u%04x", (unsigned char)*s);
            else putchar(*s);
        }
    }
    putchar('"');
}

static void jprint(const struct jval *v, int ind) {
    switch (v->t) {
    case J_NULL: fputs("null", stdout); break;
    case J_BOOL: fputs(v->u.b ? "true" : "false", stdout); break;
    case J_NUM: printf("%.15g", v->u.n); break;
    case J_STR: print_str(v->u.s); break;
    case J_ARR:
        if (!v->u.arr.len) {
            fputs("[]", stdout);
            break;
        }
        puts("[");
        for (size_t i = 0; i < v->u.arr.len; i++) {
            for (int j = 0; j < ind + 2; j++) putchar(' ');
            jprint(v->u.arr.v[i], ind + 2);
            puts(i + 1 < v->u.arr.len ? "," : "");
        }
        for (int j = 0; j < ind; j++) putchar(' ');
        putchar(']');
        break;
    case J_OBJ:
        if (!v->u.obj.len) {
            fputs("{}", stdout);
            break;
        }
        puts("{");
        for (size_t i = 0; i < v->u.obj.len; i++) {
            for (int j = 0; j < ind + 2; j++) putchar(' ');
            print_str(v->u.obj.k[i]);
            fputs(": ", stdout);
            jprint(v->u.obj.v[i], ind + 2);
            puts(i + 1 < v->u.obj.len ? "," : "");
        }
        for (int j = 0; j < ind; j++) putchar(' ');
        putchar('}');
        break;
    }
}

static char *read_all(FILE *fp) {
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    size_t n;
    while ((n = fread(buf + len, 1, cap - len - 1, fp)) > 0) {
        len += n;
        if (cap - len < 2) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) {
                free(buf);
                return NULL;
            }
            buf = nb;
        }
    }
    buf[len] = '\0';
    return buf;
}

int main(int argc, char **argv) {
    FILE *fp = stdin;
    if (argc > 1) {
        fp = fopen(argv[1], "rb");
        if (!fp) {
            perror(argv[1]);
            return 1;
        }
    }
    char *in = read_all(fp);
    if (fp != stdin) fclose(fp);
    if (!in) return 1;

    struct jval *root = jparse(in);
    free(in);
    if (!root) {
        fputs("invalid json\n", stderr);
        return 1;
    }
    jprint(root, 0);
    putchar('\n');
    jfree(root);
    return 0;
}