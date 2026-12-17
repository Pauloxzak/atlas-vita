#include "trophy.h"
#include "listbox.h"
#include "textbox.h"
#include "dateedit.h"

#include <vita2d.h>

#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <psp2/sysmodule.h>
#include <psp2/system_param.h>

#include <psp2/io/fcntl.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>

static int is_latin(unsigned int c) {
    return c < 0x2000;
}

typedef enum state {
    state_none = 0,
    state_main_menu = 1,
    state_trophy = 2,
    state_date = 3,
    state_unlock = 4,
} state_t;

static state_t state = state_none;
static char title_text[128] = {};
static listbox_t *box = NULL;
static textbox_t *text = NULL;
static dateedit_t *date = NULL;
static vita2d_font *ui_font = NULL;
static vita2d_pvf *system_font = NULL;
static void *ui_font_data = NULL;
static int games_count = 0;
static trophy_gameinfo_t *games = NULL;
static int trophy_count = 0;
static trophy_detail_t *trophies = NULL;
static char game_titleid[16];
static int curr_game = -1;
static int cust_time = 0;
static uint64_t last_cust_tick = 0ULL;
static int worker_type = -1;
static int worker_id = -1;
static int worker_param = -1;
static int worker_result = -1;
static unsigned int loading_frame = 0;
static char error_message[96] = {};

static int has_cjk_text(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        if (*p >= 0xE3 && *p <= 0xEF) return 1;
        ++p;
    }
    return 0;
}

static void draw_ui_text(int x, int y, unsigned int color, unsigned int size, const char *value) {
    if (system_font && has_cjk_text(value))
        vita2d_pvf_draw_text(system_font, x, y, color, 1.0f, value);
    else if (ui_font)
        vita2d_font_draw_text(ui_font, x, y, color, size, value);
    else if (system_font)
        vita2d_pvf_draw_text(system_font, x, y, color, 1.0f, value);
}

static vita2d_font *load_ui_font_from_memory(const char *path) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    SceOff size;
    SceSSize bytes_read;
    if (fd < 0) return NULL;
    size = sceIoLseek(fd, 0, SCE_SEEK_END);
    if (size <= 0 || sceIoLseek(fd, 0, SCE_SEEK_SET) < 0) {
        sceIoClose(fd);
        return NULL;
    }
    ui_font_data = malloc((size_t)size);
    if (!ui_font_data) {
        sceIoClose(fd);
        return NULL;
    }
    bytes_read = sceIoRead(fd, ui_font_data, (SceSize)size);
    sceIoClose(fd);
    if (bytes_read != size) {
        free(ui_font_data);
        ui_font_data = NULL;
        return NULL;
    }
    return vita2d_load_font_mem(ui_font_data, (unsigned int)size);
}

int infolog(const char *str, ...) {
    char buf[1024];
    va_list argptr;
    va_start(argptr, str);
    vsnprintf(buf, sizeof(buf), str, argptr);
    va_end(argptr);
    return textbox_add(text, buf);
}

int debuglog(const char *str, ...) {
    char buf[1024];
    va_list argptr;
    va_start(argptr, str);
    int size = vsnprintf(buf, sizeof(buf), str, argptr);
    va_end(argptr);
    SceUID fd = sceIoOpen("ux0:temp/debug.log", SCE_O_RDWR | SCE_O_CREAT | SCE_O_APPEND, 0777);
    if (fd < 0)
        return fd;
    sceIoLseek(fd, 0, SCE_SEEK_END);
    int written = sceIoWrite(fd, buf, size);
    sceIoWrite(fd, "\n", 1);
    sceIoClose(fd);
    return written;
}

void main_menu() {
    int i;
    snprintf(title_text, 128, "**** Atlas Vita ****");
    curr_game = -1;
    trophy_count = 0;
    if (trophies) { free(trophies); trophies = NULL; }
    listbox_clear(box);
    for (i = 0; i < games_count; ++i) {
        char name[256];
        snprintf(name, 256, "[%s] %s", games[i].trophyid, games[i].name);
        listbox_add(box, name, "");
    }
    state = state_main_menu;
}

