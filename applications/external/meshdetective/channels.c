#include "channels.h"

#define CHANNELS_PATH APP_DATA_PATH("channels.txt")

bool channels_has(const App* app, const char* name) {
    MeshChannel wanted;
    if(!mesh_channel_hashtag(name, &wanted)) return false;
    for(size_t i = 0; i < app->channel_count; i++)
        if(!strcmp(app->channels[i].name, wanted.name)) return true;
    return false;
}

bool channels_add(App* app, const char* name) {
    if(app->channel_count >= CHANNELS_MAX || channels_has(app, name)) return false;
    if(!mesh_channel_hashtag(name, &app->channels[app->channel_count])) return false;
    app->channel_count++;
    return true;
}

void channels_remove(App* app, size_t index) {
    if(index == 0 || index >= app->channel_count) return;
    app->channel_count--;
    memmove(
        &app->channels[index],
        &app->channels[index + 1],
        sizeof(MeshChannel) * (app->channel_count - index));
}

void channels_clean_typed(char* name) {
    for(char* c = name; *c; c++) {
        if(*c >= 'A' && *c <= 'Z') *c += 'a' - 'A';
        if(*c == '_' || *c == ' ') *c = '-';
    }
}

void channels_load(App* app, Storage* storage) {
    mesh_channel_public(&app->channels[0]);
    app->channel_count = 1;

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, CHANNELS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[MESH_CHANNEL_MAX + 1]; /* one spare, so that a name that is too long shows */
        size_t len = 0;
        char c;
        bool more;
        do {
            more = storage_file_read(file, &c, 1) == 1;
            if(more && c == '\r') continue;
            if(more && c != '\n') {
                if(len + 1 < sizeof(line)) line[len++] = c;
                continue;
            }
            line[len] = 0;
            channels_add(app, line);
            len = 0;
        } while(more);
    }
    storage_file_close(file);
    storage_file_free(file);
}

bool channels_save(const App* app, Storage* storage) {
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, CHANNELS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    for(size_t i = 1; ok && i < app->channel_count; i++) {
        size_t len = strlen(app->channels[i].name);
        ok = storage_file_write(file, app->channels[i].name, len) == len &&
             storage_file_write(file, "\n", 1) == 1;
    }
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}
