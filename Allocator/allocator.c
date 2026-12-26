#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define ARENA_SZ (1u << 20)
#define ALIGN 16u

struct blk {
    size_t sz;
    int free;
    struct blk *next;
};

#define HDR_SZ ((sizeof(struct blk) + ALIGN - 1u) & ~(size_t)(ALIGN - 1u))

static union {
    long double align;
    unsigned char buf[ARENA_SZ];
} arena;

static struct blk *head;

static size_t align_up(size_t n) {
    return (n + ALIGN - 1u) & ~(size_t)(ALIGN - 1u);
}

static void init_arena(void) {
    head = (struct blk *)arena.buf;
    head->sz = ARENA_SZ - HDR_SZ;
    head->free = 1;
    head->next = NULL;
}

static void split(struct blk *b, size_t n) {
    if (b->sz < n + HDR_SZ + ALIGN) return;
    struct blk *nb = (struct blk *)((unsigned char *)b + HDR_SZ + n);
    nb->sz = b->sz - n - HDR_SZ;
    nb->free = 1;
    nb->next = b->next;
    b->sz = n;
    b->next = nb;
}

static void coalesce(void) {
    struct blk *c = head;
    while (c && c->next) {
        if (c->free && c->next->free) {
            c->sz += HDR_SZ + c->next->sz;
            c->next = c->next->next;
        } else {
            c = c->next;
        }
    }
}

void *my_malloc(size_t n) {
    if (!n) return NULL;
    if (!head) init_arena();
    n = align_up(n);
    for (struct blk *c = head; c; c = c->next) {
        if (c->free && c->sz >= n) {
            split(c, n);
            c->free = 0;
            return (unsigned char *)c + HDR_SZ;
        }
    }
    return NULL;
}

void my_free(void *p) {
    if (!p) return;
    unsigned char *u = (unsigned char *)p;
    if (u < arena.buf + HDR_SZ || u >= arena.buf + ARENA_SZ) return;
    struct blk *b = (struct blk *)(u - HDR_SZ);
    b->free = 1;
    coalesce();
}

void *my_calloc(size_t cnt, size_t sz) {
    if (sz && cnt > (size_t)-1 / sz) return NULL;
    size_t total = cnt * sz;
    void *p = my_malloc(total);
    if (p) memset(p, 0, total);
    return p;
}

void *my_realloc(void *p, size_t n) {
    if (!p) return my_malloc(n);
    if (!n) {
        my_free(p);
        return NULL;
    }
    struct blk *b = (struct blk *)((unsigned char *)p - HDR_SZ);
    size_t need = align_up(n);
    if (b->sz >= need) {
        split(b, need);
        return p;
    }
    if (b->next && b->next->free && b->sz + HDR_SZ + b->next->sz >= need) {
        b->sz += HDR_SZ + b->next->sz;
        b->next = b->next->next;
        split(b, need);
        return p;
    }
    void *np = my_malloc(n);
    if (!np) return NULL;
    memcpy(np, p, b->sz < n ? b->sz : n);
    my_free(p);
    return np;
}

static void dump(const char *tag) {
    printf("[%s]\n", tag);
    for (struct blk *c = head; c; c = c->next) {
        printf("  %p  sz=%-7zu %s\n", (void *)c, c->sz, c->free ? "free" : "used");
    }
}

int main(void) {
    int *a = my_malloc(sizeof(int) * 16);
    char *b = my_calloc(64, 1);
    double *c = my_malloc(sizeof(double) * 32);
    for (int i = 0; i < 16; i++) a[i] = i * 3;
    strcpy(b, "heap");
    dump("after alloc");

    my_free(b);
    my_free(c);
    dump("after free b,c");

    a = my_realloc(a, sizeof(int) * 128);
    printf("a[15]=%d\n", a[15]);
    dump("after realloc a");

    my_free(a);
    dump("after free all");
    return 0;
}