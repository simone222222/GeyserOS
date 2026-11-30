#include <gysh.h>
#include <string.h>
#include <fs.h>
#include <memory.h>
#include <timer.h>
#include <cpu.h>
#include <pci.h>
#include <vbe.h>
#include <log.h>
#include <idt.h>
#include <wm.h>
#include <apps.h>
#include <emergency.h>

static const char *const g_builtin_cmds[] = {
    "help", "gyfetch", "uname", "ver", "ls", "cd", "pwd", "cat",
    "touch", "mkdir", "write", "append", "rm", "cp", "mv", "stat",
    "fsck", "echo", "clear", "history", "env", "export", "unset",
    "date", "uptime", "mem", "free", "cpuinfo", "lspci", "vbeinfo",
    "ps", "dmesg", "log", "open", "emergency", "gui", "desktop",
    "resume", "panic", "reboot", "shutdown", "poweroff", NULL
};

static void sh_print(gysh_session_t *sh, gysh_color_t col, const char *s) {
    if (sh && sh->out_fn && s) {
        sh->out_fn(sh->userdata, s, col);
    }
}

static void sh_printf(gysh_session_t *sh, gysh_color_t col, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    sh_print(sh, col, buf);
}

static void sh_make_abs_path(const gysh_session_t *sh, const char *arg, char *out, size_t out_sz) {
    if (!arg || !*arg) {
        fs_build_path(sh->cwd_idx, out, out_sz);
        return;
    }
    if (arg[0] == '/') {
        /* Try resolving first to normalize '.' and '..' if it exists */
        int idx = fs_resolve(arg);
        if (idx >= 0) {
            fs_build_path(idx, out, out_sz);
        } else {
            strncpy(out, arg, out_sz - 1);
            out[out_sz - 1] = '\0';
        }
        return;
    }

    int idx = fs_resolve_from(sh->cwd_idx, arg);
    if (idx >= 0) {
        fs_build_path(idx, out, out_sz);
        return;
    }

    char cwd[FS_MAX_PATH];
    fs_build_path(sh->cwd_idx, cwd, sizeof(cwd));
    if (strcmp(cwd, "/") == 0) {
        snprintf(out, out_sz, "/%s", arg);
    } else {
        snprintf(out, out_sz, "%s/%s", cwd, arg);
    }
}

const char *gysh_getenv(const gysh_session_t *sh, const char *key) {
    if (!sh || !key) return NULL;
    for (int i = 0; i < GYSH_ENV_MAX; i++) {
        if (sh->env[i].used && strcmp(sh->env[i].key, key) == 0) {
            return sh->env[i].val;
        }
    }
    return NULL;
}

bool gysh_setenv(gysh_session_t *sh, const char *key, const char *val) {
    if (!sh || !key || !*key) return false;
    for (int i = 0; i < GYSH_ENV_MAX; i++) {
        if (sh->env[i].used && strcmp(sh->env[i].key, key) == 0) {
            strncpy(sh->env[i].val, val ? val : "", sizeof(sh->env[i].val) - 1);
            sh->env[i].val[sizeof(sh->env[i].val) - 1] = '\0';
            return true;
        }
    }
    for (int i = 0; i < GYSH_ENV_MAX; i++) {
        if (!sh->env[i].used) {
            sh->env[i].used = true;
            strncpy(sh->env[i].key, key, sizeof(sh->env[i].key) - 1);
            sh->env[i].key[sizeof(sh->env[i].key) - 1] = '\0';
            strncpy(sh->env[i].val, val ? val : "", sizeof(sh->env[i].val) - 1);
            sh->env[i].val[sizeof(sh->env[i].val) - 1] = '\0';
            return true;
        }
    }
    return false;
}

static void gysh_unsetenv(gysh_session_t *sh, const char *key) {
    for (int i = 0; i < GYSH_ENV_MAX; i++) {
        if (sh->env[i].used && strcmp(sh->env[i].key, key) == 0) {
            sh->env[i].used = false;
        }
    }
}

