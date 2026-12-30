#include <furi.h> // Flipper Universal Registry Implementation = Core OS functionality
#include <gui/gui.h> // GUI system
#include <input/input.h> // Input handling (buttons)
#include <stdint.h> // Standard integer types
#include <stdlib.h> // Standard library functions
#include <gui/elements.h> // to access button drawing functions
#include <stdio.h>
#include <string.h>
#include <storage/storage.h>
#include <furi_hal_rtc.h> // for getting the current date
#include <math.h> // for sin, cos, tan, acos

#define TAG             "Astro" // Tag for logging purposes
#define MAX_CITIES      200
#define MAX_LINE_LENGTH 256

extern const Icon I_splash, I_icon_10x10, I_capital_10x10, I_Sunset_10x10, I_Sunrise_10x10,
    I_HourGlas_10x10;
extern const Icon I_ButtonDown_7x4, I_ButtonUp_7x4;

typedef enum {
    ScreenSplash,
    ScreenCities
} AppScreen;

typedef enum {
    MenuCountry,
    MenuCity
} AppMenu;

struct EuropeanCountry {
    char code[3];
    char name[32];
    char capital[32];
    int city_count;
};

static struct EuropeanCountry european_countries[] = {
    [0] = {.code = "AD", .name = "Andorra", .capital = "Andorra la Vella", .city_count = 0},
    [1] = {.code = "AL", .name = "Albania", .capital = "Tirana", .city_count = 0},
    [2] = {.code = "AM", .name = "Armenia", .capital = "Yerevan", .city_count = 0},
    [3] = {.code = "AT", .name = "Austria", .capital = "Vienna", .city_count = 0},
    [4] = {.code = "AZ", .name = "Azerbaijan", .capital = "Baku", .city_count = 0},
    [5] = {.code = "BA", .name = "Bosnia and Herzegovina", .capital = "Sarajevo", .city_count = 0},
    [6] = {.code = "BE", .name = "Belgium", .capital = "Brussels", .city_count = 0},
    [7] = {.code = "BG", .name = "Bulgaria", .capital = "Sofia", .city_count = 0},
    [8] = {.code = "BY", .name = "Belarus", .capital = "Minsk", .city_count = 0},
    [9] = {.code = "CH", .name = "Switzerland", .capital = "Bern", .city_count = 0},
    [10] = {.code = "CY", .name = "Cyprus", .capital = "Nicosia", .city_count = 0},
    [11] = {.code = "CZ", .name = "Czech Republic", .capital = "Prague", .city_count = 0},
    [12] = {.code = "DE", .name = "Germany", .capital = "Berlin", .city_count = 0},
    [13] = {.code = "DK", .name = "Denmark", .capital = "Copenhagen", .city_count = 0},
    [14] = {.code = "EE", .name = "Estonia", .capital = "Tallinn", .city_count = 0},
    [15] = {.code = "ES", .name = "Spain", .capital = "Madrid", .city_count = 0},
    [16] = {.code = "FI", .name = "Finland", .capital = "Helsinki", .city_count = 0},
    [17] = {.code = "FR", .name = "France", .capital = "Paris", .city_count = 0},
    [18] = {.code = "GB", .name = "United Kingdom", .capital = "London", .city_count = 0},
    [19] = {.code = "GE", .name = "Georgia", .capital = "Tbilisi", .city_count = 0},
    [20] = {.code = "GR", .name = "Greece", .capital = "Athens", .city_count = 0},
    [21] = {.code = "HR", .name = "Croatia", .capital = "Zagreb", .city_count = 0},
    [22] = {.code = "HU", .name = "Hungary", .capital = "Budapest", .city_count = 0},
    [23] = {.code = "IE", .name = "Ireland", .capital = "Dublin", .city_count = 0},
    [24] = {.code = "IS", .name = "Iceland", .capital = "Reykjavik", .city_count = 0},
    [25] = {.code = "IT", .name = "Italy", .capital = "Rome", .city_count = 0},
    [26] = {.code = "LI", .name = "Liechtenstein", .capital = "Vaduz", .city_count = 0},
    [27] = {.code = "LT", .name = "Lithuania", .capital = "Vilnius", .city_count = 0},
    [28] = {.code = "LU", .name = "Luxembourg", .capital = "Luxembourg City", .city_count = 0},
    [29] = {.code = "LV", .name = "Latvia", .capital = "Riga", .city_count = 0},
    [30] = {.code = "MC", .name = "Monaco", .capital = "Monaco", .city_count = 0},
    [31] = {.code = "MD", .name = "Moldova", .capital = "Chisinau", .city_count = 0},
    [32] = {.code = "ME", .name = "Montenegro", .capital = "Podgorica", .city_count = 0},
    [33] = {.code = "MK", .name = "North Macedonia", .capital = "Skopje", .city_count = 0},
    [34] = {.code = "MT", .name = "Malta", .capital = "Valletta", .city_count = 0},
    [35] = {.code = "NL", .name = "Netherlands", .capital = "Amsterdam", .city_count = 0},
    [36] = {.code = "NO", .name = "Norway", .capital = "Oslo", .city_count = 0},
    [37] = {.code = "PL", .name = "Poland", .capital = "Warsaw", .city_count = 0},
    [38] = {.code = "PT", .name = "Portugal", .capital = "Lisbon", .city_count = 0},
    [39] = {.code = "RO", .name = "Romania", .capital = "Bucharest", .city_count = 0},
    [40] = {.code = "RS", .name = "Serbia", .capital = "Belgrade", .city_count = 0},
    [41] = {.code = "SE", .name = "Sweden", .capital = "Stockholm", .city_count = 0},
    [42] = {.code = "SI", .name = "Slovenia", .capital = "Ljubljana", .city_count = 0},
    [43] = {.code = "SK", .name = "Slovakia", .capital = "Bratislava", .city_count = 0},
    [44] = {.code = "SM", .name = "San Marino", .capital = "San Marino", .city_count = 0},
    [45] = {.code = "UA", .name = "Ukraine", .capital = "Kyiv", .city_count = 0},
    [46] = {.code = "VA", .name = "Vatican City", .capital = "Vatican City", .city_count = 0}};

