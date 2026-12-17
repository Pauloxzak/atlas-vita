#include "listbox.h"

#include <vita2d.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct listbox_item {
    char name[256];
    char desc[256];
    int is_trophy;
    int unlocked;
    int grade;
} listbox_item_t;

typedef struct listbox {
    int count;
    int cap;
    int sel;
    int top;
    listbox_item_t *items;
    vita2d_font *font;
    vita2d_pvf *fallback_font;
    unsigned int font_color;
    unsigned int sel_color;
    int spacing;
    int page_count;
} listbox_t;

static int has_cjk_text(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        if (*p >= 0xE3 && *p <= 0xEF) return 1;
        ++p;
    }
    return 0;
}

listbox_t *listbox_create(vita2d_font *font, vita2d_pvf *fallback_font, unsigned int font_color, unsigned int sel_color, int spacing, int page_count) {
    listbox_t *m = (listbox_t*)calloc(1, sizeof(listbox_t));
    m->font = font;
    m->fallback_font = fallback_font;
    m->font_color = font_color;
    m->sel_color = sel_color;
    m->spacing = spacing;
    m->page_count = page_count;
    return m;
}

void listbox_destroy(listbox_t *listbox) {
    if (!listbox) return;
    if (listbox->items) free(listbox->items);
    free(listbox);
}

void listbox_clear(listbox_t *listbox) {
    listbox->count = 0;
    listbox->top = 0;
    listbox->sel = 0;
}

int listbox_count(const listbox_t *listbox) {
    return listbox->count;
}

int listbox_add(listbox_t *listbox, const char *name, const char *desc) {
    listbox_item_t *item;
    if (listbox->count >= listbox->cap) {
        listbox->cap += 8;
        listbox->items = (listbox_item_t*)realloc(listbox->items, sizeof(listbox_item_t) * listbox->cap);
    }
    item = &listbox->items[listbox->count++];
    snprintf(item->name, 256, "%s", name);
    snprintf(item->desc, 256, "%s", desc);
    item->is_trophy = 0;
    return listbox->count - 1;
}

int listbox_add_trophy(listbox_t *listbox, const char *name, const char *desc, int unlocked, int grade) {
    int index = listbox_add(listbox, name, desc);
    if (index >= 0) {
        listbox->items[index].is_trophy = 1;
        listbox->items[index].unlocked = unlocked;
        listbox->items[index].grade = grade;
    }
    return index;
}

int listbox_set(listbox_t *listbox, int index, const char *name, const char *desc) {
    listbox_item_t *item;
    if (index < 0 || index >= listbox->count) return -1;
    item = &listbox->items[index];
    snprintf(item->name, 256, "%s", name);
    snprintf(item->desc, 256, "%s", desc);
    return 0;
}

int listbox_insert(listbox_t *listbox, int index, const char *name, const char *desc) {
    listbox_item_t *item;
    if (index >= listbox->count) return listbox_add(listbox, name, desc);
    if (listbox->count >= listbox->cap) {
        listbox->cap += 8;
        listbox->items = (listbox_item_t*)realloc(listbox->items, sizeof(listbox_item_t) * listbox->cap);
    }
    memmove(&listbox->items[index+1], &listbox->items[index], sizeof(listbox_item_t) * (listbox->count - index));
    listbox->count++;
    item = &listbox->items[index];
    snprintf(item->name, 256, "%s", name);
    snprintf(item->desc, 256, "%s", desc);
    return 0;
}

int listbox_set_sel(listbox_t *listbox, int sel) {
    if (sel >= 0 && sel < listbox->count)
        listbox->sel = sel;
    else
        listbox->sel = -1;
    return listbox->sel;
}

int listbox_sel(const listbox_t *listbox) {
    return listbox->sel;
}

int listbox_move_up(listbox_t *listbox) {
    --listbox->sel;
    if (listbox->sel < 0) {
        return listbox_move_end(listbox);
    } else {
        if (listbox->sel < listbox->top) listbox->top = listbox->sel;
    }
    return listbox->sel;
}

int listbox_move_down(listbox_t *listbox) {
    ++listbox->sel;
    if (listbox->sel >= listbox->count) {
        return listbox_move_begin(listbox);
    } else {
        if (listbox->top + listbox->page_count <= listbox->sel)
            listbox->top = listbox->sel - listbox->page_count + 1;
    }
    return listbox->sel;
}

