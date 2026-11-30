#include <apps.h>
#include <vbe.h>
#include <fs.h>
#include <memory.h>
#include <string.h>
#include <log.h>

#define PAINT_W 420
#define PAINT_H 260

typedef enum paint_tool {
    PTOOL_PEN    = 0,
    PTOOL_LINE   = 1,
    PTOOL_RECT   = 2,
    PTOOL_BOX    = 3,
    PTOOL_CIRCLE = 4,
    PTOOL_FILL   = 5,
    PTOOL_ERASE  = 6,
    PTOOL_PICK   = 7
} paint_tool_t;

typedef struct paint_state {
    uint32_t    *canvas;
    paint_tool_t tool;
    int          brush_size;
    uint32_t     fg_color;
    bool         drawing_shape;
    int          start_x, start_y;
    int          prev_x,  prev_y;
    int          cur_x,   cur_y;
    bool         editing_path;
    char         filepath[FS_MAX_PATH];
    char         status[64];
} paint_state_t;

static const uint32_t g_palette[16] = {
    RGB(16,  20,  28),  RGB(255, 255, 255), RGB(140, 156, 178), RGB(68,  82,  104),
    RGB(238, 68,  76),  RGB(246, 148, 52),  RGB(252, 220, 72),  RGB(76,  218, 120),
    RGB(42,  198, 244), RGB(56,  126, 238), RGB(148, 88,  238), RGB(238, 96,  188),
    RGB(150, 96,  58),  RGB(255, 206, 172), RGB(24,  118, 108), RGB(196, 244, 255)
};

static const char *const g_tool_names[8] = {
    "Pen", "Line", "Rect", "Box", "Circ", "Fill", "Erase", "Pick"
};

static void canvas_put_brush(paint_state_t *st, int x, int y, uint32_t col, int r) {
    if (r <= 1) {
        if (x >= 0 && x < PAINT_W && y >= 0 && y < PAINT_H) {
            st->canvas[y * PAINT_W + x] = col;
        }
        return;
    }
    int rad = r / 2;
    int r2  = rad * rad;
    for (int dy = -rad; dy <= rad; dy++) {
        int py = y + dy;
        if (py < 0 || py >= PAINT_H) continue;
        for (int dx = -rad; dx <= rad; dx++) {
            int px = x + dx;
            if (px >= 0 && px < PAINT_W && (dx * dx + dy * dy <= r2)) {
                st->canvas[py * PAINT_W + px] = col;
            }
        }
    }
}

static void canvas_draw_line(paint_state_t *st, int x0, int y0, int x1, int y1, uint32_t col, int r) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = (y1 > y0) ? -(y1 - y0) : -(y0 - y1);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        canvas_put_brush(st, x0, y0, col, r);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void canvas_flood_fill(paint_state_t *st, int sx, int sy, uint32_t fill_col) {
    if (sx < 0 || sx >= PAINT_W || sy < 0 || sy >= PAINT_H) return;
    uint32_t target = st->canvas[sy * PAINT_W + sx];
    if (target == fill_col) return;

    uint32_t total = PAINT_W * PAINT_H;
    uint32_t *queue = (uint32_t *)kmalloc(total * sizeof(uint32_t));
    if (!queue) return;

    uint32_t qhead = 0, qtail = 0;
    st->canvas[sy * PAINT_W + sx] = fill_col;
    queue[qtail++] = (uint32_t)(sy * PAINT_W + sx);

    while (qhead < qtail) {
        uint32_t idx = queue[qhead++];
        int x = (int)(idx % PAINT_W);
        int y = (int)(idx / PAINT_W);

        if (x > 0 && st->canvas[y * PAINT_W + (x - 1)] == target) {
            st->canvas[y * PAINT_W + (x - 1)] = fill_col;
            queue[qtail++] = (uint32_t)(y * PAINT_W + (x - 1));
        }
        if (x + 1 < PAINT_W && st->canvas[y * PAINT_W + (x + 1)] == target) {
            st->canvas[y * PAINT_W + (x + 1)] = fill_col;
            queue[qtail++] = (uint32_t)(y * PAINT_W + (x + 1));
        }
        if (y > 0 && st->canvas[(y - 1) * PAINT_W + x] == target) {
            st->canvas[(y - 1) * PAINT_W + x] = fill_col;
            queue[qtail++] = (uint32_t)((y - 1) * PAINT_W + x);
        }
        if (y + 1 < PAINT_H && st->canvas[(y + 1) * PAINT_W + x] == target) {
            st->canvas[(y + 1) * PAINT_W + x] = fill_col;
            queue[qtail++] = (uint32_t)((y + 1) * PAINT_W + x);
        }
    }

    kfree(queue);
}

