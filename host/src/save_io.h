#pragma once

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

/* The game thread is the sole writer. SD rename requires an absent target.
 * The native rollback name is separate from MV's own "...bak.sav" keys. */
enum { SAVE_PATH_CAP = 1100 };
static int save_paths(const char *path, char *old, char *tmp) {
    size_t n = strlen(path);
    if (!n || n > SAVE_PATH_CAP - sizeof ".f2old") return 0;
    memcpy(old, path, n);
    memcpy(old + n, ".f2old", sizeof ".f2old");
    if (tmp) {
        memcpy(tmp, path, n);
        memcpy(tmp + n, ".tmp", sizeof ".tmp");
    }
    return 1;
}

/* Return 0 only for a confirmed absent file. */
static int save_exists(const char *path) {
    struct stat st;
    if (!stat(path, &st)) return S_ISREG(st.st_mode) ? 1 : -1;
    return errno == ENOENT ? 0 : -1;
}

static FILE *save_open_read(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f || errno != ENOENT) return f;
    size_t n = strlen(path);
    char old[SAVE_PATH_CAP];
    if (n < 4 || strcmp(path + n - 4, ".sav") || !save_paths(path, old, NULL)) return NULL;
    /* Power loss between renames or failed rollback. Never read a partial .tmp. */
    return fopen(old, "rb");
}

static int save_replace(const char *path, const void *data, size_t len, void (*warn)(const char *)) {
    char tmp[SAVE_PATH_CAP], old[SAVE_PATH_CAP];
    if (!data || !save_paths(path, old, tmp)) return 0;
    int current = save_exists(path), recovery = save_exists(old);
    if (current < 0 || recovery < 0 || save_exists(tmp) < 0) return 0;
    if (recovery) {
        if (current) {
            warn("Save conflict. Preserve both the live file and its .f2old copy before retrying.");
            return 0;
        }
        if (rename(old, path)) return 0;
        current = 1;
    }

    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, len, f) == len && !ferror(f) && !fflush(f);
#ifdef _WIN32
    if (ok) ok = _commit(_fileno(f)) == 0;
#else
    if (ok) ok = fsync(fileno(f)) == 0;
#endif
    if (fclose(f)) ok = 0;
    if (!ok || (current && rename(path, old))) {
        remove(tmp);
        return 0;
    }
    if (rename(tmp, path)) {
        if (current && rename(old, path)) warn("Original save retained as .f2old after rollback failed.");
        remove(tmp);
        return 0;
    }
    /* The new save is committed. A failed cleanup must not trigger MV rescue. */
    if (current && remove(old)) warn("New save committed. Previous save retained as .f2old.");
    return 1;
}

static int save_remove(const char *path) {
    char old[SAVE_PATH_CAP];
    /* Avoid resurrecting a stale rollback file on the next launch. */
    if (!save_paths(path, old, NULL) || save_exists(old) != 0) return 0;
    int current = save_exists(path);
    return !current || (current > 0 && !remove(path));
}
