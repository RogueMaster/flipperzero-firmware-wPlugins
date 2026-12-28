/* Fake Storage implementation backed by a throwaway host directory.
 * Device path "/ext/a/b" maps to "<root>/ext/a/b". Nothing outside <root> is touched. */
#define _GNU_SOURCE
#include "fake_platform.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

struct Storage {
    int unused;
};

struct File {
    FILE* fp;
    DIR* dp;
    char path[1024];
    bool is_dir;
    FS_AccessMode am;
};

static Storage g_storage;
static char g_root[512];
static int64_t g_write_budget = -1;
static int64_t g_written = 0;

Storage* fake_storage_instance(void) {
    return &g_storage;
}

void fake_storage_init(const char* root_dir) {
    fmp_strlcpy(g_root, root_dir ? root_dir : "", sizeof(g_root));
    while(strlen(g_root) > 1 && g_root[strlen(g_root) - 1] == '/')
        g_root[strlen(g_root) - 1] = 0;
    /* The throwaway root may not exist yet: create every missing component. */
    for(char* p = g_root + 1; *p; p++) {
        if(*p != '/') continue;
        *p = 0;
        mkdir(g_root, 0700);
        *p = '/';
    }
    if(g_root[0]) mkdir(g_root, 0700);
}

void fake_storage_limit_writes(int64_t bytes) {
    g_write_budget = bytes;
    g_written = 0;
}

void fake_storage_reset_write_limit(void) {
    g_write_budget = -1;
    g_written = 0;
}

int64_t fake_storage_bytes_written(void) {
    return g_written;
}

/* Maps a device path to the host. Returns NULL for anything unsafe or outside
 * the /ext and /int roots, so a buggy app path can never escape the sandbox. */
const char* fake_host_path(const char* path, char* out, size_t out_size) {
    if(!path || !g_root[0] || !out || out_size == 0) return NULL;
    bool ok_root = (strncmp(path, "/ext", 4) == 0 && (path[4] == '/' || path[4] == 0)) ||
                   (strncmp(path, "/int", 4) == 0 && (path[4] == '/' || path[4] == 0));
    if(!ok_root) return NULL;
    /* Refuse traversal segments ("..") only: a plain file name that merely
     * contains two dots, such as ".._evil.txt", is a normal SD-card name. */
    for(const char* s = path; *s;) {
        if(*s == '/') {
            s++;
            continue;
        }
        const char* e = strchr(s, '/');
        size_t len = e ? (size_t)(e - s) : strlen(s);
        if(len == 2 && s[0] == '.' && s[1] == '.') return NULL;
        if(!e) break;
        s = e + 1;
    }
    if(strstr(path, "//") != NULL) return NULL;
    size_t plen = strlen(path);
    if(strlen(g_root) + plen + 2 > out_size) return NULL;
    if(path[4] == 0) {
        snprintf(out, out_size, "%s%s", g_root, path);
    } else {
        snprintf(out, out_size, "%s%s", g_root, path);
    }
    return out;
}

static bool host_of(const char* path, char* out, size_t out_size) {
    return fake_host_path(path, out, out_size) != NULL;
}

/* ---- host fixture helpers ----------------------------------------------- */

bool fake_host_mkdir(const char* path) {
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return false;
    for(char* p = hp + strlen(g_root) + 1; *p; p++) {
        if(*p == '/') {
            *p = 0;
            mkdir(hp, 0755);
            *p = '/';
        }
    }
    if(mkdir(hp, 0755) == 0) return true;
    struct stat st;
    return stat(hp, &st) == 0 && S_ISDIR(st.st_mode);
}

bool fake_host_write(const char* path, const void* data, size_t len) {
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return false;
    char dir[1024];
    fmp_strlcpy(dir, path, sizeof(dir));
    char* slash = strrchr(dir, '/');
    if(slash && slash != dir) {
        *slash = 0;
        fake_host_mkdir(dir);
    }
    FILE* f = fopen(hp, "wb");
    if(!f) return false;
    bool ok = (len == 0) || (fwrite(data, 1, len, f) == len);
    fclose(f);
    return ok;
}

bool fake_host_write_str(const char* path, const char* text) {
    return fake_host_write(path, text, strlen(text));
}

bool fake_host_exists(const char* path) {
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return false;
    struct stat st;
    return stat(hp, &st) == 0;
}

bool fake_host_is_dir(const char* path) {
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return false;
    struct stat st;
    return stat(hp, &st) == 0 && S_ISDIR(st.st_mode);
}