static void paint_save_gimg(paint_state_t *st) {
    size_t max_bytes = 8U + (size_t)PAINT_W * PAINT_H * 6U;
    uint8_t *rle = (uint8_t *)kmalloc(max_bytes);
    if (!rle) {
        strcpy(st->status, "Out of heap memory while saving");
        return;
    }

    rle[0] = 'G'; rle[1] = 'I'; rle[2] = 'M'; rle[3] = 'G';
    *(uint16_t *)(rle + 4) = PAINT_W;
    *(uint16_t *)(rle + 6) = PAINT_H;

    size_t pos = 8;
    uint32_t total = PAINT_W * PAINT_H;
    uint32_t i = 0;
    while (i < total) {
        uint32_t col = st->canvas[i];
        uint16_t run = 1;
        while (i + run < total && st->canvas[i + run] == col && run < 65535U) {
            run++;
        }
        *(uint16_t *)(rle + pos)     = run;
        *(uint32_t *)(rle + pos + 2) = col;
        pos += 6;
        i += run;
    }

    if (fs_write_file(st->filepath, rle, (uint32_t)pos)) {
        snprintf(st->status, sizeof(st->status), "Saved %u B -> %s", (uint32_t)pos, st->filepath);
        KLOG_OK("PAINT", "Saved artwork %s (%u bytes RLE32)", st->filepath, (uint32_t)pos);
    } else {
        strcpy(st->status, "Failed to save GIMG file");
    }
    kfree(rle);
}

static void paint_load_gimg(paint_state_t *st, const char *path) {
    if (!path || !*path) return;
    strncpy(st->filepath, path, sizeof(st->filepath) - 1);
    st->filepath[sizeof(st->filepath) - 1] = '\0';

    int idx = fs_resolve(path);
    const fs_node_t *n = fs_get_node(idx);
    if (!n || n->type != FS_NODE_FILE || n->size < 8 || memcmp(n->data, "GIMG", 4) != 0) {
        memset32(st->canvas, RGB(255, 255, 255), PAINT_W * PAINT_H);
        snprintf(st->status, sizeof(st->status), "Ready (%s)", st->filepath);
        return;
    }

    uint16_t w = *(const uint16_t *)(n->data + 4);
    uint16_t h = *(const uint16_t *)(n->data + 6);
    memset32(st->canvas, RGB(255, 255, 255), PAINT_W * PAINT_H);

    uint32_t total = (uint32_t)w * h;
    uint32_t pix = 0;
    uint32_t pos = 8;
    while (pos + 6 <= n->size && pix < total) {
        uint16_t run = *(const uint16_t *)(n->data + pos);
        uint32_t col = *(const uint32_t *)(n->data + pos + 2);
        pos += 6;
        for (uint16_t r = 0; r < run && pix < total; r++, pix++) {
            uint32_t x = pix % w;
            uint32_t y = pix / w;
            if (x < PAINT_W && y < PAINT_H) {
                st->canvas[y * PAINT_W + x] = col;
            }
        }
    }

    snprintf(st->status, sizeof(st->status), "Loaded %s (%ux%u)", path, w, h);
    KLOG_INFO("PAINT", "Opened artwork %s", path);
}

