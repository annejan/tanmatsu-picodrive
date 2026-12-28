// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#include "safefile.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_MAX_LEN 300

static bool tmp_name(char* tmp, const char* path) {
    return snprintf(tmp, PATH_MAX_LEN, "%s.tmp", path) < PATH_MAX_LEN;
}

static bool new_name(char* name, const char* path) {
    return snprintf(name, PATH_MAX_LEN, "%s.new", path) < PATH_MAX_LEN;
}

bool safefile_write(const char* path, const void* data, size_t size) {
    char tmp[PATH_MAX_LEN], fresh[PATH_MAX_LEN];
    if (!tmp_name(tmp, path) || !new_name(fresh, path)) {
        return false;
    }
    FILE* f = fopen(fresh, "wb");
    if (f == NULL) {
        return false;
    }
    bool ok = fwrite(data, 1, size, f) == size;
    ok      = fflush(f) == 0 && ok;
    ok      = fsync(fileno(f)) == 0 && ok;
    ok      = fclose(f) == 0 && ok;
    if (!ok) {
        remove(fresh);  // not finished: the old file stays the one
        return false;
    }
    remove(tmp);  // one that an earlier write left
    if (rename(fresh, tmp) != 0) {
        return false;
    }
    remove(path);  // FAT does not rename over a file
    return rename(tmp, path) == 0;
}

long safefile_read(const char* path, void* data, size_t size) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        // The write stopped between the remove and the rename: the ".tmp"
        // is a complete file (it gets that name after it is closed).
        char tmp[PATH_MAX_LEN];
        if (!tmp_name(tmp, path) || rename(tmp, path) != 0) {
            return -1;
        }
        f = fopen(path, "rb");
        if (f == NULL) {
            return -1;
        }
    }
    const size_t got = fread(data, 1, size, f);
    fclose(f);
    return (long)got;
}

void safefile_remove(const char* path) {
    char name[PATH_MAX_LEN];
    remove(path);
    if (tmp_name(name, path)) remove(name);
    if (new_name(name, path)) remove(name);
}

bool safefile_when(const char* path, time_t* when) {
    struct stat st;
    char        tmp[PATH_MAX_LEN];
    if (stat(path, &st) != 0 && (!tmp_name(tmp, path) || stat(tmp, &st) != 0)) {
        return false;
    }
    *when = st.st_mtime;
    return true;
}