// Number of countries in the array
const int country_count = sizeof(european_countries) / sizeof(european_countries[0]);

// City structure
typedef struct {
    char country_code[3];
    double utc_shift;
    char name[32];
    double longitude;
    double latitude;
    int elevation_m;
    uint8_t is_capital;
} City;

// Global city storage
static City cities[MAX_CITIES];
static int city_count = 0;
static int filtered_city_count = 0;
static int filtered_city_indices[MAX_CITIES];

// Main application structure
typedef struct {
    FuriMessageQueue* input_queue; // Queue for handling input events
    ViewPort* view_port; // ViewPort for rendering UI
    Gui* gui; // GUI instance
    uint8_t current_screen; // 0 = first screen, 1 = second screen
    int current_menu;
    int selected_country;
    int selected_city; // city ID from CSV file
    bool csv_loaded; // Status indicator
} AppState;

// =============================================================================
// HELPER FUNCTIONS
// =============================================================================
static double parse_float(const char* str) {
    double result = 0.0;
    double sign = 1.0;
    double decimal = 0.0;
    int decimal_places = 0;
    bool past_decimal = false;

    if(*str == '-') {
        sign = -1.0;
        str++;
    } else if(*str == '+') {
        str++;
    }

    while(*str) {
        if(*str >= '0' && *str <= '9') {
            if(past_decimal) {
                decimal = decimal * 10.0L + (double)(*str - '0');
                decimal_places++;
            } else {
                result = result * 10.0L + (double)(*str - '0');
            }
        } else if(*str == '.') {
            past_decimal = true;
        }
        str++;
    }

    while(decimal_places > 0) {
        decimal = decimal / 10.0L;
        decimal_places--;
    }

    return sign * (result + decimal);
}

// Manual string to int conversion
static int parse_int(const char* str) {
    int result = 0;
    int sign = 1;

    if(*str == '-') {
        sign = -1;
        str++;
    } else if(*str == '+') {
        str++;
    }

    while(*str >= '0' && *str <= '9') {
        result = result * 10 + (*str - '0');
        str++;
    }

    return sign * result;
}

