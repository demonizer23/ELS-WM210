#include <string.h>
#include <stdio.h>
#include "catalog_io.h"
#include "config.h"
#include "util.h"

#define MAXCOL 14
#define LN     200

/* прочитать строку, привести к UTF-8, убрать BOM; false — конец файла */
static bool get_line(lread_t rd, void *ctx, char *out)
{
    char raw[LN];
    for (;;) {
        int n = rd(ctx, raw, LN);
        if (n < 0) return false;
        char *s = raw;
        if ((uint8_t)s[0] == 0xEF && (uint8_t)s[1] == 0xBB && (uint8_t)s[2] == 0xBF) s += 3;
        if (utf8_valid(s)) { strncpy(out, s, LN - 1); out[LN - 1] = 0; }
        else cp1251_to_utf8(s, out, LN);
        str_trim(out);
        if (out[0] && out[0] != '#') return true;
    }
}

static int split(char *s, char **col)
{
    int n = 0;
    char sep = strchr(s, ';') ? ';' : (strchr(s, '\t') ? '\t' : ',');
    col[n++] = s;
    for (char *p = s; *p && n < MAXCOL; p++)
        if (*p == sep) { *p = 0; col[n++] = p + 1; }
    for (int i = 0; i < n; i++) str_trim(col[i]);
    return n;
}

static float num(const char *s, float def)
{
    bool ok;
    float v = atof_s(s, &ok);
    return ok ? v : def;
}

static bool is_num(const char *s) { bool ok; atof_s(s, &ok); return ok; }

/* ---------------- материалы ---------------- */
int cat_import_mat(lread_t rd, void *ctx)
{
    static char line[LN];
    static char opmat[MAX_OP][NAME_LEN];
    char *c[MAXCOL];
    for (int i = 0; i < g_cfg.nop; i++) {
        int m = g_cfg.op[i].mat;
        strcpy(opmat[i], (m >= 0 && m < g_cfg.nmat) ? g_cfg.mat[m].name : "");
    }
    int n = 0;
    static material_t nm[MAX_MAT];
    while (n < MAX_MAT && get_line(rd, ctx, line)) {
        int k = split(line, c);
        if (k < 2 || !is_num(c[1])) continue;          /* заголовок */
        material_t *m = &nm[n];
        memset(m, 0, sizeof *m);
        strncpy(m->name, c[0], NAME_LEN - 1);
        m->vc = (uint16_t)num(c[1], 0);
        m->rpm = (uint16_t)(k > 2 ? num(c[2], 0) : 0);
        m->f_rough = (uint16_t)(k > 3 ? num(c[3], 0.1f) * 1000.0f + 0.5f : 100);
        m->f_fin = (uint16_t)(k > 4 ? num(c[4], 0.05f) * 1000.0f + 0.5f : m->f_rough / 2);
        if (!m->vc && !m->rpm) m->rpm = 300;
        n++;
    }
    if (!n) return -1;
    memcpy(g_cfg.mat, nm, sizeof(material_t) * (size_t)n);
    g_cfg.nmat = (uint8_t)n;
    for (int i = 0; i < g_cfg.nop; i++) {          /* операции ссылаются по имени */
        g_cfg.op[i].mat = -1;
        for (int j = 0; j < n; j++) if (!strcmp(opmat[i], g_cfg.mat[j].name)) g_cfg.op[i].mat = (int8_t)j;
    }
    return n;
}

void cat_export_mat(lwrite_t wr, void *ctx)
{
    char b[LN], t1[12], t2[12];
    wr(ctx, "\xEF\xBB\xBF# Материалы ELS. Vc — скорость резания м/мин (0 = фиксированные обороты), подачи — мм/об\r\n");
    wr(ctx, "Название;Vc м/мин;Обороты;Подача черновая;Подача чистовая\r\n");
    for (int i = 0; i < g_cfg.nmat; i++) {
        const material_t *m = &g_cfg.mat[i];
        snprintf(b, sizeof b, "%s;%u;%u;%s;%s\r\n", m->name, m->vc, m->rpm,
                 ftoa_s(t1, m->f_rough / 1000.0f, 3), ftoa_s(t2, m->f_fin / 1000.0f, 3));
        wr(ctx, b);
    }
}

/* ---------------- операции ---------------- */
static uint8_t parse_type(const char *s)
{
    if (!strncmp(s, "Точ", 6) || !strncmp(s, "точ", 6) || !strncmp(s, "TURN", 4) || !strncmp(s, "turn", 4)) return OPT_TURN;
    if (!strncmp(s, "Рез", 6) || !strncmp(s, "рез", 6) || !strncmp(s, "THR", 3) || !strncmp(s, "thr", 3)) return OPT_THREAD;
    return OPT_PASS;
}

