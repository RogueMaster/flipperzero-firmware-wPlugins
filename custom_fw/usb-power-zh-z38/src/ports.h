#pragma once

enum { PORT_OFF, PORT_ON };
extern u8 port_modes[2];
void set_port(u8 index, u8 mode);
extern u8 ir_frame[18];
extern u8 ir_size;
extern volatile u8 ir_pending;
void resume_advertising(void);
