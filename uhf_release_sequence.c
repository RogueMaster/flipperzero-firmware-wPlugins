#include "uhf_release_sequence.h"

void seader_uhf_release_sequence_run(const SeaderUhfReleaseSequence* sequence) {
    if(!sequence) return;

    if(sequence->plugin_active) {
        if(sequence->plugin_end) sequence->plugin_end(sequence->context);
        if(sequence->plugin_free) sequence->plugin_free(sequence->context);
    }
    if(sequence->manager_active && sequence->manager_unload) {
        sequence->manager_unload(sequence->context);
    }
}