// Manual CSV field extraction
static char* get_next_field(char** str_ptr) {
    if(!*str_ptr || **str_ptr == '\0' || **str_ptr == '\n' || **str_ptr == '\r') {
        return NULL;
    }

    char* start = *str_ptr;
    char* end = start;

    // Find next comma or end of line
    while(*end && *end != ',' && *end != '\n' && *end != '\r') {
        end++;
    }

    // Null-terminate this field
    if(*end == ',') {
        *end = '\0';
        *str_ptr = end + 1;
    } else {
        *end = '\0';
        *str_ptr = end;
    }

    return start;
}

// Load cities from file
bool load_cities_from_csv(const char* filepath) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);

    if(!storage_file_open(file, filepath, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FURI_LOG_E(TAG, "Failed to open file");
        storage_file_free(file);
        furi_record_close(RECORD_STORAGE);
        return false;
    }

    char line[MAX_LINE_LENGTH];
    int line_pos = 0;
    city_count = 0;
    bool first_line = true;
    char byte;

    while(storage_file_read(file, &byte, 1) == 1 && city_count < MAX_CITIES) {
        if(byte == '\n' || byte == '\r') {
            if(line_pos == 0) continue; // Skip empty lines

            line[line_pos] = '\0'; // Null terminate

            // Skip header line
            if(first_line) {
                first_line = false;
                line_pos = 0;
                continue;
            }

            // Parse this line
            char* line_ptr = line;
            char* field;
            int field_num = 0;

            while((field = get_next_field(&line_ptr)) != NULL && field_num < 9) {
                switch(field_num) {
                case 0: // Country code
                    strncpy(cities[city_count].country_code, field, 2);
                    cities[city_count].country_code[2] = '\0';
                    break;
                case 1: // UTC shift
                    cities[city_count].utc_shift = parse_float(field);
                    break;
                case 2: // City name
                    strncpy(cities[city_count].name, field, 31);
                    cities[city_count].name[31] = '\0';
                    break;
                case 3: // Longitude
                    cities[city_count].longitude = parse_float(field);
                    break;
                case 4: // Latitude
                    cities[city_count].latitude = parse_float(field);
                    break;
                case 5: // Elevation
                    cities[city_count].elevation_m = parse_int(field);
                    break;
                case 8: // Capital Boolean flag
                    cities[city_count].is_capital = (field[0] == 'Y' || field[0] == 'y');
                    break;
                }
                field_num++;
            }

            if(field_num > 0) {
                city_count++;
            }

            line_pos = 0; // Reset for next line
        } else if(line_pos < MAX_LINE_LENGTH - 1) {
            line[line_pos++] = byte;
        }
    }

    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    FURI_LOG_I(TAG, "Loaded %d cities", city_count);
    return city_count > 0;
}

// Count cities for each country
void count_cities_per_country(void) {
    for(int i = 0; i < city_count; i++) {
        for(int j = 0; j < country_count; j++) { // loop overt the internal array
            if(strcmp(cities[i].country_code, european_countries[j].code) == 0) {
                european_countries[j].city_count++;
                break;
            }
        }
    }
}

// Filter cities by selected country
void filter_cities_by_country(AppState* state) {
    filtered_city_count = 0;
    const char* country_code = european_countries[state->selected_country].code;

    for(int i = 0; i < city_count; i++) {
        if(strcmp(cities[i].country_code, country_code) == 0) {
            filtered_city_indices[filtered_city_count++] = i;
        }
    }

    // Reset selected city if out of range
    if(state->selected_city >= filtered_city_count) {
        state->selected_city = 0;
    }
}

static City* get_current_city(AppState* state) {
    if(filtered_city_count == 0) return NULL;
    return &cities[filtered_city_indices[state->selected_city]];
}