static void paint_draw(wm_window_t *win, int cx, int cy, int cw, int ch) {
    paint_state_t *st = (paint_state_t *)win->app_data;
    if (!st || !st->canvas) return;

    /* Top File Bar */
    vbe_fill_rect(cx, cy, cw, 32, RGB(28, 36, 52));
    vbe_draw_hline(cx, cy + 32, cw, RGB(52, 68, 92));

    ui_button(cx + 6,   cy + 4, 52, 24, "Load",  RGB(44, 58, 82),  RGB(235, 245, 255), -1, -1, false);
    ui_button(cx + 62,  cy + 4, 52, 24, "Save",  RGB(32, 128, 92), RGB(255, 255, 255), -1, -1, false);
    ui_button(cx + 118, cy + 4, 56, 24, "Clear", RGB(126, 48, 58), RGB(255, 240, 240), -1, -1, false);

    /* Brush sizes */
    ui_button(cx + 182, cy + 4, 30, 24, "1x", (st->brush_size == 1) ? RGB(36, 152, 212) : RGB(44, 58, 82), RGB(255,255,255), -1, -1, false);
    ui_button(cx + 216, cy + 4, 30, 24, "3x", (st->brush_size == 3) ? RGB(36, 152, 212) : RGB(44, 58, 82), RGB(255,255,255), -1, -1, false);
    ui_button(cx + 250, cy + 4, 30, 24, "6x", (st->brush_size == 6) ? RGB(36, 152, 212) : RGB(44, 58, 82), RGB(255,255,255), -1, -1, false);

    int px = cx + 288;
    int pw = cw - 296;
    if (pw > 50) {
        vbe_fill_rect(px, cy + 4, pw, 24, st->editing_path ? RGB(12, 22, 38) : RGB(18, 26, 40));
        vbe_draw_rect(px, cy + 4, pw, 24, st->editing_path ? RGB(56, 202, 248) : RGB(68, 86, 112));
        vbe_draw_text_clipped(px + 6, cy + 8, pw - 12, st->filepath, RGB(220, 238, 255));
    }

    /* Left Tool Strip */
    int body_y = cy + 33;
    int body_h = ch - 33 - 24;
    vbe_fill_rect(cx, body_y, 76, body_h, RGB(22, 30, 44));
    vbe_draw_vline(cx + 76, body_y, body_h, RGB(48, 64, 88));

    for (int t = 0; t < 8; t++) {
        uint32_t bg = ((int)st->tool == t) ? RGB(36, 156, 218) : RGB(38, 50, 72);
        ui_button(cx + 6, body_y + 6 + t * 28, 64, 24, g_tool_names[t], bg, RGB(245, 250, 255), -1, -1, false);
    }

    /* Active Color Swatch + 16-Color Palette along bottom of tool/canvas area */
    vbe_fill_rect(cx + 10, body_y + 236, 56, 24, st->fg_color);
    vbe_draw_rect(cx + 10, body_y + 236, 56, 24, RGB(240, 248, 255));

    /* Canvas Area */
    int can_x = cx + 86;
    int can_y = body_y + 8;
    vbe_draw_rect(can_x - 1, can_y - 1, PAINT_W + 2, PAINT_H + 2, RGB(90, 112, 140));
    vbe_blit_buffer(can_x, can_y, PAINT_W, PAINT_H, st->canvas);

    /* Live rubber-band preview while dragging Line / Rect / Box / Circle */
    if (st->drawing_shape) {
        int x0 = can_x + st->start_x;
        int y0 = can_y + st->start_y;
        int x1 = can_x + st->cur_x;
        int y1 = can_y + st->cur_y;
        if (st->tool == PTOOL_LINE) {
            vbe_draw_line(x0, y0, x1, y1, st->fg_color);
        } else if (st->tool == PTOOL_RECT || st->tool == PTOOL_BOX) {
            int rx = (x0 < x1) ? x0 : x1;
            int ry = (y0 < y1) ? y0 : y1;
            int rw = ((x0 < x1) ? (x1 - x0) : (x0 - x1)) + 1;
            int rh = ((y0 < y1) ? (y1 - y0) : (y0 - y1)) + 1;
            if (st->tool == PTOOL_BOX) vbe_fill_rect(rx, ry, rw, rh, st->fg_color);
            else vbe_draw_rect(rx, ry, rw, rh, st->fg_color);
        } else if (st->tool == PTOOL_CIRCLE) {
            int dx = x1 - x0, dy = y1 - y0;
            int r = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            vbe_draw_circle(x0, y0, r / 2, st->fg_color);
        }
    }

    /* 16-Color Palette Bar under canvas */
    int pal_y = can_y + PAINT_H + 8;
    for (int i = 0; i < 16; i++) {
        int sx = can_x + i * 26;
        vbe_fill_rect(sx, pal_y, 22, 20, g_palette[i]);
        vbe_draw_rect(sx, pal_y, 22, 20,
                      (st->fg_color == g_palette[i]) ? RGB(255, 255, 255) : RGB(60, 74, 96));
    }

    /* Status Bar */
    int sy = cy + ch - 24;
    vbe_fill_rect(cx, sy, cw, 24, RGB(24, 32, 46));
    vbe_draw_hline(cx, sy, cw, RGB(48, 64, 88));
    char sbar[112];
    snprintf(sbar, sizeof(sbar), "Tool: %s (%dpx)  |  Canvas: %dx%d  |  %s",
             g_tool_names[st->tool], st->brush_size, PAINT_W, PAINT_H, st->status);
    vbe_draw_text_clipped(cx + 8, sy + 4, cw - 16, sbar, RGB(172, 198, 225));
}