void trophy_list_menu() {
    int i;
    listbox_clear(box);
    for (i = 0; i < trophy_count; ++i) {
        listbox_add_trophy(box, trophies[i].name, trophies[i].description, trophies[i].unlocked, trophies[i].grade);
    }
    state = state_trophy;
}

int worker_trophy_list(SceSize args, void *argp) {
    if (trophies != NULL) { free(trophies); trophies = NULL; }
    trophy_count = trophy_list(&trophies, 0);
    worker_result = trophy_count > 0 ? 0 : -1;
    if (worker_result < 0) trophy_finish();
    worker_id = 0;
    return sceKernelExitDeleteThread(0);
}

int worker_trophy_prepare(SceSize args, void *argp) {
    worker_result = trophy_prepare(games[worker_param].trophyid, game_titleid);
    worker_id = 0;
    return sceKernelExitDeleteThread(0);
}

int worker_trophy_unlock(SceSize args, void *argp) {
    int platid = -1;
    worker_result = trophy_unlock(trophies, worker_param, &platid, cust_time ? last_cust_tick : 0ULL);
    worker_param |= ((int)platid + 1) << 8;
    worker_id = 0;
    return sceKernelExitDeleteThread(0);
}

int worker_trophy_unlock_all(SceSize args, void *argp) {
    worker_result = trophy_unlock_all(worker_param, cust_time ? last_cust_tick : 0ULL);
    worker_id = 0;
    return sceKernelExitDeleteThread(0);
}

int worker_trophy_unlock_pattern(SceSize args, void *argp) {
    worker_result = trophy_unlock_all_pattern(cust_time ? last_cust_tick : 0ULL);
    worker_id = 0;
    return sceKernelExitDeleteThread(0);
}

int process_ok() {
    switch (state) {
        case state_main_menu: {
            int sel = listbox_sel(box);
            if (sel < 0) break;
            error_message[0] = 0;
            cust_time = 0;
            worker_type = 0;
            worker_param = sel;
            worker_id = sceKernelCreateThread("worker_trophy_prepare", worker_trophy_prepare, 0x10000100, 0x10000, 0, 0, NULL);
            sceKernelStartThread(worker_id, 0, 0);
            break;
        }
        case state_trophy: {
            int sel = listbox_sel(box);
            if (sel < 0) break;
            worker_type = 2;
            worker_param = sel;
            worker_id = sceKernelCreateThread("worker_trophy_unlock", worker_trophy_unlock, 0x10000100, 0x10000, 0, 0, NULL);
            sceKernelStartThread(worker_id, 0, 0);
            break;
        }
        case state_date: {
            last_cust_tick = dateedit_gettick(date);
            switch (cust_time) {
            case 1: {
                int sel = listbox_sel(box);
                if (sel < 0) break;
                worker_type = 2;
                worker_param = sel;
                worker_id = sceKernelCreateThread("worker_trophy_unlock", worker_trophy_unlock, 0x10000100, 0x10000, 0, 0, NULL);
                sceKernelStartThread(worker_id, 0, 0);
                state = state_trophy;
                break;
            }
            case 7: {
                int sel = listbox_sel(box);
                if (sel < 0) break;
                worker_type = 4;
                worker_id = sceKernelCreateThread("worker_trophy_unlock_pattern", worker_trophy_unlock_pattern, 0x10000100, 0x10000, 0, 0, NULL);
                sceKernelStartThread(worker_id, 0, 0);
                state = state_trophy;
                break;
            }
            default: {
                const int rand_days[] = {0, 0, 5, 15, 30, 90, 180};
                worker_type = 3;
                worker_param = rand_days[cust_time];
                worker_id = sceKernelCreateThread("worker_trophy_unlock_all", worker_trophy_unlock_all, 0x10000100, 0x10000, 0, 0, NULL);
                sceKernelStartThread(worker_id, 0, 0);
                state = state_unlock;
                break;
            }
            }
            break;
        }
        default: break;
    }
    return 0;
}

int process_cancel() {
    switch (state) {
        case state_trophy: {
            trophy_finish();
            main_menu();
            break;
        }
        case state_date: {
            last_cust_tick = dateedit_gettick(date);
            state = state_trophy;
            break;
        }
        default: break;
    }
    return 0;
}

