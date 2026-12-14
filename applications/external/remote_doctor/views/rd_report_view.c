#include "rd_report_view.h"

#include <furi.h>
#include <gui/elements.h>

#define LINE_LEFT         1
#define TITLE_Y           10
#define FIRST_LINE_Y      21
#define LINE_PITCH        9
#define LINES_WITH_BUTTON 4
#define LINES_NO_BUTTON   5
#define COUNT_RIGHT_X     122
#define SCROLLBAR_X       128
#define SCROLLBAR_Y       13
#define SCROLLBAR_HEIGHT  38

struct RdReportView {
    View* view;
    RdReportViewCallback callback;
    void* context;
};

typedef struct {
    RdReport report;
    uint8_t first_line; /* scroll position */
} RdReportViewModel;

static uint8_t visible_lines(const RdReport* report) {
    return report->has_verdict_button ? LINES_WITH_BUTTON : LINES_NO_BUTTON;
}

static uint8_t last_first_line(const RdReport* report) {
    const uint8_t visible = visible_lines(report);
    return report->line_count > visible ? report->line_count - visible : 0;
}

static void draw_lines(Canvas* canvas, const RdReportViewModel* model) {
    const RdReport* report = &model->report;
    const uint8_t visible = visible_lines(report);
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t row = 0; row < visible; row++) {
        const uint8_t index = model->first_line + row;
        if(index >= report->line_count) break;
        const int32_t y = FIRST_LINE_Y + row * LINE_PITCH;
        canvas_draw_str(canvas, LINE_LEFT, y, report->lines[index]);
        if(report->counts[index][0])
            canvas_draw_str_aligned(
                canvas, COUNT_RIGHT_X, y, AlignRight, AlignBottom, report->counts[index]);
    }
    if(report->line_count > visible)
        elements_scrollbar_pos(
            canvas,
            SCROLLBAR_X,
            SCROLLBAR_Y,
            SCROLLBAR_HEIGHT,
            model->first_line,
            last_first_line(report) + 1);
}

static void report_view_draw(Canvas* canvas, void* _model) {
    const RdReportViewModel* model = _model;
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, LINE_LEFT, TITLE_Y, model->report.title);
    draw_lines(canvas, model);
    if(model->report.has_verdict_button) elements_button_center(canvas, "Verdict");
}

static void scroll(RdReportView* report_view, int8_t step) {
    with_view_model(
        report_view->view,
        RdReportViewModel * model,
        {
            const uint8_t last = last_first_line(&model->report);
            if(step < 0 && model->first_line > 0) model->first_line--;
            if(step > 0 && model->first_line < last) model->first_line++;
        },
        true);
}

static bool report_view_input(InputEvent* event, void* context) {
    RdReportView* report_view = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    switch(event->key) {
    case InputKeyUp:
        scroll(report_view, -1);
        return true;
    case InputKeyDown:
        scroll(report_view, 1);
        return true;
    case InputKeyOk: {
        if(event->type != InputTypeShort) return true;
        bool has_button = false;
        with_view_model(
            report_view->view,
            RdReportViewModel * model,
            { has_button = model->report.has_verdict_button; },
            false);
        if(has_button) report_view->callback(RdEventOpenVerdict, report_view->context);
        return true;
    }
    default:
        return false;
    }
}

RdReportView* rd_report_view_alloc(RdReportViewCallback callback, void* context) {
    RdReportView* report_view = malloc(sizeof(RdReportView));
    report_view->callback = callback;
    report_view->context = context;
    report_view->view = view_alloc();
    view_allocate_model(report_view->view, ViewModelTypeLocking, sizeof(RdReportViewModel));
    view_set_context(report_view->view, report_view);
    view_set_draw_callback(report_view->view, report_view_draw);
    view_set_input_callback(report_view->view, report_view_input);
    return report_view;
}

void rd_report_view_free(RdReportView* report_view) {
    view_free(report_view->view);
    free(report_view);
}

View* rd_report_view_get_view(RdReportView* report_view) {
    return report_view->view;
}

void rd_report_view_set(RdReportView* report_view, const RdReport* report, bool keep_scroll) {
    with_view_model(
        report_view->view,
        RdReportViewModel * model,
        {
            model->report = *report;
            const uint8_t last = last_first_line(report);
            if(!keep_scroll || model->first_line > last) model->first_line = 0;
            if(keep_scroll && model->first_line > last) model->first_line = last;
        },
        true);
}