// Calculates sunrise/sunset times for given date and location
void calculate_sun_times(
    int year,
    int month,
    int day,
    double lat,
    double lon,
    int* sunrise_h,
    int* sunrise_m,
    int* sunset_h,
    int* sunset_m) {
    int n = (month <= 2) ? (month + 12) : month;
    int y = (month <= 2) ? (year - 1) : year;
    int day_of_year =
        (int)(275 * n / 9.0) - ((n + 9) / 12) * ((1 + ((y - 4 * (y / 4) + 2) / 3))) - 30 + day;

    double lat_rad = (double)lat * 0.0174532925L;
    double solar_decl = 0.4095L * sin(0.016906L * ((double)day_of_year - 80.086L));
    double hour_angle = acos(-tan(lat_rad) * tan(solar_decl));
    double solar_noon = 12.0L - ((double)lon / 15.0L);

    double sunrise_time = solar_noon - ((double)hour_angle * 3.81971863L);
    double sunset_time = solar_noon + ((double)hour_angle * 3.81971863L);

    *sunrise_h = (int)sunrise_time;
    *sunrise_m = (int)((sunrise_time - (double)*sunrise_h) * 60.0L);
    *sunset_h = (int)sunset_time;
    *sunset_m = (int)((sunset_time - (double)*sunset_h) * 60.0L);
}

// =============================================================================
// SCREEN DRAWING FUNCTIONS
// =============================================================================
static void draw_splash_screen(Canvas* canvas) {
    canvas_draw_icon(canvas, 1, 1, &I_splash); // 51 is a pixel above the buttons
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 1, 1, AlignLeft, AlignTop, "Sun data");
    canvas_draw_str_aligned(canvas, 1, 10, AlignLeft, AlignTop, "for your");
    canvas_draw_str_aligned(canvas, 1, 20, AlignLeft, AlignTop, "city");
    canvas_draw_str_aligned(canvas, 88, 56, AlignLeft, AlignTop, "f418.eu");

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 1, 49, AlignLeft, AlignTop, "Hold 'back'");
    canvas_draw_str_aligned(canvas, 1, 57, AlignLeft, AlignTop, "to exit.");
    canvas_draw_str_aligned(canvas, 110, 1, AlignLeft, AlignTop, "v0.4");

    // Draw button hints at bottom using elements library
    elements_button_center(canvas, "OK"); // for the OK button
}

