#pragma once

#include "../../../metroflip_plugins.h"
#include "card_fields.h"

/* What the plugins for cards with a processor have in common. Such a card is read with commands
 * (ISO 7816-4), so a plugin is a list of the applications that it knows, each with the commands
 * that read its data and with a function that shows it.
 *
 * The commands are kept as text, together with what the card has answered. This is also the file in
 * which the card is saved, so a saved card is shown in the same way as one at the antenna. */

#define CHIP_ANSWER_SIZE 256

typedef enum {
    ChipStatusOk,
    ChipStatusRefused,
    ChipStatusLost, // no answer
} ChipStatus;

typedef struct ChipReader ChipReader;

// Send a command to the card, and keep it with its answer
ChipStatus chip_send(ChipReader* reader, const uint8_t* command, size_t size);

// The commands and answers of this application up to now
const char* chip_get_answers(const ChipReader* reader);

typedef struct ChipApplication ChipApplication;

/* Read an application. Refused if the card does not have it. Some cards accept any name, they do
 * not have it either when they refuse all of its commands, if it has some. */
ChipStatus chip_read(ChipReader* reader, const ChipApplication* application);

typedef struct {
    uint8_t command[5]; // class, instruction, P1, P2 and the length of the answer
    // 0 for a single command. Otherwise it reads the records of a file: P1 is counted from 1 up to
    // this number, or to the last record that the card has
    uint8_t records;
} ChipCommand;

struct ChipApplication {
    const char* title;
    const char* name; // for the card: any bytes
    uint8_t name_size;
    bool is_file; // the name is the number of its folder
    uint8_t commands_count;
    const ChipCommand* commands;
    // Instead of the commands: read an application that needs more than a list
    ChipStatus (*read)(ChipReader* reader);
    const ChipApplication* next; // the other part of its data is there, read it afterwards
    bool has_more; // the card can have some of the next ones in the list too
    // Add the pages of the card. The answers begin with this application. Returns false if it turns
    // out to be another card. Not there for an application that is only read for the saved file
    bool (*show)(View* view, const char* answers, const ChipApplication* application);
};

#define CHIP_NAME(text)     .name = text, .name_size = sizeof(text) - 1
#define CHIP_COMMANDS(list) .commands = list, .commands_count = COUNT_OF(list)

// Defined by the plugin: the applications to look for on a card. The last one is NULL
extern const ChipApplication* const chip_applications[];

/* Add the first page of an application. The first application gives the view its title, the page of
 * another one on the same card has the title in its header */
uint8_t chip_add_card_page(View* view, const char* title);

/* Find the answers of an application that the card has. They begin with the one to its name, and
 * end where the next application begins. Returns NULL if there are none */
const char* chip_find_application(const char* answers, const ChipApplication* application);

/* The answers for the next functions are those of one application.
 * Get what the card has answered to a command, filled up with zeros. The number is the one of the
 * record, or 0. Returns the size without the status, -1 if there is no answer or a refusal */
int chip_get_answer(
    const char* answers,
    const ChipCommand* command,
    uint8_t number,
    uint8_t data[CHIP_ANSWER_SIZE]);

// The same for any other command
int chip_find_answer(
    const char* answers,
    const uint8_t* command,
    size_t command_size,
    uint8_t data[CHIP_ANSWER_SIZE]);

// The same for the answer to the name of the application, which describes it
int chip_get_description(
    const char* answers,
    const ChipApplication* application,
    uint8_t data[CHIP_ANSWER_SIZE]);

/* Find an element of such a description by its tag of one or two bytes. Returns NULL if there is
 * none, or if it is shorter than size bytes */
const uint8_t*
    chip_find_element(const uint8_t* description, int length, uint16_t tag, size_t size);

// Get a date (YYYYMMDD), or a date and a time (YYYYMMDDhhmmss), from decimal digits. Returns false
// if it is none
bool chip_get_date(const uint8_t* digits, bool time, DateTime* date);

// Add such a date, nothing if it is none
void chip_add_date(View* view, uint8_t page, const char* label, const uint8_t* digits, bool time);
