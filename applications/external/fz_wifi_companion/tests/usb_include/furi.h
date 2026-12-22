#pragma once
unsigned test_critical_enter(void);
void test_critical_exit(unsigned previous);
#define FURI_CRITICAL_ENTER() unsigned previous_irq_state = test_critical_enter()
#define FURI_CRITICAL_EXIT()  test_critical_exit(previous_irq_state)