int listbox_move_begin(listbox_t *listbox) {
    listbox->sel = 0;
    listbox->top = 0;
    return listbox->sel;
}

int listbox_move_end(listbox_t *listbox) {
    listbox->sel = listbox->count - 1;
    if (listbox->top + listbox->page_count <= listbox->sel)
        listbox->top = listbox->sel - listbox->page_count + 1;
    return listbox->sel;
}

int listbox_page_up(listbox_t *listbox) {
    listbox->sel -= listbox->page_count;
    if (listbox->sel < 0) listbox->sel = 0;
    if (listbox->sel < listbox->top) listbox->top = listbox->sel;
    return listbox->sel;
}

int listbox_page_down(listbox_t *listbox) {
    listbox->sel += listbox->page_count;
    if (listbox->sel >= listbox->count) listbox->sel = listbox->count - 1;
    if (listbox->top + listbox->page_count <= listbox->sel)
        listbox->top = listbox->sel - listbox->page_count + 1;
    return listbox->sel;
}

int listbox_draw(listbox_t *listbox, int x, int y, int desc_x, int desc_y) {
    int i = listbox->top, e = i + listbox->page_count;
    if (e > listbox->count) e = listbox->count;
    for (; i < e; ++i) {
        int row_y = y - 22;
        if (i == listbox->sel) {
            vita2d_draw_rectangle(x - 10, row_y, 548, 32, RGBA8(18,67,91,255));
            vita2d_draw_rectangle(x - 10, row_y, 5, 32, RGBA8(71,220,191,255));
            vita2d_draw_rectangle(x - 5, row_y, 543, 1, RGBA8(43,133,151,255));
            vita2d_draw_rectangle(x - 5, row_y + 31, 543, 1, RGBA8(43,133,151,255));
            if (listbox->fallback_font && has_cjk_text(listbox->items[i].name))
                vita2d_pvf_draw_text(listbox->fallback_font, x + (listbox->items[i].is_trophy ? 50 : 0), y, listbox->sel_color, 1.0f, listbox->items[i].name);
            else
                vita2d_font_draw_text(listbox->font, x + (listbox->items[i].is_trophy ? 50 : 0), y, listbox->sel_color, 18, listbox->items[i].name);
        } else {
            if ((i & 1) == 0) vita2d_draw_rectangle(x - 10, row_y, 548, 32, RGBA8(15,31,48,255));
            if (listbox->fallback_font && has_cjk_text(listbox->items[i].name))
                vita2d_pvf_draw_text(listbox->fallback_font, x + (listbox->items[i].is_trophy ? 50 : 0), y, listbox->font_color, 1.0f, listbox->items[i].name);
            else
                vita2d_font_draw_text(listbox->font, x + (listbox->items[i].is_trophy ? 50 : 0), y, listbox->font_color, 18, listbox->items[i].name);
        }
        if (listbox->items[i].is_trophy) {
            unsigned int grade_color = listbox->items[i].grade == 4 ? RGBA8(193,143,103,255) :
                                       listbox->items[i].grade == 3 ? RGBA8(194,206,217,255) :
                                       listbox->items[i].grade == 2 ? RGBA8(232,195,105,255) :
                                       listbox->items[i].grade == 1 ? RGBA8(115,204,220,255) : RGBA8(121,169,190,255);
            vita2d_draw_fill_circle(x + 9, y - 6, 7, grade_color);
            if (listbox->items[i].unlocked) {
                vita2d_draw_fill_circle(x + 31, y - 6, 8, RGBA8(71,220,191,255));
                vita2d_draw_line(x + 26, y - 6, x + 30, y - 2, RGBA8(6,13,25,255));
                vita2d_draw_line(x + 30, y - 2, x + 37, y - 11, RGBA8(6,13,25,255));
            } else {
                vita2d_draw_rectangle(x + 25, y - 8, 13, 10, RGBA8(121,169,190,255));
                vita2d_draw_rectangle(x + 28, y - 14, 7, 7, RGBA8(121,169,190,255));
                vita2d_draw_rectangle(x + 29, y - 7, 5, 6, RGBA8(12,25,41,255));
            }
        }
        y += listbox->spacing;
    }
    return 0;
}