static void draw_cities_screen(Canvas* canvas, AppState* state, DateTime* datetime) {
    char buffer[64]; // buffer for string concatination

    canvas_draw_icon(canvas, 1, -1, &I_icon_10x10);
    // Title
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 13, 1, AlignLeft, AlignTop, "City data");
    // CSV load status indicator
    if(!state->csv_loaded) {
        canvas_draw_str_aligned(canvas, 126, 55, AlignRight, AlignTop, "Error: No CSV!");
    }
    canvas_set_font(canvas, FontSecondary);
    // Display current date
    snprintf(
        buffer, sizeof(buffer), "%04d-%02d-%02d", datetime->year, datetime->month, datetime->day);
    canvas_draw_str_aligned(canvas, 60, 2, AlignLeft, AlignTop, buffer);

    // Country chooser
    canvas_draw_frame(canvas, 1, 11, 26, 12);
    canvas_draw_str_aligned(
        canvas, 4, 13, AlignLeft, AlignTop, european_countries[state->selected_country].code);
    // City chooser
    canvas_draw_frame(canvas, 28, 11, 100, 12);
    City* city = get_current_city(state);
    if(city) {
        canvas_draw_str_aligned(canvas, 30, 13, AlignLeft, AlignTop, city->name);
        if(city->is_capital) { // Draw capital indicator if applicable
            canvas_draw_icon(canvas, 118, 1, &I_capital_10x10);
        }
        // Display latitude and longitude
        snprintf(
            buffer,
            sizeof(buffer),
            "Lat:%.2f%c Lon:%.2f%c",
            fabs(city->latitude),
            (city->latitude >= 0 ? 'N' : 'S'),
            fabs(city->longitude),
            (city->longitude >= 0 ? 'E' : 'W'));
        canvas_draw_str_aligned(canvas, 1, 24, AlignLeft, AlignTop, buffer);
        // Display elevation and time zone
        snprintf(
            buffer, sizeof(buffer), "Elev: %dm UTC %+.1fh", city->elevation_m, city->utc_shift);
        canvas_draw_str_aligned(canvas, 1, 33, AlignLeft, AlignTop, buffer);

        // Calculate sun times
        int sunrise_h, sunrise_m, sunset_h, sunset_m;
        calculate_sun_times(
            datetime->year,
            datetime->month,
            datetime->day,
            city->latitude,
            city->longitude,
            &sunrise_h,
            &sunrise_m,
            &sunset_h,
            &sunset_m);

        // Calculate day length
        int day_minutes = (sunset_h * 60 + sunset_m) - (sunrise_h * 60 + sunrise_m);
        int day_h = day_minutes / 60;
        int day_m = day_minutes % 60;

        // Sunset and sunrise output
        canvas_draw_icon(canvas, 1, 41, &I_Sunrise_10x10);
        snprintf(buffer, sizeof(buffer), "%02d:%02d", sunrise_h, sunrise_m);
        canvas_draw_str_aligned(canvas, 13, 43, AlignLeft, AlignTop, buffer);

        canvas_draw_icon(canvas, 45, 41, &I_Sunset_10x10);
        snprintf(buffer, sizeof(buffer), "%02d:%02d", sunset_h, sunset_m);
        canvas_draw_str_aligned(canvas, 57, 43, AlignLeft, AlignTop, buffer);

        canvas_draw_icon(canvas, 89, 41, &I_HourGlas_10x10);
        snprintf(buffer, sizeof(buffer), "%02d:%02d", day_h, day_m);
        canvas_draw_str_aligned(canvas, 101, 43, AlignLeft, AlignTop, buffer);
    }
    // Navigation arrows for the country and city chooser
    switch(state->current_menu) {
    case MenuCountry:
        if(state->selected_country > 0) {
            canvas_draw_icon(canvas, 18, 12, &I_ButtonUp_7x4);
        }
        if(state->selected_country < country_count - 1) {
            canvas_draw_icon(canvas, 18, 17, &I_ButtonDown_7x4);
        }
        break;
    case MenuCity:
        canvas_draw_icon(canvas, 119, 12, &I_ButtonUp_7x4);
        canvas_draw_icon(canvas, 119, 17, &I_ButtonDown_7x4);
        break;
    }

    // Draw navigation hints at bottom
    if(state->current_menu == MenuCountry) {
        // Only show "City" hint if there's more than one city to choose from
        if(european_countries[state->selected_country].city_count > 1) {
            elements_button_right(canvas, "City");
        }
    } else { // MenuCity
        elements_button_left(canvas, "Country");
    }
    // Verbose area
    // snprintf(buffer, sizeof(buffer), "Cntry %i [%i cities]. City %i/%i", state -> selected_country, european_countries[state -> selected_country].city_count,state->selected_city, filtered_city_indices[state->selected_city]);
    // canvas_draw_str_aligned(canvas, 1, 53, AlignLeft, AlignTop, buffer);
}

// =============================================================================
// MAIN CALLBACK - called whenever the screen needs to be redrawn
// =============================================================================
void draw_callback(Canvas* canvas, void* context) {
    AppState* state = context; // Get app context to check current screen

    // Clear the canvas and set drawing color to black
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    // Get current time
    DateTime datetime;
    furi_hal_rtc_get_datetime(&datetime);

    switch(state->current_screen) {
    case ScreenSplash: // Splash screen ===================================
        // ================================================================
        draw_splash_screen(canvas);
        break;
    case ScreenCities: // City chooser ======================================
        // ==================================================================
        draw_cities_screen(canvas, state, &datetime);
        break;
    }
}

void input_callback(InputEvent* event, void* context) {
    AppState* app = context;
    // Put the input event into the message queue for processing
    // Timeout of 0 means non-blocking
    furi_message_queue_put(app->input_queue, event, 0);
}