void gysh_init(gysh_session_t *sh, bool in_emergency,
               gysh_output_fn out_fn, gysh_clear_fn clear_fn, void *userdata) {
    if (!sh) return;
    memset(sh, 0, sizeof(*sh));
    sh->cwd_idx      = FS_ROOT_IDX;
    sh->in_emergency = in_emergency;
    sh->out_fn       = out_fn;
    sh->clear_fn     = clear_fn;
    sh->userdata     = userdata;

    gysh_setenv(sh, "USER", in_emergency ? "recovery" : "root");
    gysh_setenv(sh, "HOST", "geyser");
    gysh_setenv(sh, "SHELL", "/bin/gysh");
    gysh_setenv(sh, "OS", "GeyserOS 1.0");
    gysh_setenv(sh, "MODE", in_emergency ? "EMERGENCY" : "DESKTOP");
}

void gysh_print_banner(gysh_session_t *sh) {
    sh_print(sh, GYSH_COL_ACCENT,
             "Geyser Shell (gysh v1.0) - Type 'help' or 'gyfetch' for commands.\n");
    if (sh->in_emergency) {
        sh_print(sh, GYSH_COL_WARN,
                 "[EMERGENCY MODE] Type 'dmesg', 'fsck', 'gui' (to resume Desktop), or 'reboot'.\n");
    }
}

void gysh_format_prompt(const gysh_session_t *sh, char *buf, size_t size) {
    char cwd[FS_MAX_PATH];
    if (!fs_build_path(sh->cwd_idx, cwd, sizeof(cwd))) {
        strcpy(cwd, "/");
    }
    const char *user = gysh_getenv(sh, "USER");
    if (!user) user = "root";
    if (sh->in_emergency) {
        snprintf(buf, size, "[emerg:%s %s]# ", user, cwd);
    } else {
        snprintf(buf, size, "%s@geyser:%s$ ", user, cwd);
    }
}

bool gysh_tab_complete(gysh_session_t *sh, char *line, size_t max_len) {
    if (!sh || !line) return false;
    size_t len = strlen(line);

    /* Find start of token under cursor */
    size_t tok_start = len;
    while (tok_start > 0 && line[tok_start - 1] != ' ') {
        tok_start--;
    }
    const char *prefix = line + tok_start;
    size_t plen = strlen(prefix);

    /* First word -> complete built-in command */
    bool first_word = true;
    for (size_t i = 0; i < tok_start; i++) {
        if (line[i] != ' ') { first_word = false; break; }
    }

    if (first_word) {
        for (int i = 0; g_builtin_cmds[i]; i++) {
            if (strncmp(g_builtin_cmds[i], prefix, plen) == 0) {
                snprintf(line + tok_start, max_len - tok_start, "%s ", g_builtin_cmds[i]);
                return true;
            }
        }
        return false;
    }

    /* Otherwise complete file/directory in cwd or specified directory */
    int dir_idx = sh->cwd_idx;
    const char *name_prefix = prefix;
    char dir_part[FS_MAX_PATH];
    dir_part[0] = '\0';

    const char *slash = strrchr(prefix, '/');
    if (slash) {
        size_t dlen = (size_t)(slash - prefix);
        if (dlen == 0) {
            dir_idx = FS_ROOT_IDX;
            strcpy(dir_part, "/");
        } else if (dlen < sizeof(dir_part)) {
            memcpy(dir_part, prefix, dlen);
            dir_part[dlen] = '\0';
            dir_idx = fs_resolve_from(sh->cwd_idx, dir_part);
            strncat(dir_part, "/", sizeof(dir_part) - strlen(dir_part) - 1);
        }
        name_prefix = slash + 1;
    }

    int children[64];
    int n = fs_list_dir(dir_idx, children, 64);
    size_t nplen = strlen(name_prefix);
    for (int i = 0; i < n; i++) {
        const fs_node_t *node = fs_get_node(children[i]);
        if (node && strncmp(node->name, name_prefix, nplen) == 0) {
            snprintf(line + tok_start, max_len - tok_start, "%s%s%s",
                     dir_part, node->name, (node->type == FS_NODE_DIR) ? "/" : "");
            return true;
        }
    }
    return false;
}