int main() {
    SceCtrlData pad;
    unsigned int last_button = 0;
    uint64_t inter = sceRtcGetTickResolution() / 5, rep_inter = inter / 4;
    SceRtcTick tick;
    int repeating = 0;
    vita2d_pvf *pvf;
    unsigned int ok_button = SCE_CTRL_CROSS;
    unsigned int cancel_button = SCE_CTRL_CIRCLE;
    const char *confirm_label = "X";
    const char *cancel_label = "O";

    sceSysmoduleLoadModule(SCE_SYSMODULE_NP);
    sceSysmoduleLoadModule(SCE_SYSMODULE_NP_TROPHY);
    {
        int enter_button = SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;
        sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &enter_button);
        if (enter_button == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE) {
            ok_button = SCE_CTRL_CIRCLE;
            cancel_button = SCE_CTRL_CROSS;
            confirm_label = "O";
            cancel_label = "X";
        }
    }
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    vita2d_system_pvf_config pvf_conf[2] = {{SCE_PVF_DEFAULT_LANGUAGE_CODE, is_latin}, {SCE_PVF_LANGUAGE_C, NULL}};

    vita2d_init();
    vita2d_set_clear_color(RGBA8(6, 13, 25, 255));
    sceSysmoduleLoadModule(SCE_SYSMODULE_PGF);
    ui_font = load_ui_font_from_memory("app0:assets/fonts/NotoSans-Variable.ttf");

    pvf = vita2d_load_system_pvf(2, pvf_conf);
    system_font = pvf;

    box = listbox_create(ui_font, pvf, RGBA8(231,238,247,255), RGBA8(255,255,255,255), 34, 8);
    text = textbox_create(pvf, RGBA8(121,169,190,255), 18, 4);
    date = dateedit_create(pvf, RGBA8(180,180,180,255), RGBA8(80,255,80,255), 0ULL);

    games_count = trophy_games_list(&games);
    main_menu();

    memset(&pad, 0, sizeof(pad));
    sceRtcGetCurrentTickUtc(&tick);
    while (1) {
        if (worker_id == 0) {
            int chained_worker = 0;
            if (worker_result == 0) {
                switch(worker_type) {
                    case 0:
                        if (trophy_setup_dialog_run() < 0) {
                            snprintf(error_message, sizeof(error_message), "Context failed at stage %d: 0x%08X",
                                trophy_prepare_error_stage(), (unsigned int)trophy_prepare_error_code());
                            trophy_finish();
                            break;
                        }
                        curr_game = worker_param;
                        worker_type = 1;
                        worker_id = sceKernelCreateThread("worker_trophy_list", worker_trophy_list, 0x10000100, 0x10000, 0, 0, NULL);
                        sceKernelStartThread(worker_id, 0, 0);
                        chained_worker = 1;
                        break;
                    case 1:
                        trophy_list_menu();
                        break;
                    case 2: {
                        int index = worker_param & 0xFF;
                        int platid = (worker_param >> 8) - 1;
                        trophy_list_menu();
                        listbox_set_sel(box, index < trophy_count ? index : 0);
                        if (platid >= 0) {
                            for (int i = 0; i < trophy_count; ++i) {
                                if (trophies[i].id == (unsigned int)platid) {
                                    listbox_set_sel(box, i);
                                    break;
                                }
                            }
                        }
                        break;
                    }
                    default: break;
                }
            } else {
                if (worker_type == 0) {
                    int remount_result = trophy_prepare_recover_mount();
                    if (remount_result < 0) {
                        snprintf(error_message, sizeof(error_message), "Context failed at stage %d: 0x%08X; restore: 0x%08X",
                            trophy_prepare_error_stage(), (unsigned int)trophy_prepare_error_code(),
                            (unsigned int)remount_result);
                    } else {
                        snprintf(error_message, sizeof(error_message), "Context failed at stage %d: 0x%08X",
                            trophy_prepare_error_stage(), (unsigned int)trophy_prepare_error_code());
                    }
                } else {
                    snprintf(error_message, sizeof(error_message), "%s",
                        worker_type == 1 ? "Trophy list failed. Check set files." : "Trophy action failed.");
                }
                if (worker_type == 0 || worker_type == 1) trophy_finish();
            }
            if (!chained_worker) {
                worker_type = -1;
                worker_id = -1;
                worker_param = -1;
                worker_result = -1;
            }
        } else if (worker_id < 0) {
            SceRtcTick curr;
            int diff;
            sceCtrlPeekBufferPositiveExt2(0, &pad, 1);

            sceRtcGetCurrentTickUtc(&curr);
            diff = pad.buttons != last_button;
            if (diff || curr.tick - tick.tick >= (repeating ? rep_inter : inter)) {
                repeating = !diff;
                last_button = pad.buttons;
                tick = curr;
                if (pad.buttons & SCE_CTRL_START)
                    break;
                if (pad.buttons & SCE_CTRL_SELECT) {
                    textbox_clear(text);
                }
                if (pad.buttons & ok_button) {
                    if (process_ok()) break;
                }
                if (pad.buttons & cancel_button) {
                    if (process_cancel()) break;
                }

                if (state == state_date) {
                    switch (pad.buttons & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_TRIANGLE)) {
                        case SCE_CTRL_LEFT: dateedit_move_left(date); break;
                        case SCE_CTRL_RIGHT: dateedit_move_right(date); break;
                        case SCE_CTRL_UP: dateedit_increase(date); break;
                        case SCE_CTRL_DOWN: dateedit_decrease(date); break;
                        case SCE_CTRL_TRIANGLE: dateedit_random(date); break;
                    }
                } else {
                    switch (pad.buttons & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_L1 | SCE_CTRL_R1)) {
                        case SCE_CTRL_LEFT: listbox_page_up(box); break;
                        case SCE_CTRL_RIGHT: listbox_page_down(box); break;
                        case SCE_CTRL_UP: listbox_move_up(box); break;
                        case SCE_CTRL_DOWN: listbox_move_down(box); break;
                        case SCE_CTRL_L1: listbox_move_begin(box); break;
                        case SCE_CTRL_R1: listbox_move_end(box); break;
                    }
                }
            }
        }
        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_draw_rectangle(0, 0, 960, 544, RGBA8(6, 13, 25, 255));
        vita2d_draw_rectangle(0, 0, 960, 72, RGBA8(11, 25, 42, 255));
        vita2d_draw_rectangle(28, 18, 4, 40, RGBA8(71, 220, 191, 255));
        draw_ui_text(46, 38, RGBA8(240,247,255,255), 24, "Atlas Trophy Tool");
        draw_ui_text(46, 58, RGBA8(121,169,190,255), 15, "LOCAL TROPHY LIBRARY  /  CONTEXT-BOUND");

        int unlocked_count = 0;
        for (int i = 0; i < trophy_count; ++i) unlocked_count += trophies[i].unlocked != 0;
        vita2d_draw_rectangle(28, 88, 288, 62, RGBA8(17,34,54,255));
        vita2d_draw_rectangle(326, 88, 288, 62, RGBA8(17,34,54,255));
        vita2d_draw_rectangle(624, 88, 308, 62, RGBA8(17,34,54,255));
        draw_ui_text(42, 108, RGBA8(133,169,190,255), 14, "TROPHY SETS");
        char stats[64];
        snprintf(stats, sizeof(stats), "%d", games_count);
        draw_ui_text(42, 138, RGBA8(244,248,255,255), 23, stats);
        draw_ui_text(340, 108, RGBA8(133,169,190,255), 14, "EARNED");
        snprintf(stats, sizeof(stats), "%d", unlocked_count);
        draw_ui_text(340, 138, RGBA8(71,220,191,255), 23, stats);
        draw_ui_text(638, 108, RGBA8(133,169,190,255), 14, "AVAILABLE");
        snprintf(stats, sizeof(stats), "%d", trophy_count - unlocked_count);
        draw_ui_text(638, 138, RGBA8(244,248,255,255), 23, stats);

        vita2d_draw_rectangle(28, 166, 584, 330, RGBA8(12,25,41,255));
        vita2d_draw_rectangle(622, 166, 310, 330, RGBA8(12,25,41,255));
        draw_ui_text(44, 192, RGBA8(240,247,255,255), 18,
                     state == state_trophy ? "Trophies in this set" : "Your trophy sets");
        listbox_draw(box, 44, 222, -1, 0);
        int selected_game = listbox_sel(box);
        if (state == state_main_menu && selected_game >= 0 && selected_game < games_count) {
            draw_ui_text(638, 206, RGBA8(121,169,190,255), 14, "SELECTED SET");
            draw_ui_text(638, 238, RGBA8(240,247,255,255), 17, games[selected_game].name);
            draw_ui_text(638, 268, RGBA8(71,220,191,255), 16, games[selected_game].trophyid);
            char action_hint[64];
            snprintf(action_hint, sizeof(action_hint), "%s  Open trophy list", confirm_label);
            draw_ui_text(638, 318, RGBA8(231,238,247,255), 15, action_hint);
        } else if (state == state_trophy && curr_game >= 0) {
            draw_ui_text(638, 206, RGBA8(121,169,190,255), 14, "SELECTED SET");
            draw_ui_text(638, 238, RGBA8(240,247,255,255), 17, games[curr_game].name);
            draw_ui_text(638, 268, RGBA8(71,220,191,255), 16, games[curr_game].trophyid);
            if (state == state_trophy && listbox_sel(box) >= 0 && listbox_sel(box) < trophy_count) {
                draw_ui_text(638, 318, RGBA8(231,238,247,255), 14, "SELECTED TROPHY");
                draw_ui_text(638, 348, RGBA8(240,247,255,255), 15, trophies[listbox_sel(box)].name);
            }
            char confirm_hint[64], back_hint[64];
            snprintf(confirm_hint, sizeof(confirm_hint), "%s  Unlock selected", confirm_label);
            snprintf(back_hint, sizeof(back_hint), "%s  Return to sets", cancel_label);
            draw_ui_text(638, 456, RGBA8(71,220,191,255), 15, confirm_hint);
            draw_ui_text(638, 479, RGBA8(121,169,190,255), 15, back_hint);
        }
        if (error_message[0])
            draw_ui_text(638, 420, RGBA8(255,165,120,255), 13, error_message);
        if (state == state_main_menu || state == state_trophy) {
            int pages = (listbox_count(box) + 7) / 8;
            int page = listbox_sel(box) >= 0 ? listbox_sel(box) / 8 + 1 : 0;
            snprintf(stats, sizeof(stats), "PAGE %d / %d", page, pages);
            draw_ui_text(814, 192, RGBA8(121,169,190,255), 12, stats);
        }
        vita2d_draw_rectangle(28, 506, 904, 1, RGBA8(45,65,81,255));
        char controls_hint[160];
        snprintf(controls_hint, sizeof(controls_hint), "UP/DOWN Navigate   L/R Page   %s Select   %s Back   START Exit", confirm_label, cancel_label);
        draw_ui_text(34, 530, RGBA8(121,169,190,255), 14, controls_hint);

        if (worker_id > 0) {
            const char *loading_text = worker_type == 0 ? "Preparing trophy context..." :
                                       worker_type == 1 ? "Loading trophy list..." :
                                       worker_type == 2 ? "Updating trophy status..." : "Working...";
            vita2d_draw_rectangle(0, 0, 960, 544, RGBA8(3,8,16,190));
            vita2d_draw_rectangle(275, 205, 410, 128, RGBA8(17,34,54,255));
            vita2d_draw_rectangle(275, 205, 5, 128, RGBA8(71,220,191,255));
            draw_ui_text(310, 252, RGBA8(240,247,255,255), 20, loading_text);
            draw_ui_text(310, 282, RGBA8(121,169,190,255), 14, "Please wait");
            int marker = (int)(loading_frame++ % 6);
            for (int i = 0; i < 6; ++i) {
                unsigned int c = i == marker ? RGBA8(71,220,191,255) : RGBA8(45,65,81,255);
                vita2d_draw_rectangle(310 + i * 52, 305, 40, 5, c);
            }
        }

        vita2d_end_drawing();
        vita2d_swap_buffers();
    }
    if (trophies) { free(trophies); trophies = NULL; trophy_count = 0; }
    if (games) { free(games); games = NULL; games_count = 0; }

    dateedit_destroy(date);
    textbox_destroy(text);
    listbox_destroy(box);

    vita2d_free_font(ui_font);
    vita2d_free_pvf(pvf);
    free(ui_font_data);
    vita2d_fini();

    sceKernelExitProcess(0);
    return 0;
}
