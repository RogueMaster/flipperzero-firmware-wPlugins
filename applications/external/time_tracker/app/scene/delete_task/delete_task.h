#ifndef DELETE_TASK_H
#define DELETE_TASK_H

#include <gui/scene_manager.h>

void scene_on_enter_delete_task(void* context);
bool scene_on_event_delete_task(void* context, SceneManagerEvent event);
void scene_on_exit_delete_task(void* context);

#endif // DELETE_TASK_H
