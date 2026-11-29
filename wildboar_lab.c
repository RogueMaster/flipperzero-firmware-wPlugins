#include <furi.h>
#include <dialogs/dialogs.h>

int32_t wildboar_lab_app(void* p) {
    UNUSED(p);

    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* message = dialog_message_alloc();

    dialog_message_set_header(message, "WildBoar Lab", 64, 8, AlignCenter, AlignTop);

    dialog_message_set_text(message, "Born to explore!", 64, 30, AlignCenter, AlignTop);

    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(dialogs, message);

    dialog_message_free(message);
    furi_record_close(RECORD_DIALOGS);

    return 0;
}