static int split_args(char *buf, char **argv, int max_args) {
    int argc = 0;
    char *p = buf;
    while (*p && argc < max_args) {
        while (isspace_c(*p)) p++;
        if (!*p) break;
        if (*p == '"') {
            p++;
            argv[argc++] = p;
            while (*p && *p != '"') p++;
            if (*p == '"') *p++ = '\0';
        } else {
            argv[argc++] = p;
            while (*p && !isspace_c(*p)) p++;
            if (*p) *p++ = '\0';
        }
    }
    return argc;
}

static void cmd_gyfetch(gysh_session_t *sh) {
    const cpu_info_t *cpu = cpu_get_info();
    const vbe_info_state_t *vbe = vbe_get_info();
    mem_stats_t ms;
    memory_get_stats(&ms);
    uint32_t up = timer_get_seconds();

    sh_print(sh, GYSH_COL_ACCENT, "        . : ! : .          ");
    sh_printf(sh, GYSH_COL_OK,     "root@geyser\n");
    sh_print(sh, GYSH_COL_ACCENT, "      . : \\ | / : .        ");
    sh_print(sh, GYSH_COL_MUTED,   "---------------------------\n");
    sh_print(sh, GYSH_COL_ACCENT, "        '. \\|/ .'          ");
    sh_printf(sh, GYSH_COL_DEFAULT, "OS      : GeyserOS 1.0 (32-bit x86)\n");
    sh_print(sh, GYSH_COL_ACCENT, "          | | |            ");
    sh_printf(sh, GYSH_COL_DEFAULT, "Shell   : gysh 1.0 (%s)\n",
              sh->in_emergency ? "Emergency" : "Desktop");
    sh_print(sh, GYSH_COL_ACCENT, "         /| | |\\           ");
    sh_printf(sh, GYSH_COL_DEFAULT, "CPU     : %s\n", cpu->brand);
    sh_print(sh, GYSH_COL_ACCENT, "       _/_|_|_|_\\_         ");
    if (vbe->available) {
        sh_printf(sh, GYSH_COL_DEFAULT, "Display : VBE %ux%ux%u\n",
                  vbe->width, vbe->height, vbe->bpp);
    } else {
        sh_printf(sh, GYSH_COL_DEFAULT, "Display : VGA 80x25 Text\n");
    }
    sh_print(sh, GYSH_COL_ACCENT, "     ~^~^~^~^~^~^~^~       ");
    sh_printf(sh, GYSH_COL_DEFAULT, "Heap    : %u KB / %u KB (%u MB RAM)\n",
              ms.heap_used_bytes / 1024U, ms.heap_total_bytes / 1024U,
              ms.total_ram_kb / 1024U);
    sh_print(sh, GYSH_COL_ACCENT, "                           ");
    sh_printf(sh, GYSH_COL_DEFAULT, "Uptime  : %um %us | GeyserFS: %u nodes\n",
              up / 60U, up % 60U, fs_used_nodes());
}