// =============================================================================
// MAIN APPLICATION
// =============================================================================
int32_t astro_main(void* p) {
    UNUSED(p);

    AppState app; // Application state struct
    app.current_screen = ScreenSplash; // Start on splash screen
    app.current_menu = MenuCountry; // Start on menu chooser
    app.selected_country = 0;
    app.selected_city = 0;

    // Allocate resources for rendering and
    app.view_port = view_port_alloc(); // for rendering
    app.input_queue = furi_message_queue_alloc(1, sizeof(InputEvent)); // Only one element in queue
    // Callbacks
    view_port_draw_callback_set(app.view_port, draw_callback, &app);
    view_port_input_callback_set(app.view_port, input_callback, &app);
    // Initialize GUI
    app.gui = furi_record_open("gui");
    gui_add_view_port(app.gui, app.view_port, GuiLayerFullscreen);
    // Load cities from CSV
    app.csv_loaded = load_cities_from_csv(APP_DATA_PATH("european_cities.txt"));
    count_cities_per_country(); // Update internal country array with counts
    while(app.selected_country < country_count &&
          european_countries[app.selected_country].city_count == 0) {
        app.selected_country++;
    }

    FURI_LOG_I(TAG, "CSV loaded: %d, City count: %d", app.csv_loaded, city_count);
    if(city_count > 0) {
        FURI_LOG_I(TAG, "First city: code='%s' name='%s'", cities[0].country_code, cities[0].name);
    }
    filter_cities_by_country(&app);
    FURI_LOG_I(TAG, "After filter: %d cities", filtered_city_count);

    // Input handling
    InputEvent input;
    uint8_t exit_loop = 0; // Flag to exit main loop

    FURI_LOG_I(TAG, "Start the main loop.");
    while(1) {
        furi_check(
            furi_message_queue_get(app.input_queue, &input, FuriWaitForever) == FuriStatusOk);

        // Handle button presses and holds based on selected screen
        switch(input.key) {
        case InputKeyUp:
            if((input.type == InputTypePress) && (app.current_screen == ScreenCities)) {
                if(app.current_menu == MenuCountry && app.selected_country > 0) {
                    app.selected_country--;
                    while(app.selected_country > 0 &&
                          european_countries[app.selected_country].city_count == 0) {
                        app.selected_country--;
                    }
                    // If we ended up at index 0 with no cities, go back to where we started
                    if(european_countries[app.selected_country].city_count == 0) {
                        app.selected_country++;
                        while(app.selected_country < country_count &&
                              european_countries[app.selected_country].city_count == 0) {
                            app.selected_country++;
                        }
                    }
                    filter_cities_by_country(&app);
                } else if(app.current_menu == MenuCity && app.selected_city > 0) {
                    app.selected_city--;
                }
            }
            break;
        case InputKeyDown:
            if((input.type == InputTypePress) && (app.current_screen == ScreenCities)) {
                if(app.current_menu == MenuCountry && app.selected_country < country_count - 1) {
                    app.selected_country++;
                    while(app.selected_country < country_count - 1 &&
                          european_countries[app.selected_country].city_count == 0) {
                        app.selected_country++;
                    }
                    // If we ended up at the last index with no cities, stay where we were
                    if(european_countries[app.selected_country].city_count == 0) {
                        app.selected_country--;
                        while(app.selected_country > 0 &&
                              european_countries[app.selected_country].city_count == 0) {
                            app.selected_country--;
                        }
                    }
                    filter_cities_by_country(&app);
                } else if(app.current_menu == MenuCity && app.selected_city < filtered_city_count - 1) {
                    app.selected_city++;
                }
            }
            break;
        case InputKeyLeft:
        case InputKeyRight:
            if((input.type == InputTypePress) && (app.current_screen == ScreenCities)) {
                if(app.current_menu == MenuCountry) {
                    // Only switch to city menu if there's more than one city
                    if(european_countries[app.selected_country].city_count > 1) {
                        app.current_menu = MenuCity;
                    }
                } else {
                    app.current_menu = MenuCountry;
                }
            }
            break;
        case InputKeyOk:
            if(input.type == InputTypePress) {
                switch(app.current_screen) {
                case ScreenSplash:
                    app.current_screen = ScreenCities;
                    break;
                }
                break;
            }
            break;
        case InputKeyBack:
        default:
            if(input.type == InputTypeLong) {
                exit_loop = 1; // Exit app after long press
            }
            break;
        }
        // Exit main app loop if exit flag is set
        if(exit_loop) break;
        // Trigger screen redraw
        view_port_update(app.view_port);
    }

    // Cleanup: Free all allocated resources
    view_port_enabled_set(app.view_port, false);
    gui_remove_view_port(app.gui, app.view_port);
    furi_record_close("gui");
    view_port_free(app.view_port);

    return 0;
}
