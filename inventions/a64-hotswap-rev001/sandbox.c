#define _GNU_SOURCE
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

typedef int (*code_fn)(void);
typedef struct {
    uint64_t saw42, saw1337, unexpected;
} reader_stats;

enum { READERS = 4, PUBLISHES = 4000 };

static _Atomic(code_fn) active;
static atomic_bool keep_running = ATOMIC_VAR_INIT(true);

/* AArch64: movz w0, #imm16; ret. No executable pages are ever writable. */
static void *make_rx_code(int value, size_t page_size) {
    const uint32_t words[2] = {
        0x52800000u | ((uint32_t)value << 5),
        0xd65f03c0u
    };
    void *page = mmap(NULL, page_size, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) return MAP_FAILED;
    memcpy(page, words, sizeof(words));
    __builtin___clear_cache((char *)page, (char *)page + sizeof(words));
    if (mprotect(page, page_size, PROT_READ | PROT_EXEC) != 0) {
        int saved = errno;
        munmap(page, page_size);
        errno = saved;
        return MAP_FAILED;
    }
    return page;
}

static void *reader(void *arg) {
    reader_stats *s = (reader_stats *)arg;
    while (atomic_load_explicit(&keep_running, memory_order_acquire)) {
        code_fn fn = atomic_load_explicit(&active, memory_order_acquire);
        int v = fn();
        if (v == 42) ++s->saw42;
        else if (v == 1337) ++s->saw1337;
        else ++s->unexpected;
    }
    return NULL;
}

int main(void) {
#if !defined(__aarch64__)
    fputs("SKIP: requires native AArch64\n", stderr);
    return 77;
#endif
    long psz = sysconf(_SC_PAGESIZE);
    if (psz <= 0) { perror("sysconf"); return 1; }
    void *a = make_rx_code(42, (size_t)psz);
    void *b = make_rx_code(1337, (size_t)psz);
    if (a == MAP_FAILED || b == MAP_FAILED) {
        perror("mmap/mprotect (W^X policy)");
        if (a != MAP_FAILED) munmap(a, (size_t)psz);
        if (b != MAP_FAILED) munmap(b, (size_t)psz);
        return 2;
    }
    code_fn fa = (code_fn)a, fb = (code_fn)b;
    printf("BEFORE: %d\n", fa());
    printf("AFTER_CODE_GENERATION: %d\n", fb());
    if (fa() != 42 || fb() != 1337) {
        fputs("FAIL: wrong code returned\n", stderr);
        return 3;
    }
    atomic_init(&active, fa);
    pthread_t threads[READERS];
    reader_stats stats[READERS] = {0};
    int started = 0;
    for (int i = 0; i < READERS; ++i) {
        int err = pthread_create(&threads[i], NULL, reader, &stats[i]);
        if (err) { fprintf(stderr, "pthread_create error=%d\n", err); break; }
        ++started;
    }
    struct timespec nap = {.tv_sec = 0, .tv_nsec = 100000};
    for (int i = 0; i < PUBLISHES; ++i) {
        atomic_store_explicit(&active, (i & 1) ? fa : fb, memory_order_release);
        nanosleep(&nap, NULL);
    }
    atomic_store_explicit(&keep_running, false, memory_order_release);
    for (int i = 0; i < started; ++i) pthread_join(threads[i], NULL);
    uint64_t a_count=0,b_count=0,errors=0;
    for (int i = 0; i < started; ++i) {
        a_count += stats[i].saw42; b_count += stats[i].saw1337;
        errors += stats[i].unexpected;
    }
    printf("READERS=%d PUBLISHES=%d\n", started, PUBLISHES);
    printf("SAW_42=%" PRIu64 " SAW_1337=%" PRIu64 " UNEXPECTED=%" PRIu64 "\n", a_count,b_count,errors);
    int ok = (started == READERS && a_count > 0 && b_count > 0 && errors == 0);
    puts(ok ? "PASS: immutable W^X code publication; no stop-the-world pause" :
              "FAIL: missing observed version, launch failure, or invalid return");
    /* No unmap until every reader has completed: avoids use-after-unmap. */
    munmap(a, (size_t)psz);
    munmap(b, (size_t)psz);
    return ok ? 0 : 4;
}

[executed on device: localhost (178c0fac-f168-48e7-8b43-b4a009310c4d)]