static void commit_shape(paint_state_t *st, int x1, int y1) {
    int x0 = st->start_x;
    int y0 = st->start_y;
    if (st->tool == PTOOL_LINE) {
        canvas_draw_line(st, x0, y0, x1, y1, st->fg_color, st->brush_size);
    } else if (st->tool == PTOOL_RECT || st->tool == PTOOL_BOX) {
        int rx0 = (x0 < x1) ? x0 : x1;
        int ry0 = (y0 < y1) ? y0 : y1;
        int rx1 = (x0 < x1) ? x1 : x0;
        int ry1 = (y0 < y1) ? y1 : y0;
        if (st->tool == PTOOL_BOX) {
            for (int y = ry0; y <= ry1; y++) {
                if (y < 0 || y >= PAINT_H) continue;
                for (int x = rx0; x <= rx1; x++) {
                    if (x >= 0 && x < PAINT_W) st->canvas[y * PAINT_W + x] = st->fg_color;
                }
            }
        } else {
            canvas_draw_line(st, rx0, ry0, rx1, ry0, st->fg_color, st->brush_size);
            canvas_draw_line(st, rx0, ry1, rx1, ry1, st->fg_color, st->brush_size);
            canvas_draw_line(st, rx0, ry0, rx0, ry1, st->fg_color, st->brush_size);
            canvas_draw_line(st, rx1, ry0, rx1, ry1, st->fg_color, st->brush_size);
        }
    } else if (st->tool == PTOOL_CIRCLE) {
        int dx = x1 - x0, dy = y1 - y0;
        int r = ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy)) / 2;
        int x = 0, y = r, d = 3 - 2 * r;
        while (y >= x) {
            canvas_put_brush(st, x0 + x, y0 + y, st->fg_color, st->brush_size);
            canvas_put_brush(st, x0 - x, y0 + y, st->fg_color, st->brush_size);
            canvas_put_brush(st, x0 + x, y0 - y, st->fg_color, st->brush_size);
            canvas_put_brush(st, x0 - x, y0 - y, st->fg_color, st->brush_size);
            canvas_put_brush(st, x0 + y, y0 + x, st->fg_color, st->brush_size);
            canvas_put_brush(st, x0 - y, y0 + x, st->fg_color, st->brush_size);
            canvas_put_brush(st, x0 + y, y0 - x, st->fg_color, st->brush_size);
            canvas_put_brush(st, x0 - y, y0 - x, st->fg_color, st->brush_size);
            x++;
            if (d > 0) { y--; d += 4 * (x - y) + 10; }
            else d += 4 * x + 6;
        }
    }
}

