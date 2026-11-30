#ifndef GEYSEROS_MOUSE_H
#define GEYSEROS_MOUSE_H

#include <stdbool.h>
#include <stdint.h>

#define MOUSE_LEFT   0x01
#define MOUSE_RIGHT  0x02
#define MOUSE_MIDDLE 0x04

typedef struct mouse_state {
    int      x;
    int      y;
    int      dx;
    int      dy;
    uint8_t  buttons;
    uint8_t  prev_buttons;
    bool     left_pressed;    /* Rising edge this frame */
    bool     left_released;   /* Falling edge this frame */
    bool     right_pressed;
    bool     left_down;
    bool     right_down;
    bool     moved;
} mouse_state_t;

void mouse_init(uint32_t screen_w, uint32_t screen_h);
void mouse_set_bounds(uint32_t screen_w, uint32_t screen_h);
void mouse_set_speed(int speed);
int  mouse_get_speed(void);
void mouse_poll_frame(mouse_state_t *out);

#endif /* GEYSEROS_MOUSE_H */
