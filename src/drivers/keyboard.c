#include <keyboard.h>
#include <idt.h>
#include <io.h>
#include <log.h>

#define KBD_RING_SIZE 64

static key_event_t       g_ring[KBD_RING_SIZE];
static volatile uint32_t g_head = 0;
static volatile uint32_t g_tail = 0;

static volatile bool g_shift    = false;
static volatile bool g_ctrl     = false;
static volatile bool g_alt      = false;
static volatile bool g_capslock = false;
static volatile bool g_e0_ext   = false;

static const char g_keymap_normal[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=', '\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,  'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,  '\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' ', 0,
    0,0,0,0,0,0,0,0,0,0, /* F1..F10 */
    0, 0,
    0, 0, 0, '-',
    0, 0, 0, '+',
    0, 0, 0, 0, 0,
    0, 0, 0, 0, 0
};

static const char g_keymap_shift[128] = {
    0,  27, '!','@','#','$','%','^','&','*','(',')','_','+', '\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,  'A','S','D','F','G','H','J','K','L',':','"','~',
    0,  '|','Z','X','C','V','B','N','M','<','>','?', 0,
    '*', 0, ' ', 0,
    0,0,0,0,0,0,0,0,0,0,
    0, 0,
    0, 0, 0, '-',
    0, 0, 0, '+',
    0, 0, 0, 0, 0,
    0, 0, 0, 0, 0
};

static void kbd_push_event(uint8_t key, uint8_t scancode, bool pressed) {
    uint32_t next = (g_head + 1U) % KBD_RING_SIZE;
    if (next == g_tail) {
        /* Drop oldest event on overflow */
        g_tail = (g_tail + 1U) % KBD_RING_SIZE;
    }
    g_ring[g_head].key      = key;
    g_ring[g_head].scancode = scancode;
    g_ring[g_head].pressed  = pressed;
    g_ring[g_head].shift    = g_shift;
    g_ring[g_head].ctrl     = g_ctrl;
    g_ring[g_head].alt      = g_alt;
    g_head = next;
}

static void keyboard_irq_handler(regs_t *r) {
    (void)r;
    uint8_t status = inb(0x64);
    if ((status & 0x01) == 0) return;
    /* Ignore auxiliary PS/2 mouse bytes here */
    if (status & 0x20) return;

    uint8_t sc = inb(0x60);

    if (sc == 0xE0) {
        g_e0_ext = true;
        return;
    }

    bool released = (sc & 0x80U) != 0;
    uint8_t code  = sc & 0x7FU;

    if (g_e0_ext) {
        g_e0_ext = false;
        uint8_t vkey = KEY_NONE;
        switch (code) {
            case 0x1D: g_ctrl = !released; return;
            case 0x38: g_alt  = !released; return;
            case 0x1C: vkey = '\n';       break;
            case 0x35: vkey = '/';        break;
            case 0x48: vkey = KEY_UP;     break;
            case 0x50: vkey = KEY_DOWN;   break;
            case 0x4B: vkey = KEY_LEFT;   break;
            case 0x4D: vkey = KEY_RIGHT;  break;
            case 0x47: vkey = KEY_HOME;   break;
            case 0x4F: vkey = KEY_END;    break;
            case 0x49: vkey = KEY_PGUP;   break;
            case 0x51: vkey = KEY_PGDN;   break;
            case 0x52: vkey = KEY_INSERT; break;
            case 0x53: vkey = KEY_DELETE; break;
            case 0x5B:
            case 0x5C: vkey = KEY_SUPER;  break;
            default: break;
        }
        if (vkey != KEY_NONE) {
            kbd_push_event(vkey, code, !released);
        }
        return;
    }

    /* Modifier keys */
    if (code == 0x2A || code == 0x36) {
        g_shift = !released;
        return;
    }
    if (code == 0x1D) {
        g_ctrl = !released;
        return;
    }
    if (code == 0x38) {
        g_alt = !released;
        return;
    }
    if (code == 0x3A) {
        if (!released) g_capslock = !g_capslock;
        return;
    }

    /* Function keys F1..F12 */
    if (code >= 0x3B && code <= 0x44) {
        kbd_push_event((uint8_t)(KEY_F1 + (code - 0x3B)), code, !released);
        return;
    }
    if (code == 0x57) {
        kbd_push_event(KEY_F11, code, !released);
        return;
    }
    if (code == 0x58) {
        kbd_push_event(KEY_F12, code, !released);
        return;
    }

    /* Numpad navigation fallback */
    switch (code) {
        case 0x48: kbd_push_event(KEY_UP,     code, !released); return;
        case 0x50: kbd_push_event(KEY_DOWN,   code, !released); return;
        case 0x4B: kbd_push_event(KEY_LEFT,   code, !released); return;
        case 0x4D: kbd_push_event(KEY_RIGHT,  code, !released); return;
        case 0x47: kbd_push_event(KEY_HOME,   code, !released); return;
        case 0x4F: kbd_push_event(KEY_END,    code, !released); return;
        case 0x49: kbd_push_event(KEY_PGUP,   code, !released); return;
        case 0x51: kbd_push_event(KEY_PGDN,   code, !released); return;
        case 0x52: kbd_push_event(KEY_INSERT, code, !released); return;
        case 0x53: kbd_push_event(KEY_DELETE, code, !released); return;
        default: break;
    }

    char ch = g_shift ? g_keymap_shift[code] : g_keymap_normal[code];
    if (g_capslock) {
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - ('a' - 'A'));
        else if (ch >= 'A' && ch <= 'Z') ch = (char)(ch + ('a' - 'A'));
    }

    if (ch != 0) {
        kbd_push_event((uint8_t)ch, code, !released);
    }
}

void keyboard_init(void) {
    g_head = 0;
    g_tail = 0;
    /* Drain any pending 8042 output buffer bytes */
    int guard = 32;
    while ((inb(0x64) & 0x01) && guard-- > 0) {
        (void)inb(0x60);
    }
    irq_register_handler(1, keyboard_irq_handler);
    KLOG_OK("INPUT", "PS/2 Keyboard initialized on IRQ1");
}

bool keyboard_has_event(void) {
    return g_head != g_tail;
}

bool keyboard_poll(key_event_t *out) {
    if (g_head == g_tail) return false;
    if (out) {
        *out = g_ring[g_tail];
    }
    g_tail = (g_tail + 1U) % KBD_RING_SIZE;
    return true;
}

void keyboard_flush(void) {
    g_tail = g_head;
}

bool keyboard_ctrl_held(void) {
    return g_ctrl;
}

bool keyboard_shift_held(void) {
    return g_shift;
}

bool keyboard_alt_held(void) {
    return g_alt;
}