static void paint_mouse(wm_window_t *win, int lx, int ly, int cw, int ch, const mouse_state_t *ms) {
    (void)ch;
    paint_state_t *st = (paint_state_t *)win->app_data;
    if (!st) return;

    int can_x = 86;
    int can_y = 41;
    int px = lx - can_x;
    int py = ly - can_y;

    if (st->drawing_shape) {
        int cxp = (px < 0) ? 0 : (px >= PAINT_W ? PAINT_W - 1 : px);
        int cyp = (py < 0) ? 0 : (py >= PAINT_H ? PAINT_H - 1 : py);
        st->cur_x = cxp;
        st->cur_y = cyp;
        if (!ms->left_down || ms->left_released) {
            commit_shape(st, cxp, cyp);
            st->drawing_shape = false;
        }
        return;
    }

    if (ms->left_pressed) {
        /* Top toolbar */
        if (ly >= 4 && ly < 28) {
            st->editing_path = false;
            if (lx >= 6 && lx < 58)    { paint_load_gimg(st, st->filepath); return; }
            if (lx >= 62 && lx < 114)  { paint_save_gimg(st); return; }
            if (lx >= 118 && lx < 174) {
                memset32(st->canvas, RGB(255, 255, 255), PAINT_W * PAINT_H);
                strcpy(st->status, "Canvas cleared");
                return;
            }
            if (lx >= 182 && lx < 212) { st->brush_size = 1; return; }
            if (lx >= 216 && lx < 246) { st->brush_size = 3; return; }
            if (lx >= 250 && lx < 280) { st->brush_size = 6; return; }
            if (lx >= 288 && lx < cw - 8) {
                st->editing_path = true;
                strcpy(st->status, "Type .gimg path then click [Save] or [Load]");
                return;
            }
        }

        /* Tool buttons */
        if (lx >= 6 && lx < 70 && ly >= 39 && ly < 39 + 8 * 28) {
            st->editing_path = false;
            int idx = (ly - 39) / 28;
            if (idx >= 0 && idx < 8) st->tool = (paint_tool_t)idx;
            return;
        }

        /* Color palette */
        int pal_y = can_y + PAINT_H + 8;
        if (ly >= pal_y && ly < pal_y + 20 && lx >= can_x && lx < can_x + 16 * 26) {
            int cidx = (lx - can_x) / 26;
            if (cidx >= 0 && cidx < 16) st->fg_color = g_palette[cidx];
            return;
        }
    }

    /* Canvas interaction */
    if (px >= 0 && px < PAINT_W && py >= 0 && py < PAINT_H) {
        if (ms->left_pressed) {
            st->editing_path = false;
            st->prev_x = px;
            st->prev_y = py;
            if (st->tool == PTOOL_FILL) {
                canvas_flood_fill(st, px, py, st->fg_color);
            } else if (st->tool == PTOOL_PICK) {
                st->fg_color = st->canvas[py * PAINT_W + px];
                st->tool     = PTOOL_PEN;
            } else if (st->tool == PTOOL_LINE || st->tool == PTOOL_RECT ||
                       st->tool == PTOOL_BOX  || st->tool == PTOOL_CIRCLE) {
                st->drawing_shape = true;
                st->start_x = px;
                st->start_y = py;
                st->cur_x   = px;
                st->cur_y   = py;
            } else {
                uint32_t col = (st->tool == PTOOL_ERASE) ? RGB(255, 255, 255) : st->fg_color;
                int bsz      = (st->tool == PTOOL_ERASE) ? 8 : st->brush_size;
                canvas_put_brush(st, px, py, col, bsz);
            }
        } else if (ms->left_down && (st->tool == PTOOL_PEN || st->tool == PTOOL_ERASE)) {
            uint32_t col = (st->tool == PTOOL_ERASE) ? RGB(255, 255, 255) : st->fg_color;
            int bsz      = (st->tool == PTOOL_ERASE) ? 8 : st->brush_size;
            canvas_draw_line(st, st->prev_x, st->prev_y, px, py, col, bsz);
            st->prev_x = px;
            st->prev_y = py;
        }
    }
}

static void paint_key(wm_window_t *win, const key_event_t *ev) {
    paint_state_t *st = (paint_state_t *)win->app_data;
    if (!st || !ev->pressed) return;

    if (ev->ctrl && (ev->key == 's' || ev->key == 'S')) {
        st->editing_path = false;
        paint_save_gimg(st);
        return;
    }

    if (st->editing_path) {
        size_t plen = strlen(st->filepath);
        if (ev->key == '\n') {
            st->editing_path = false;
            paint_save_gimg(st);
        } else if (ev->key == 27) {
            st->editing_path = false;
        } else if (ev->key == '\b' && plen > 0) {
            st->filepath[plen - 1] = '\0';
        } else if (ev->key >= 0x20 && ev->key < 0x7F && plen + 1 < sizeof(st->filepath)) {
            st->filepath[plen]     = (char)ev->key;
            st->filepath[plen + 1] = '\0';
        }
    }
}

static void paint_close(wm_window_t *win) {
    paint_state_t *st = (paint_state_t *)win->app_data;
    if (st) {
        if (st->canvas) kfree(st->canvas);
        kfree(st);
        win->app_data = NULL;
    }
}

wm_window_t *app_paint_open(const char *filepath) {
    wm_window_t *existing = wm_find_by_app(APP_PAINT);
    if (existing) {
        wm_focus_window(existing);
        if (filepath && *filepath && existing->app_data) {
            paint_load_gimg((paint_state_t *)existing->app_data, filepath);
        }
        return existing;
    }

    paint_state_t *st = (paint_state_t *)kzalloc(sizeof(paint_state_t));
    if (!st) return NULL;

    st->canvas = (uint32_t *)kmalloc(PAINT_W * PAINT_H * sizeof(uint32_t));
    if (!st->canvas) {
        kfree(st);
        return NULL;
    }

    st->tool       = PTOOL_PEN;
    st->brush_size = 3;
    st->fg_color   = RGB(42, 198, 244);

    paint_load_gimg(st, (filepath && *filepath) ? filepath : "/pictures/geyser.gimg");

    return wm_create_window(APP_PAINT, "Paint",
                            160, 70, 530, 392, RGB(148, 88, 238),
                            paint_draw, paint_mouse, paint_key, paint_close, st);
}
