#include "action_i.h"
#include "playlist_playback.h"

void action_qpl_tx(void* context, const FuriString* action_path, FuriString* error) {
    action_qpl_repeat_tx(context, action_path, error, 1, NULL, NULL, NULL);
}
