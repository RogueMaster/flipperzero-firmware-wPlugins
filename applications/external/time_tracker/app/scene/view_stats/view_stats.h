#ifndef VIEW_STATS_H
#define VIEW_STATS_H
#include "../../app.h"

void view_stats_view_init(App* app);
void scene_on_enter_view_stats(void* context);
void scene_on_exit_view_stats(void* context);
bool scene_on_event_view_stats(void* context, SceneManagerEvent event);
#endif // VIEW_STATS_H