uint64_t fake_host_size(const char* path) {
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return 0;
    struct stat st;
    if(stat(hp, &st) != 0) return 0;
    return (uint64_t)st.st_size;
}

size_t fake_host_read(const char* path, void* out, size_t max) {
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return 0;
    FILE* f = fopen(hp, "rb");
    if(!f) return 0;
    size_t got = fread(out, 1, max, f);
    fclose(f);
    return got;
}

int fake_host_count_entries(const char* dir_path) {
    char hp[1024];
    if(!host_of(dir_path, hp, sizeof(hp))) return -1;
    DIR* d = opendir(hp);
    if(!d) return -1;
    int n = 0;
    struct dirent* e;
    while((e = readdir(d)) != NULL) {
        if(strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        n++;
    }
    closedir(d);
    return n;
}

/* ---- Storage API -------------------------------------------------------- */

File* storage_file_alloc(Storage* storage) {
    (void)storage;
    return (File*)calloc(1, sizeof(File));
}

void storage_file_free(File* file) {
    if(!file) return;
    if(file->fp) fclose(file->fp);
    if(file->dp) closedir(file->dp);
    free(file);
}

bool storage_file_open(
    File* file,
    const char* path,
    FS_AccessMode access_mode,
    FS_OpenMode open_mode) {
    if(!file || file->fp || file->dp) return false;
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return false;
    struct stat st;
    bool exists = (stat(hp, &st) == 0);
    if(exists && S_ISDIR(st.st_mode)) return false;
    const char* mode = NULL;
    switch(open_mode) {
    case FSOM_OPEN_EXISTING:
        if(!(access_mode & FSAM_READ) && !(access_mode & FSAM_WRITE)) return false;
        if(!exists) return false;
        mode = (access_mode & FSAM_WRITE) ? "r+b" : "rb";
        break;
    case FSOM_OPEN_ALWAYS:
        mode = exists ? ((access_mode & FSAM_WRITE) ? "r+b" : "rb") : "w+b";
        break;
    case FSOM_OPEN_APPEND:
        if(!exists) return false;
        mode = "ab";
        break;
    case FSOM_CREATE_NEW:
        if(exists) return false;
        mode = "w+b";
        break;
    case FSOM_CREATE_ALWAYS:
        mode = "w+b";
        break;
    default:
        return false;
    }
    file->fp = fopen(hp, mode);
    if(!file->fp) return false;
    file->is_dir = false;
    file->am = access_mode;
    fmp_strlcpy(file->path, path, sizeof(file->path));
    return true;
}

bool storage_file_close(File* file) {
    if(!file) return false;
    if(file->fp) {
        fclose(file->fp);
        file->fp = NULL;
        return true;
    }
    if(file->dp) {
        closedir(file->dp);
        file->dp = NULL;
        return true;
    }
    return false;
}

bool storage_file_seek(File* file, uint32_t offset, bool from_start) {
    if(!file || !file->fp) return false;
    return fseek(file->fp, (long)offset, from_start ? SEEK_SET : SEEK_CUR) == 0;
}

uint64_t storage_file_tell(File* file) {
    if(!file || !file->fp) return 0;
    long p = ftell(file->fp);
    return p < 0 ? 0 : (uint64_t)p;
}

uint64_t storage_file_size(File* file) {
    if(!file || !file->fp) return 0;
    long cur = ftell(file->fp);
    if(fseek(file->fp, 0, SEEK_END) != 0) return 0;
    long end = ftell(file->fp);
    fseek(file->fp, cur, SEEK_SET);
    return end < 0 ? 0 : (uint64_t)end;
}

bool storage_file_sync(File* file) {
    if(!file || !file->fp) return false;
    fflush(file->fp);
    return true;
}

bool storage_file_eof(File* file) {
    if(!file || !file->fp) return true;
    return feof(file->fp) != 0;
}

static int64_t g_read_budget = -1;

void fake_storage_limit_reads(int64_t bytes) {
    g_read_budget = bytes;
}

size_t storage_file_read(File* file, void* buff, size_t bytes_to_read) {
    if(!file || !file->fp || !buff) return 0;
    size_t allow = bytes_to_read;
    if(g_read_budget >= 0) {
        allow = (int64_t)allow > g_read_budget ? (size_t)g_read_budget : allow;
        g_read_budget -= (int64_t)allow;
    }
    return allow ? fread(buff, 1, allow, file->fp) : 0;
}

size_t storage_file_write(File* file, const void* buff, size_t bytes_to_write) {
    if(!file || !file->fp) return 0;
    size_t allow = bytes_to_write;
    if(g_write_budget >= 0) {
        int64_t left = g_write_budget - g_written;
        if(left <= 0) {
            allow = 0;
        } else if((int64_t)allow > left) {
            allow = (size_t)left;
        }
    }
    size_t w = allow ? fwrite(buff, 1, allow, file->fp) : 0;
    g_written += (int64_t)w;
    return w;
}

bool storage_dir_open(File* file, const char* path) {
    if(!file || file->fp || file->dp) return false;
    char hp[1024];
    if(!host_of(path, hp, sizeof(hp))) return false;
    struct stat st;
    if(stat(hp, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    file->dp = opendir(hp);
    if(!file->dp) return false;
    file->is_dir = true;
    fmp_strlcpy(file->path, path, sizeof(file->path));
    return true;
}

bool storage_dir_close(File* file) {
    if(!file || !file->dp) return false;
    closedir(file->dp);
    file->dp = NULL;
    return true;
}

bool storage_dir_rewind(File* file) {
    if(!file || !file->dp) return false;
    rewinddir(file->dp);
    return true;
}

bool storage_dir_read(File* file, FileInfo* fileinfo, char* name, size_t name_length) {
    if(!file || !file->dp || !fileinfo || !name || name_length == 0) return false;
    struct dirent* e;
    while((e = readdir(file->dp)) != NULL) {
        if(strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        size_t n = strlen(e->d_name);
        if(n + 1 > name_length) continue;
        char full[1024];
        char hp[1024];
        if(!host_of(file->path, hp, sizeof(hp))) return false;
        snprintf(full, sizeof(full), "%s/%s", hp, e->d_name);
        struct stat st;
        if(stat(full, &st) != 0) continue;
        memset(fileinfo, 0, sizeof(*fileinfo));
        fileinfo->size = (uint64_t)st.st_size;
        fileinfo->flags = S_ISDIR(st.st_mode) ? FSF_DIRECTORY : 0;
        fileinfo->timestamp = (uint32_t)st.st_mtime;
        memcpy(name, e->d_name, n + 1);
        return true;
    }
    return false;
}

FS_Error storage_common_stat(Storage* storage, const char* path, FileInfo* fileinfo) {
    (void)storage;
    char hp[1024];
    if(!path || !host_of(path, hp, sizeof(hp))) return FSE_INVALID_PARAMETER;
    struct stat st;
    if(stat(hp, &st) != 0) return FSE_NOT_EXIST;
    if(fileinfo) {
        memset(fileinfo, 0, sizeof(*fileinfo));
        fileinfo->size = (uint64_t)st.st_size;
        fileinfo->flags = S_ISDIR(st.st_mode) ? FSF_DIRECTORY : 0;
        fileinfo->timestamp = (uint32_t)st.st_mtime;
    }
    return FSE_OK;
}

FS_Error storage_common_timestamp(Storage* storage, const char* path, uint32_t* timestamp) {
    (void)storage;
    char hp[1024];
    if(!path || !host_of(path, hp, sizeof(hp))) return FSE_INVALID_PARAMETER;
    struct stat st;
    if(stat(hp, &st) != 0) return FSE_NOT_EXIST;
    if(timestamp) *timestamp = (uint32_t)st.st_mtime;
    return FSE_OK;
}

FS_Error storage_common_mkdir(Storage* storage, const char* path) {
    (void)storage;
    char hp[1024];
    if(!path || !host_of(path, hp, sizeof(hp))) return FSE_INVALID_PARAMETER;
    struct stat st;
    if(stat(hp, &st) == 0) return FSE_EXIST;
    if(mkdir(hp, 0755) != 0) {
        if(errno == EEXIST) return FSE_EXIST;
        return FSE_NOT_EXIST;
    }
    return FSE_OK;
}

void storage_simply_mkdir(Storage* storage, const char* path) {
    char hp[1024];
    if(!path || !host_of(path, hp, sizeof(hp))) return;
    for(char* p = hp + strlen(g_root) + 1; *p; p++) {
        if(*p == '/') {
            *p = 0;
            mkdir(hp, 0755);
            *p = '/';
        }
    }
    mkdir(hp, 0755);
    (void)storage;
}

static int rm_recursive(const char* hp) {
    struct stat st;
    if(lstat(hp, &st) != 0) return -1;
    if(!S_ISDIR(st.st_mode)) return unlink(hp);
    DIR* d = opendir(hp);
    if(!d) return -1;
    struct dirent* e;
    while((e = readdir(d)) != NULL) {
        if(strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char child[1200];
        snprintf(child, sizeof(child), "%s/%s", hp, e->d_name);
        rm_recursive(child);
    }
    closedir(d);
    return rmdir(hp);
}

FS_Error storage_common_remove(Storage* storage, const char* path) {
    (void)storage;
    char hp[1024];
    if(!path || !host_of(path, hp, sizeof(hp))) return FSE_INVALID_PARAMETER;
    struct stat st;
    if(lstat(hp, &st) != 0) return FSE_NOT_EXIST;
    int r = S_ISDIR(st.st_mode) ? rmdir(hp) : unlink(hp);
    return r == 0 ? FSE_OK : FSE_INTERNAL;
}

void storage_simply_remove(Storage* storage, const char* path) {
    char hp[1024];
    if(!path || !host_of(path, hp, sizeof(hp))) return;
    struct stat st;
    if(lstat(hp, &st) != 0) return;
    if(S_ISDIR(st.st_mode)) {
        rmdir(hp);
    } else {
        unlink(hp);
    }
    (void)storage;
}

void storage_simply_remove_recursive(Storage* storage, const char* path) {
    char hp[1024];
    if(!path || !host_of(path, hp, sizeof(hp))) return;
    rm_recursive(hp);
    (void)storage;
}

static FS_Error fake_rename(const char* old_path, const char* new_path) {
    char ho[1024], hn[1024];
    if(!old_path || !new_path || !host_of(old_path, ho, sizeof(ho)) ||
       !host_of(new_path, hn, sizeof(hn))) {
        return FSE_INVALID_PARAMETER;
    }
    struct stat st;
    if(lstat(ho, &st) != 0) return FSE_NOT_EXIST;
    struct stat dt;
    if(lstat(hn, &dt) == 0) return FSE_EXIST; /* never silently overwrite */
    /* Renaming a directory over an (existing) destination is refused above. */
    if(rename(ho, hn) != 0) {
        if(errno == ENOENT) return FSE_NOT_EXIST;
        if(errno == EEXIST || errno == ENOTEMPTY) return FSE_EXIST;
        return FSE_INTERNAL;
    }
    return FSE_OK;
}

/* Mirrors the SDK: storage_common_rename() replaces an existing destination,
 * while storage_common_rename_safe() refuses with FSE_EXIST. */
FS_Error storage_common_rename(Storage* storage, const char* old_path, const char* new_path) {
    (void)storage;
    char ho[1024], hn[1024];
    if(!old_path || !new_path || !host_of(old_path, ho, sizeof(ho)) ||
       !host_of(new_path, hn, sizeof(hn))) {
        return FSE_INVALID_PARAMETER;
    }
    struct stat so, dn;
    if(lstat(ho, &so) != 0) return FSE_NOT_EXIST;
    if(lstat(hn, &dn) == 0) {
        if(S_ISDIR(so.st_mode) && !S_ISDIR(dn.st_mode)) return FSE_INVALID_NAME;
        if(S_ISDIR(so.st_mode) && strncmp(hn, ho, strlen(ho)) == 0 && hn[strlen(ho)] == '/')
            return FSE_INVALID_NAME;
        int r = S_ISDIR(dn.st_mode) ? rmdir(hn) : unlink(hn);
        if(r != 0) return FSE_INTERNAL;
    }
    if(rename(ho, hn) != 0) return FSE_INTERNAL;
    return FSE_OK;
}

FS_Error storage_common_rename_safe(Storage* storage, const char* old_path, const char* new_path) {
    (void)storage;
    return fake_rename(old_path, new_path);
}

FS_Error storage_common_fs_info(
    Storage* storage,
    const char* fs_path,
    uint64_t* total_space,
    uint64_t* free_space) {
    (void)storage;
    char hp[1024];
    if(!fs_path || !host_of(fs_path, hp, sizeof(hp))) return FSE_INVALID_PARAMETER;
    struct statvfs vfs;
    if(statvfs(hp, &vfs) != 0) return FSE_INTERNAL;
    if(total_space) *total_space = (uint64_t)vfs.f_blocks * (uint64_t)vfs.f_frsize;
    if(free_space) *free_space = (uint64_t)vfs.f_bavail * (uint64_t)vfs.f_frsize;
    return FSE_OK;
}
