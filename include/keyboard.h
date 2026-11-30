#ifndef GEYSEROS_KEYBOARD_H
#define GEYSEROS_KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>

/* Special virtual key codes (>= 0x80) */
#define KEY_NONE       0x00
#define KEY_UP         0x80
#define KEY_DOWN       0x81
#define KEY_LEFT       0x82
#define KEY_RIGHT      0x83
#define KEY_HOME       0x84
#define KEY_END        0x85
#define KEY_PGUP       0x86
#define KEY_PGDN       0x87
#define KEY_INSERT     0x88
#define KEY_DELETE     0x89
#define KEY_F1         0x91
#define KEY_F2         0x92
#define KEY_F3         0x93
#define KEY_F4         0x94
#define KEY_F5         0x95
#define KEY_F6         0x96
#define KEY_F7         0x97
#define KEY_F8         0x98
#define KEY_F9         0x99
#define KEY_F10        0x9A
#define KEY_F11        0x9B
#define KEY_F12        0x9C
#define KEY_SUPER      0x9D

typedef struct key_event {
    uint8_t key;       /* ASCII char (1..127) or KEY_* virtual key */
    uint8_t scancode;  /* Raw PS/2 scancode */
    bool    pressed;
    bool    shift;
    bool    ctrl;
    bool    alt;
} key_event_t;

void keyboard_init(void);
bool keyboard_poll(key_event_t *out);
bool keyboard_has_event(void);
void keyboard_flush(void);
bool keyboard_ctrl_held(void);
bool keyboard_shift_held(void);
bool keyboard_alt_held(void);

#endif /* GEYSEROS_KEYBOARD_H */