void gysh_execute(gysh_session_t *sh, const char *cmdline) {
    if (!sh || !cmdline) return;

    while (isspace_c(*cmdline)) cmdline++;
    if (*cmdline == '\0' || *cmdline == '#') return;

    /* Record non-duplicate line into history */
    if (sh->history_count == 0 ||
        strcmp(sh->history[sh->history_count - 1], cmdline) != 0) {
        if (sh->history_count < GYSH_HISTORY_MAX) {
            strncpy(sh->history[sh->history_count++], cmdline, GYSH_MAX_LINE - 1);
        } else {
            for (int i = 1; i < GYSH_HISTORY_MAX; i++) {
                strcpy(sh->history[i - 1], sh->history[i]);
            }
            strncpy(sh->history[GYSH_HISTORY_MAX - 1], cmdline, GYSH_MAX_LINE - 1);
        }
    }

    KLOG_DBG("GYSH", "exec: %s", cmdline);

    char raw_copy[GYSH_MAX_LINE];
    strncpy(raw_copy, cmdline, sizeof(raw_copy) - 1);
    raw_copy[sizeof(raw_copy) - 1] = '\0';

    char work[GYSH_MAX_LINE];
    strncpy(work, cmdline, sizeof(work) - 1);
    work[sizeof(work) - 1] = '\0';

    char *argv[16];
    int argc = split_args(work, argv, 16);
    if (argc == 0) return;

    const char *cmd = argv[0];

    if (strcmp(cmd, "help") == 0) {
        sh_print(sh, GYSH_COL_ACCENT, "=== gysh (Geyser Shell v1.0) Built-in Commands ===\n");
        sh_print(sh, GYSH_COL_DEFAULT,
                 "  Filesystem : ls [dir], cd [dir], pwd, cat <f>, touch <f>, mkdir <d>\n"
                 "               write <f> <txt>, append <f> <txt>, cp <s> <d>, mv <s> <d>, rm <p>, stat <p>, fsck\n"
                 "  System     : gyfetch, uname, cpuinfo, lspci, vbeinfo, mem, ps, date, uptime\n"
                 "  Diagnostics: dmesg [n], log [sync|clear|<msg>], emergency, panic [msg]\n"
                 "  Session    : open <notepad|paint|files|settings|log> [file], gui, clear, history\n"
                 "  Shell/Power: echo <txt>, env, export K=V, unset K, reboot, shutdown\n");
    }
    else if (strcmp(cmd, "gyfetch") == 0 || strcmp(cmd, "neofetch") == 0 || strcmp(cmd, "sysinfo") == 0) {
        cmd_gyfetch(sh);
    }
    else if (strcmp(cmd, "uname") == 0 || strcmp(cmd, "ver") == 0) {
        sh_print(sh, GYSH_COL_OK, "GeyserOS 1.0.0-geyser i686 (32-bit Protected Mode, VBE, gysh)\n");
    }
    else if (strcmp(cmd, "clear") == 0) {
        if (sh->clear_fn) sh->clear_fn(sh->userdata);
    }
    else if (strcmp(cmd, "pwd") == 0) {
        char path[FS_MAX_PATH];
        fs_build_path(sh->cwd_idx, path, sizeof(path));
        sh_printf(sh, GYSH_COL_DEFAULT, "%s\n", path);
    }
    else if (strcmp(cmd, "cd") == 0) {
        const char *target = (argc > 1) ? argv[1] : "/";
        int idx = fs_resolve_from(sh->cwd_idx, target);
        const fs_node_t *n = fs_get_node(idx);
        if (!n || n->type != FS_NODE_DIR) {
            sh_printf(sh, GYSH_COL_ERR, "cd: directory not found: %s\n", target);
        } else {
            sh->cwd_idx = idx;
        }
    }
    else if (strcmp(cmd, "ls") == 0) {
        int dir_idx = (argc > 1) ? fs_resolve_from(sh->cwd_idx, argv[1]) : sh->cwd_idx;
        const fs_node_t *dn = fs_get_node(dir_idx);
        if (!dn || dn->type != FS_NODE_DIR) {
            sh_printf(sh, GYSH_COL_ERR, "ls: not a directory: %s\n", (argc > 1) ? argv[1] : ".");
            return;
        }
        int items[FS_MAX_NODES];
        int count = fs_list_dir(dir_idx, items, FS_MAX_NODES);
        if (count == 0) {
            sh_print(sh, GYSH_COL_MUTED, "(empty directory)\n");
            return;
        }
        for (int i = 0; i < count; i++) {
            const fs_node_t *item = fs_get_node(items[i]);
            if (!item) continue;
            if (item->type == FS_NODE_DIR) {
                sh_printf(sh, GYSH_COL_ACCENT, "  [DIR]   %s/\n", item->name);
            } else {
                sh_printf(sh, GYSH_COL_DEFAULT, "  %6uB %s\n", item->size, item->name);
            }
        }
    }
    else if (strcmp(cmd, "cat") == 0) {
        if (argc < 2) {
            sh_print(sh, GYSH_COL_WARN, "Usage: cat <file>\n");
            return;
        }
        int idx = fs_resolve_from(sh->cwd_idx, argv[1]);
        const fs_node_t *n = fs_get_node(idx);
        if (!n || n->type != FS_NODE_FILE) {
            sh_printf(sh, GYSH_COL_ERR, "cat: file not found: %s\n", argv[1]);
            return;
        }
        if (n->size >= 4 && memcmp(n->data, "GIMG", 4) == 0) {
            uint16_t w = *(const uint16_t *)(n->data + 4);
            uint16_t h = *(const uint16_t *)(n->data + 6);
            sh_printf(sh, GYSH_COL_ACCENT, "[Geyser Image File: %ux%u RLE32, %u bytes - open in Paint]\n",
                      w, h, n->size);
            return;
        }
        if (n->size > 0 && n->data) {
            sh_print(sh, GYSH_COL_DEFAULT, (const char *)n->data);
            if (n->data[n->size - 1] != '\n') sh_print(sh, GYSH_COL_DEFAULT, "\n");
        }
    }
    else if (strcmp(cmd, "touch") == 0) {
        if (argc < 2) { sh_print(sh, GYSH_COL_WARN, "Usage: touch <file>\n"); return; }
        char abs[FS_MAX_PATH];
        sh_make_abs_path(sh, argv[1], abs, sizeof(abs));
        if (fs_touch(abs) < 0) sh_printf(sh, GYSH_COL_ERR, "touch: failed on %s\n", abs);
    }
    else if (strcmp(cmd, "mkdir") == 0) {
        if (argc < 2) { sh_print(sh, GYSH_COL_WARN, "Usage: mkdir <dir>\n"); return; }
        char abs[FS_MAX_PATH];
        sh_make_abs_path(sh, argv[1], abs, sizeof(abs));
        if (fs_mkdir(abs) < 0) sh_printf(sh, GYSH_COL_ERR, "mkdir: failed on %s\n", abs);
    }
    else if (strcmp(cmd, "write") == 0 || strcmp(cmd, "append") == 0) {
        if (argc < 3) {
            sh_printf(sh, GYSH_COL_WARN, "Usage: %s <file> <text...>\n", cmd);
            return;
        }
        char abs[FS_MAX_PATH];
        sh_make_abs_path(sh, argv[1], abs, sizeof(abs));

        /* Find text payload in raw_copy after cmd and filename */
        const char *p = raw_copy;
        while (*p && !isspace_c(*p)) p++;
        while (isspace_c(*p)) p++;
        while (*p && !isspace_c(*p)) p++;
        while (isspace_c(*p)) p++;

        char linebuf[GYSH_MAX_LINE + 2];
        snprintf(linebuf, sizeof(linebuf), "%s\n", p);
        bool ok = (strcmp(cmd, "write") == 0)
            ? fs_write_file(abs, linebuf, (uint32_t)strlen(linebuf))
            : fs_append_file(abs, linebuf, (uint32_t)strlen(linebuf));
        if (ok) {
            sh_printf(sh, GYSH_COL_OK, "Saved %u bytes -> %s\n", (uint32_t)strlen(linebuf), abs);
        } else {
            sh_printf(sh, GYSH_COL_ERR, "%s: failed on %s\n", cmd, abs);
        }
    }
    else if (strcmp(cmd, "rm") == 0) {
        if (argc < 2) { sh_print(sh, GYSH_COL_WARN, "Usage: rm <path>\n"); return; }
        char abs[FS_MAX_PATH];
        sh_make_abs_path(sh, argv[1], abs, sizeof(abs));
        if (!fs_remove(abs)) {
            sh_printf(sh, GYSH_COL_ERR, "rm: cannot remove %s\n", abs);
        } else {
            /* Reset cwd if deleted */
            if (!fs_get_node(sh->cwd_idx)) sh->cwd_idx = FS_ROOT_IDX;
            sh_printf(sh, GYSH_COL_OK, "Removed %s\n", abs);
        }
    }
    else if (strcmp(cmd, "cp") == 0 || strcmp(cmd, "mv") == 0) {
        if (argc < 3) {
            sh_printf(sh, GYSH_COL_WARN, "Usage: %s <src> <dst>\n", cmd);
            return;
        }
        char src[FS_MAX_PATH], dst[FS_MAX_PATH];
        sh_make_abs_path(sh, argv[1], src, sizeof(src));
        sh_make_abs_path(sh, argv[2], dst, sizeof(dst));
        bool ok = (strcmp(cmd, "cp") == 0) ? fs_copy(src, dst) : fs_rename(src, dst);
        if (!ok) sh_printf(sh, GYSH_COL_ERR, "%s: operation failed\n", cmd);
    }
    else if (strcmp(cmd, "stat") == 0) {
        const char *t = (argc > 1) ? argv[1] : ".";
        int idx = fs_resolve_from(sh->cwd_idx, t);
        const fs_node_t *n = fs_get_node(idx);
        if (!n) {
            sh_printf(sh, GYSH_COL_ERR, "stat: not found: %s\n", t);
            return;
        }
        char full[FS_MAX_PATH];
        fs_build_path(idx, full, sizeof(full));
        sh_printf(sh, GYSH_COL_DEFAULT,
                  "  Path     : %s\n  Inode    : #%d (%s)\n  Size     : %u bytes (cap %u)\n  Modified : %u.%03us\n",
                  full, idx, (n->type == FS_NODE_DIR) ? "Directory" : "Regular File",
                  n->size, n->capacity, n->modified_tick / 1000U, n->modified_tick % 1000U);
    }
    else if (strcmp(cmd, "fsck") == 0) {
        uint32_t errs = fs_check_integrity();
        if (errs == 0) {
            sh_printf(sh, GYSH_COL_OK,
                      "GeyserFS check clean: %u/%u nodes active, %u bytes total, 0 errors.\n",
                      fs_used_nodes(), FS_MAX_NODES, fs_total_bytes());
        } else {
            sh_printf(sh, GYSH_COL_ERR, "GeyserFS check found %u structural issue(s)!\n", errs);
        }
    }
    else if (strcmp(cmd, "echo") == 0) {
        for (int i = 1; i < argc; i++) {
            if (argv[i][0] == '$') {
                const char *v = gysh_getenv(sh, argv[i] + 1);
                sh_print(sh, GYSH_COL_DEFAULT, v ? v : "");
            } else {
                sh_print(sh, GYSH_COL_DEFAULT, argv[i]);
            }
            if (i + 1 < argc) sh_print(sh, GYSH_COL_DEFAULT, " ");
        }
        sh_print(sh, GYSH_COL_DEFAULT, "\n");
    }
    else if (strcmp(cmd, "env") == 0) {
        for (int i = 0; i < GYSH_ENV_MAX; i++) {
            if (sh->env[i].used) {
                sh_printf(sh, GYSH_COL_DEFAULT, "%s=%s\n", sh->env[i].key, sh->env[i].val);
            }
        }
    }
    else if (strcmp(cmd, "export") == 0) {
        if (argc < 2) { sh_print(sh, GYSH_COL_WARN, "Usage: export KEY=VALUE\n"); return; }
        char *eq = strchr(argv[1], '=');
        if (!eq) { sh_print(sh, GYSH_COL_WARN, "Usage: export KEY=VALUE\n"); return; }
        *eq = '\0';
        gysh_setenv(sh, argv[1], eq + 1);
    }
    else if (strcmp(cmd, "unset") == 0) {
        if (argc >= 2) gysh_unsetenv(sh, argv[1]);
    }
    else if (strcmp(cmd, "history") == 0) {
        for (int i = 0; i < sh->history_count; i++) {
            sh_printf(sh, GYSH_COL_DEFAULT, "  %2d  %s\n", i + 1, sh->history[i]);
        }
    }
    else if (strcmp(cmd, "date") == 0 || strcmp(cmd, "uptime") == 0) {
        rtc_time_t rt;
        rtc_read_time(&rt);
        uint32_t ticks = timer_get_ticks();
        uint32_t sec   = ticks / 1000U;
        sh_printf(sh, GYSH_COL_DEFAULT,
                  "RTC Date/Time : %04u-%02u-%02u %02u:%02u:%02u UTC\n"
                  "System Uptime : %uh %um %u.%03us (%u IRQ events)\n",
                  rt.year, rt.month, rt.day, rt.hour, rt.minute, rt.second,
                  sec / 3600U, (sec / 60U) % 60U, sec % 60U, ticks % 1000U,
                  idt_get_irq_count());
    }
    else if (strcmp(cmd, "mem") == 0 || strcmp(cmd, "free") == 0) {
        mem_stats_t ms;
        memory_get_stats(&ms);
        sh_printf(sh, GYSH_COL_ACCENT, "=== GeyserOS Memory Status ===\n");
        sh_printf(sh, GYSH_COL_DEFAULT,
                  "  Detected RAM : %u MB (%u KB)\n"
                  "  Kernel Heap  : Base 0x%08X | Size %u KB\n"
                  "  Heap Used    : %u KB (%u allocated blocks)\n"
                  "  Heap Free    : %u KB (%u free blocks)\n",
                  ms.total_ram_kb / 1024U, ms.total_ram_kb,
                  ms.heap_base, ms.heap_total_bytes / 1024U,
                  ms.heap_used_bytes / 1024U, ms.alloc_blocks,
                  ms.heap_free_bytes / 1024U, ms.free_blocks);
    }
    else if (strcmp(cmd, "cpuinfo") == 0) {
        const cpu_info_t *c = cpu_get_info();
        sh_printf(sh, GYSH_COL_ACCENT, "=== x86 Processor Info ===\n");
        sh_printf(sh, GYSH_COL_DEFAULT,
                  "  Vendor   : %s\n  Model    : %s\n  Stepping : Family %u, Model %u, Stepping %u\n"
                  "  Features :%s%s%s%s%s%s\n",
                  c->vendor, c->brand, c->family, c->model, c->stepping,
                  c->has_fpu  ? " FPU"  : "",
                  c->has_tsc  ? " TSC"  : "",
                  c->has_msr  ? " MSR"  : "",
                  c->has_mmx  ? " MMX"  : "",
                  c->has_sse  ? " SSE"  : "",
                  c->has_sse2 ? " SSE2" : "");
    }
    else if (strcmp(cmd, "lspci") == 0) {
        uint32_t cnt = pci_get_device_count();
        sh_printf(sh, GYSH_COL_ACCENT, "BUS:SL.FN  VENDOR:DEV   BAR0        CLASS\n");
        for (uint32_t i = 0; i < cnt; i++) {
            const pci_device_t *d = pci_get_device(i);
            if (!d) continue;
            sh_printf(sh, GYSH_COL_DEFAULT, "%02X:%02X.%u    %04X:%04X    0x%08X  %s\n",
                      d->bus, d->slot, d->func, d->vendor_id, d->device_id,
                      d->bar0, pci_class_name(d->class_code, d->subclass));
        }
    }
    else if (strcmp(cmd, "vbeinfo") == 0) {
        const vbe_info_state_t *v = vbe_get_info();
        if (!v->available) {
            sh_print(sh, GYSH_COL_WARN, "VBE not active (running in VGA 80x25 fallback mode)\n");
        } else {
            sh_printf(sh, GYSH_COL_DEFAULT,
                      "Driver      : %s\nResolution  : %ux%ux%u (pitch %u bytes)\n"
                      "Phys LFB    : 0x%08X\nBGA Switch  : %s\n",
                      v->driver_name, v->width, v->height, v->bpp, v->pitch,
                      v->phys_addr, v->bga_supported ? "Supported (Runtime Modes)" : "Fixed Boot Mode");
        }
    }
    else if (strcmp(cmd, "ps") == 0) {
        sh_print(sh, GYSH_COL_ACCENT, "PID  STATE   NAME\n");
        sh_print(sh, GYSH_COL_DEFAULT,
                 "  1  RUN     kernel_core (GDT/IDT/PIT 1000Hz)\n"
                 "  2  RUN     klogd (RingBuffer + COM1 Logger)\n"
                 "  3  RUN     geyserfs (RAM Virtual Filesystem)\n");
        if (sh->in_emergency) {
            sh_print(sh, GYSH_COL_WARN, "  4  RECOVERY emergency_console (gysh)\n");
        } else {
            sh_print(sh, GYSH_COL_OK,   "  4  RUN     vbe_wm (Desktop Compositor)\n");
            for (int i = 0; i < WM_MAX_WINDOWS; i++) {
                const wm_window_t *w = wm_get_window_slot(i);
                if (w && w->used) {
                    sh_printf(sh, GYSH_COL_DEFAULT, "%3d  %-7s %s\n",
                              10 + w->id, w->minimized ? "SLEEP" : "GUI", w->title);
                }
            }
        }
    }
    else if (strcmp(cmd, "dmesg") == 0 || strcmp(cmd, "log") == 0) {
        if (strcmp(cmd, "log") == 0 && argc >= 2) {
            if (strcmp(argv[1], "clear") == 0) {
                klog_clear();
                sh_print(sh, GYSH_COL_OK, "Kernel log cleared.\n");
                return;
            }
            if (strcmp(argv[1], "sync") == 0) {
                if (klog_sync_to_fs()) {
                    sh_print(sh, GYSH_COL_OK, "Synced kernel log -> /logs/kernel.log\n");
                }
                return;
            }
            KLOG_INFO("USER", "%s", argv[1]);
            sh_print(sh, GYSH_COL_OK, "Logged message to kernel ring buffer.\n");
            return;
        }
        uint32_t total = klog_count();
        uint32_t show  = (argc >= 2) ? (uint32_t)atoi(argv[1]) : 16U;
        if (show == 0 || show > total) show = total;
        uint32_t start = total - show;
        for (uint32_t i = start; i < total; i++) {
            klog_entry_t e;
            if (!klog_get_entry(i, &e)) continue;
            gysh_color_t c = GYSH_COL_DEFAULT;
            if (e.level == LOG_OK) c = GYSH_COL_OK;
            else if (e.level == LOG_WARN) c = GYSH_COL_WARN;
            else if (e.level >= LOG_ERROR) c = GYSH_COL_ERR;
            sh_printf(sh, c, "[%4u.%03u] [%s] %-7s | %s\n",
                      e.tick_ms / 1000U, e.tick_ms % 1000U,
                      klog_level_name(e.level), e.tag, e.msg);
        }
    }
    else if (strcmp(cmd, "open") == 0) {
        if (sh->in_emergency) {
            sh_print(sh, GYSH_COL_WARN, "Cannot open GUI windows while in Emergency Mode. Run 'gui' first.\n");
            return;
        }
        if (argc < 2) {
            sh_print(sh, GYSH_COL_WARN, "Usage: open <notepad|paint|files|settings|log|gysh> [path]\n");
            return;
        }
        char abs[FS_MAX_PATH];
        const char *arg_path = NULL;
        if (argc >= 3) {
            sh_make_abs_path(sh, argv[2], abs, sizeof(abs));
            arg_path = abs;
        }
        if (strcmp(argv[1], "notepad") == 0) app_notepad_open(arg_path);
        else if (strcmp(argv[1], "paint") == 0) app_paint_open(arg_path);
        else if (strcmp(argv[1], "files") == 0 || strcmp(argv[1], "explorer") == 0) app_explorer_open(arg_path);
        else if (strcmp(argv[1], "settings") == 0) app_settings_open();
        else if (strcmp(argv[1], "log") == 0) app_log_open();
        else if (strcmp(argv[1], "gysh") == 0 || strcmp(argv[1], "terminal") == 0) app_terminal_open();
        else sh_printf(sh, GYSH_COL_ERR, "Unknown app '%s'\n", argv[1]);
    }
    else if (strcmp(cmd, "emergency") == 0) {
        if (sh->in_emergency) {
            sh_print(sh, GYSH_COL_WARN, "Already running in Emergency Mode.\n");
        } else {
            sh->request_enter_emergency = true;
            wm_request_emergency();
        }
    }
    else if (strcmp(cmd, "gui") == 0 || strcmp(cmd, "desktop") == 0 || strcmp(cmd, "resume") == 0) {
        if (!sh->in_emergency) {
            sh_print(sh, GYSH_COL_OK, "Desktop GUI is already active.\n");
        } else if (!vbe_is_available()) {
            sh_print(sh, GYSH_COL_ERR, "VBE framebuffer unavailable; cannot start Desktop.\n");
        } else {
            sh->request_exit_emergency = true;
        }
    }
    else if (strcmp(cmd, "panic") == 0) {
        const char *reason = (argc > 1) ? argv[1] : "Manual test panic triggered from gysh";
        kernel_panic(reason);
    }
    else if (strcmp(cmd, "reboot") == 0) {
        cpu_reboot();
    }
    else if (strcmp(cmd, "shutdown") == 0 || strcmp(cmd, "poweroff") == 0) {
        cpu_shutdown();
    }
    else {
        sh_printf(sh, GYSH_COL_ERR, "gysh: unknown command '%s' (type 'help')\n", cmd);
    }
}