int cat_import_ops(lread_t rd, void *ctx)
{
    static char line[LN];
    static op_t no[MAX_OP];
    char *c[MAXCOL];
    int n = 0;
    while (n < MAX_OP && get_line(rd, ctx, line)) {
        int k = split(line, c);
        if (k < 2) continue;
        if (!strncmp(c[1], "Тип", 6) || !strncmp(c[1], "Type", 4) || !strncmp(c[1], "type", 4)) continue;
        op_t *o = &no[n];
        memset(o, 0, sizeof *o);
        strncpy(o->name, c[0], NAME_LEN - 1);
        o->type = parse_type(c[1]);
        o->mat = -1;
        if (k > 2 && c[2][0])
            for (int j = 0; j < g_cfg.nmat; j++) if (!strcmp(c[2], g_cfg.mat[j].name)) o->mat = (int8_t)j;
        o->rpm = (uint16_t)(k > 3 ? num(c[3], 0) : 0);
        o->feed = (uint16_t)(k > 4 ? num(c[4], 0) * 1000.0f + 0.5f : 0);
        if (k > 5) {
            const char *p = c[5];
            o->inch = (strstr(p, "tpi") || strstr(p, "TPI") || strstr(p, "нит")) ? 1 : 0;
            if (p[0] == '?' || !p[0]) o->ask_pitch = o->type == OPT_THREAD;
            if (p[0] == '?' && strlen(p) > 1) o->inch = 1;
            float v = num(p[0] == '?' ? "0" : p, 0);
            o->pitch = (uint16_t)(o->inch ? v * 100.0f + 0.5f : v * 1000.0f + 0.5f);
            if (!o->pitch && o->type == OPT_THREAD) { o->ask_pitch = 1; o->pitch = o->inch ? 2000 : 1500; }
        }
        o->starts = (uint8_t)(k > 6 ? num(c[6], 1) : 1);
        if (!o->starts) o->starts = 1;
        o->axis = (k > 7 && (c[7][0] == 'X' || c[7][0] == 'x' || !strncmp(c[7], "Х", 2))) ? AX_X : AX_Z;
        o->p_start = k > 8 ? num(c[8], 0) : 0;
        o->p_end = k > 9 ? num(c[9], 0) : 0;
        o->infeed = (uint16_t)(k > 10 ? num(c[10], 0) * 1000.0f + 0.5f : 0);
        o->depth = (uint16_t)(k > 11 ? num(c[11], 0) * 1000.0f + 0.5f : 0);
        for (int j = 0; j < g_cfg.nop; j++)       /* счётчик вызовов сохраняем */
            if (!strcmp(g_cfg.op[j].name, o->name)) o->usage = g_cfg.op[j].usage;
        n++;
    }
    if (!n) return -1;
    memcpy(g_cfg.op, no, sizeof(op_t) * (size_t)n);
    g_cfg.nop = (uint8_t)n;
    return n;
}

void cat_export_ops(lwrite_t wr, void *ctx)
{
    static const char *tn[] = { "Точение", "Резьба", "Проход" };
    char b[LN], t[6][12];
    wr(ctx, "\xEF\xBB\xBF# Операции ELS. Тип: Точение / Резьба / Проход. Шаг: мм, или 20tpi, или ? (выбор из таблицы)\r\n");
    wr(ctx, "# Пустые обороты/подача — берутся из материала. Начало/Конец — мм по DRO, Врезание/Глубина — мм (ось X)\r\n");
    wr(ctx, "Название;Тип;Материал;Обороты;Подача;Шаг;Заходов;Ось;Начало;Конец;Врезание;Глубина\r\n");
    for (int i = 0; i < g_cfg.nop; i++) {
        const op_t *o = &g_cfg.op[i];
        const char *mn = (o->mat >= 0 && o->mat < g_cfg.nmat) ? g_cfg.mat[o->mat].name : "";
        char pitch[16] = "";
        if (o->type == OPT_THREAD) {
            if (o->ask_pitch) strcpy(pitch, o->inch ? "?tpi" : "?");
            else if (o->inch) snprintf(pitch, sizeof pitch, "%stpi", ftoa_s(t[0], o->pitch / 100.0f, 1));
            else ftoa_s(pitch, o->pitch / 1000.0f, 3);
        }
        char rpm[8] = "", feed[12] = "";
        if (o->rpm) snprintf(rpm, sizeof rpm, "%u", o->rpm);
        if (o->feed) ftoa_s(feed, o->feed / 1000.0f, 3);
        snprintf(b, sizeof b, "%s;%s;%s;%s;%s;%s;%u;%s;%s;%s;%s;%s\r\n", o->name, tn[o->type < 3 ? o->type : 2], mn,
                 rpm, feed, pitch, o->starts, o->axis == AX_X ? "X" : "Z",
                 ftoa_s(t[1], o->p_start, 3), ftoa_s(t[2], o->p_end, 3),
                 ftoa_s(t[3], o->infeed / 1000.0f, 3), ftoa_s(t[4], o->depth / 1000.0f, 3));
        wr(ctx, b);
    }
}

/* ---------------- settings.ini ---------------- */
int cat_import_ini(lread_t rd, void *ctx)
{
    static char line[LN];
    int n = 0;
    while (get_line(rd, ctx, line)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        char *cm = strchr(v, '#');
        if (cm) *cm = 0;
        str_trim(k); str_trim(v);
        for (int i = 0; i < g_nparams; i++)
            if (!strcmp(k, g_params[i].key) && is_num(v)) { param_set(&g_params[i], num(v, 0)); n++; }
    }
    return n;
}

void cat_export_ini(lwrite_t wr, void *ctx)
{
    char b[LN], t[16];
    wr(ctx, "# Настройки ELS WM210. Формат: ключ = значение  # описание\r\n");
    for (int i = 0; i < g_nparams; i++) {
        const param_desc_t *p = &g_params[i];
        snprintf(b, sizeof b, "%s = %s    # %s\r\n", p->key, ftoa_s(t, param_get(p), p->dec), p->label);
        wr(ctx, b);
    }
}
