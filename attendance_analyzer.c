#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <direct.h>
#include <io.h>
#include <windows.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#define getcwd_compat _getcwd
#define isatty_compat _isatty
#define fileno_compat _fileno
#else
#include <unistd.h>
#define getcwd_compat getcwd
#define isatty_compat isatty
#define fileno_compat fileno
#endif

#define DATA_FILE "attendance.txt"
#define CSV_FILE "attendance.csv"
#define MAX_NAME_LEN 50
#define UI_WIDTH 74

typedef struct {
    int roll;
    char name[MAX_NAME_LEN];
    int *attendance;
    float percentage;
} Student;

typedef struct {
    char name[MAX_NAME_LEN];
    int sessions;
    int student_count;
    int student_cap;
    Student *students;
} Batch;

typedef struct {
    char name[MAX_NAME_LEN];
    int batch_count;
    int batch_cap;
    Batch *batches;
} CourseClass;

typedef struct {
    int class_count;
    int class_cap;
    CourseClass *classes;
    int active_class;
    int active_batch;
} AttendanceSystem;

static int g_use_ansi = 0;
static int g_use_utf8 = 0;
static int g_stdout_tty = 0;
static int g_stdin_tty = 0;

static void init_console(void) {
    g_stdout_tty = isatty_compat(fileno_compat(stdout)) != 0;
    g_stdin_tty = isatty_compat(fileno_compat(stdin)) != 0;

    if (!g_stdout_tty) {
        g_use_ansi = 0;
        g_use_utf8 = 0;
        return;
    }

#ifdef _WIN32
    {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &mode)) {
            if (SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) {
                g_use_ansi = 1;
            }
        }
        if (SetConsoleOutputCP(CP_UTF8)) {
            SetConsoleCP(CP_UTF8);
            g_use_utf8 = 1;
        }
    }
#else
    g_use_ansi = 1;
    g_use_utf8 = 1;
#endif
}

static const char *c_reset(void)   { return g_use_ansi ? "\x1b[0m"  : ""; }
static const char *c_bold(void)    { return g_use_ansi ? "\x1b[1m"  : ""; }
static const char *c_dim(void)     { return g_use_ansi ? "\x1b[2m"  : ""; }
static const char *c_red(void)     { return g_use_ansi ? "\x1b[91m" : ""; }
static const char *c_green(void)   { return g_use_ansi ? "\x1b[92m" : ""; }
static const char *c_yellow(void)  { return g_use_ansi ? "\x1b[93m" : ""; }
static const char *c_blue(void)    { return g_use_ansi ? "\x1b[94m" : ""; }
static const char *c_magenta(void) { return g_use_ansi ? "\x1b[95m" : ""; }
static const char *c_cyan(void)    { return g_use_ansi ? "\x1b[96m" : ""; }
static const char *c_white(void)   { return g_use_ansi ? "\x1b[97m" : ""; }
static const char *c_gray(void)    { return g_use_ansi ? "\x1b[90m" : ""; }

static const char *box_tl(void) { return g_use_utf8 ? "\xE2\x94\x8C" : "+"; }
static const char *box_tr(void) { return g_use_utf8 ? "\xE2\x94\x90" : "+"; }
static const char *box_bl(void) { return g_use_utf8 ? "\xE2\x94\x94" : "+"; }
static const char *box_br(void) { return g_use_utf8 ? "\xE2\x94\x98" : "+"; }
static const char *box_h(void)  { return g_use_utf8 ? "\xE2\x94\x80" : "-"; }
static const char *box_v(void)  { return g_use_utf8 ? "\xE2\x94\x82" : "|"; }
static const char *box_ml(void) { return g_use_utf8 ? "\xE2\x94\x9C" : "+"; }
static const char *box_mr(void) { return g_use_utf8 ? "\xE2\x94\xA4" : "+"; }
static const char *bar_on(void) { return g_use_utf8 ? "\xE2\x96\x88" : "#"; }
static const char *bar_off(void){ return g_use_utf8 ? "\xE2\x96\x91" : "-"; }

static void clear_screen(void) {
    if (g_use_ansi && g_stdout_tty) {
        printf("\x1b[2J\x1b[H");
        fflush(stdout);
    }
}

static void print_repeat(const char *s, int count) {
    int i;
    for (i = 0; i < count; i++) {
        fputs(s, stdout);
    }
}

static void print_rule(const char *left, const char *right, int inner_width) {
    printf("  %s%s", c_cyan(), left);
    print_repeat(box_h(), inner_width);
    printf("%s%s\n", right, c_reset());
}

static void print_centered_box_line(const char *text, const char *text_color, int inner_width) {
    int len = (int)strlen(text);
    int left_pad = (inner_width - len) / 2;
    int right_pad = inner_width - len - left_pad;
    if (left_pad < 0) {
        left_pad = 0;
    }
    if (right_pad < 0) {
        right_pad = 0;
    }
    printf("  %s%s%s", c_cyan(), box_v(), c_reset());
    print_repeat(" ", left_pad);
    printf("%s%s%s%s", c_bold(), text_color, text, c_reset());
    print_repeat(" ", right_pad);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());
}

static const char *pct_color(float pct) {
    if (pct >= 75.0f) {
        return c_green();
    }
    if (pct >= 60.0f) {
        return c_yellow();
    }
    return c_red();
}

static void print_progress_bar(float pct, int width) {
    int filled = (int)((pct / 100.0f) * (float)width + 0.5f);
    int i;
    if (filled < 0) {
        filled = 0;
    }
    if (filled > width) {
        filled = width;
    }
    printf("%s", pct_color(pct));
    for (i = 0; i < filled; i++) {
        fputs(bar_on(), stdout);
    }
    printf("%s", c_gray());
    for (i = filled; i < width; i++) {
        fputs(bar_off(), stdout);
    }
    printf("%s", c_reset());
}

static void print_msg_ok(const char *msg) {
    printf("\n  %s%s[OK]%s %s%s%s\n", c_bold(), c_green(), c_reset(), c_green(), msg, c_reset());
}

static void print_msg_warn(const char *msg) {
    printf("  %s%s[!]%s %s%s%s\n", c_bold(), c_yellow(), c_reset(), c_yellow(), msg, c_reset());
}

static void print_msg_err(const char *msg) {
    printf("  %s%s[ERR]%s %s%s%s\n", c_bold(), c_red(), c_reset(), c_red(), msg, c_reset());
}

static void drain_line(FILE *fp) {
    int ch;
    while ((ch = fgetc(fp)) != '\n' && ch != EOF) {
    }
}

static void wait_for_enter(void) {
    char buf[16];
    if (!g_stdin_tty) {
        return;
    }
    printf("\n  %s%sPress [Enter] to continue...%s", c_dim(), c_gray(), c_reset());
    fflush(stdout);
    if (fgets(buf, sizeof(buf), stdin) != NULL && strchr(buf, '\n') == NULL) {
        drain_line(stdin);
    }
}

static void trim_newline(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

static int parse_int_line(const char *line, int *out) {
    const char *p = line;
    char *endptr;
    long val;

    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    if (*p == '\0') {
        return 0;
    }

    errno = 0;
    val = strtol(p, &endptr, 10);
    if (errno == ERANGE || val < INT_MIN || val > INT_MAX) {
        return 0;
    }

    while (*endptr != '\0' && isspace((unsigned char)*endptr)) {
        endptr++;
    }
    if (*endptr != '\0') {
        return 0;
    }

    *out = (int)val;
    return 1;
}

static int read_int(const char *prompt, int *out) {
    char buf[128];
    for (;;) {
        printf("  %s>%s %s", c_cyan(), c_reset(), prompt);
        fflush(stdout);
        if (fgets(buf, sizeof(buf), stdin) == NULL) {
            return 0;
        }
        if (strchr(buf, '\n') == NULL) {
            drain_line(stdin);
        }
        if (parse_int_line(buf, out)) {
            return 1;
        }
        print_msg_warn("Invalid input. Enter a valid integer.");
    }
}

static int read_int_min(const char *prompt, int min_val, int *out) {
    char msg[96];
    for (;;) {
        if (!read_int(prompt, out)) {
            return 0;
        }
        if (*out >= min_val) {
            return 1;
        }
        snprintf(msg, sizeof(msg), "Please enter a number >= %d.", min_val);
        print_msg_warn(msg);
    }
}

static int read_int_range(const char *prompt, int min_val, int max_val, int *out) {
    char msg[96];
    for (;;) {
        if (!read_int(prompt, out)) {
            return 0;
        }
        if (*out >= min_val && *out <= max_val) {
            return 1;
        }
        snprintf(msg, sizeof(msg), "Please enter a number between %d and %d.", min_val, max_val);
        print_msg_warn(msg);
    }
}

static int read_nonempty_line(const char *prompt, char *buf, size_t size) {
    char raw[256];
    for (;;) {
        size_t start = 0;
        size_t len;
        printf("  %s>%s %s", c_cyan(), c_reset(), prompt);
        fflush(stdout);
        if (fgets(raw, sizeof(raw), stdin) == NULL) {
            return 0;
        }
        if (strchr(raw, '\n') == NULL) {
            drain_line(stdin);
        }
        trim_newline(raw);
        while (raw[start] != '\0' && isspace((unsigned char)raw[start])) {
            start++;
        }
        if (raw[start] == '\0') {
            print_msg_warn("Input cannot be empty.");
            continue;
        }
        len = strlen(raw + start);
        if (len >= size) {
            len = size - 1;
        }
        memcpy(buf, raw + start, len);
        buf[len] = '\0';
        return 1;
    }
}

static void free_batch(Batch *b) {
    int i;
    if (b == NULL) {
        return;
    }
    if (b->students != NULL) {
        for (i = 0; i < b->student_count; i++) {
            free(b->students[i].attendance);
        }
        free(b->students);
    }
    b->students = NULL;
    b->student_count = 0;
    b->student_cap = 0;
}

static void free_class(CourseClass *c) {
    int i;
    if (c == NULL) {
        return;
    }
    if (c->batches != NULL) {
        for (i = 0; i < c->batch_count; i++) {
            free_batch(&c->batches[i]);
        }
        free(c->batches);
    }
    c->batches = NULL;
    c->batch_count = 0;
    c->batch_cap = 0;
}

static void free_system(AttendanceSystem *sys) {
    int i;
    if (sys == NULL) {
        return;
    }
    if (sys->classes != NULL) {
        for (i = 0; i < sys->class_count; i++) {
            free_class(&sys->classes[i]);
        }
        free(sys->classes);
    }
    sys->classes = NULL;
    sys->class_count = 0;
    sys->class_cap = 0;
    sys->active_class = 0;
    sys->active_batch = 0;
}

static CourseClass *add_class(AttendanceSystem *sys, const char *name) {
    CourseClass *c;
    if (sys->class_count >= sys->class_cap) {
        int new_cap = sys->class_cap == 0 ? 4 : sys->class_cap * 2;
        CourseClass *tmp = realloc(sys->classes, (size_t)new_cap * sizeof(CourseClass));
        if (!tmp) {
            return NULL;
        }
        sys->classes = tmp;
        sys->class_cap = new_cap;
    }
    c = &sys->classes[sys->class_count++];
    memset(c, 0, sizeof(*c));
    snprintf(c->name, MAX_NAME_LEN, "%s", name);
    return c;
}

static Batch *add_batch(CourseClass *c, const char *name, int sessions) {
    Batch *b;
    if (c->batch_count >= c->batch_cap) {
        int new_cap = c->batch_cap == 0 ? 4 : c->batch_cap * 2;
        Batch *tmp = realloc(c->batches, (size_t)new_cap * sizeof(Batch));
        if (!tmp) {
            return NULL;
        }
        c->batches = tmp;
        c->batch_cap = new_cap;
    }
    b = &c->batches[c->batch_count++];
    memset(b, 0, sizeof(*b));
    snprintf(b->name, MAX_NAME_LEN, "%s", name);
    b->sessions = sessions;
    return b;
}

static Student *add_student_slot(Batch *b) {
    Student *s;
    if (b->student_count >= b->student_cap) {
        int new_cap = b->student_cap == 0 ? 8 : b->student_cap * 2;
        Student *tmp = realloc(b->students, (size_t)new_cap * sizeof(Student));
        if (!tmp) {
            return NULL;
        }
        b->students = tmp;
        b->student_cap = new_cap;
    }
    s = &b->students[b->student_count];
    memset(s, 0, sizeof(*s));
    s->attendance = calloc((size_t)b->sessions, sizeof(int));
    if (!s->attendance) {
        return NULL;
    }
    b->student_count++;
    return s;
}

static CourseClass *get_active_class(AttendanceSystem *sys) {
    if (sys->class_count <= 0 || sys->active_class < 0 || sys->active_class >= sys->class_count) {
        return NULL;
    }
    return &sys->classes[sys->active_class];
}

static Batch *get_active_batch(AttendanceSystem *sys) {
    CourseClass *c = get_active_class(sys);
    if (!c || c->batch_count <= 0 || sys->active_batch < 0 || sys->active_batch >= c->batch_count) {
        return NULL;
    }
    return &c->batches[sys->active_batch];
}

static int count_present(const Student *s, int sessions) {
    int j, present = 0;
    for (j = 0; j < sessions; j++) {
        if (s->attendance[j] == 1) {
            present++;
        }
    }
    return present;
}

static float calc_batch_average(const Batch *b) {
    int i;
    float total = 0.0f;
    if (!b || b->student_count <= 0) {
        return 0.0f;
    }
    for (i = 0; i < b->student_count; i++) {
        total += b->students[i].percentage;
    }
    return total / (float)b->student_count;
}

static int count_below_75(const Batch *b) {
    int i, count = 0;
    if (!b) {
        return 0;
    }
    for (i = 0; i < b->student_count; i++) {
        if (b->students[i].percentage < 75.0f) {
            count++;
        }
    }
    return count;
}

static int find_roll_index(const Batch *b, int roll_num) {
    int i;
    for (i = 0; i < b->student_count; i++) {
        if (b->students[i].roll == roll_num) {
            return i;
        }
    }
    return -1;
}

static void print_banner(const char *subtitle) {
    print_rule(box_tl(), box_tr(), UI_WIDTH);
    print_centered_box_line("STUDENT ATTENDANCE ANALYZER", c_white(), UI_WIDTH);
    if (subtitle != NULL && subtitle[0] != '\0') {
        print_centered_box_line(subtitle, c_cyan(), UI_WIDTH);
    }
    print_rule(box_bl(), box_br(), UI_WIDTH);
}

static void print_dashboard_header(AttendanceSystem *sys) {
    CourseClass *c = get_active_class(sys);
    Batch *b = get_active_batch(sys);
    char line1[128];
    char line2[128];
    int pad;

    print_rule(box_tl(), box_tr(), UI_WIDTH);
    print_centered_box_line("STUDENT ATTENDANCE ANALYZER", c_white(), UI_WIDTH);
    print_rule(box_ml(), box_mr(), UI_WIDTH);

    snprintf(line1, sizeof(line1), "Class: %s  |  Batch: %s  |  Total Classes: %d",
             c ? c->name : "None", b ? b->name : "None", sys->class_count);
    pad = UI_WIDTH - 2 - (int)strlen(line1);
    printf("  %s%s%s  %sClass:%s %s%s%s  %s|%s  %sBatch:%s %s%s%s  %s|%s  %sTotal Classes:%s %s%d%s",
           c_cyan(), box_v(), c_reset(),
           c_gray(), c_reset(), c_white(), c ? c->name : "None", c_reset(),
           c_gray(), c_reset(),
           c_gray(), c_reset(), c_cyan(), b ? b->name : "None", c_reset(),
           c_gray(), c_reset(),
           c_gray(), c_reset(), c_white(), sys->class_count, c_reset());
    print_repeat(" ", pad > 0 ? pad : 0);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());

    if (b) {
        float avg = calc_batch_average(b);
        int below = count_below_75(b);
        snprintf(line2, sizeof(line2),
                 "Students: %d  |  Sessions: %d  |  Batch Avg: %.2f%%  |  Below 75%%: %d",
                 b->student_count, b->sessions, avg, below);
        pad = UI_WIDTH - 2 - (int)strlen(line2);
        printf("  %s%s%s  %sStudents:%s %s%d%s  %s|%s  %sSessions:%s %s%d%s  %s|%s  %sBatch Avg:%s %s%.2f%%%s  %s|%s  %sBelow 75%%:%s %s%d%s",
               c_cyan(), box_v(), c_reset(),
               c_gray(), c_reset(), c_white(), b->student_count, c_reset(),
               c_gray(), c_reset(),
               c_gray(), c_reset(), c_white(), b->sessions, c_reset(),
               c_gray(), c_reset(),
               c_gray(), c_reset(), pct_color(avg), avg, c_reset(),
               c_gray(), c_reset(),
               c_gray(), c_reset(), below > 0 ? c_red() : c_green(), below, c_reset());
        print_repeat(" ", pad > 0 ? pad : 0);
        printf("%s%s%s\n", c_cyan(), box_v(), c_reset());
    }

    print_rule(box_bl(), box_br(), UI_WIDTH);
}

static void print_saved_location(const char *filename) {
    char path[260];
    if (getcwd_compat(path, sizeof(path)) != NULL) {
        printf("\n  %s%s[OK]%s Saved %s%s%s in %s%s%s\n",
               c_bold(), c_green(), c_reset(),
               c_white(), filename, c_reset(),
               c_dim(), path, c_reset());
    } else {
        printf("\n  %s%s[OK]%s Saved %s%s%s\n",
               c_bold(), c_green(), c_reset(),
               c_white(), filename, c_reset());
    }
}

static int save_txt(const char *filename, const AttendanceSystem *sys) {
    int ci, bi, si, k;
    FILE *fp = fopen(filename, "w");
    if (fp == NULL) {
        print_msg_err("Could not save TXT file.");
        return 0;
    }

    fprintf(fp, "===== STUDENT ATTENDANCE SYSTEM =====\n");
    fprintf(fp, "Classes: %d\n\n", sys->class_count);

    for (ci = 0; ci < sys->class_count; ci++) {
        const CourseClass *c = &sys->classes[ci];
        fprintf(fp, "[CLASS]\n");
        fprintf(fp, "ClassName: %s\n", c->name);
        fprintf(fp, "Batches: %d\n\n", c->batch_count);

        for (bi = 0; bi < c->batch_count; bi++) {
            const Batch *b = &c->batches[bi];
            fprintf(fp, "[BATCH]\n");
            fprintf(fp, "BatchName: %s\n", b->name);
            fprintf(fp, "Sessions: %d\n", b->sessions);
            fprintf(fp, "Students: %d\n", b->student_count);

            for (si = 0; si < b->student_count; si++) {
                const Student *s = &b->students[si];
                fprintf(fp, "Roll: %d\n", s->roll);
                fprintf(fp, "Name: %s\n", s->name);
                fprintf(fp, "Attendance:");
                for (k = 0; k < b->sessions; k++) {
                    fprintf(fp, " %d", s->attendance[k]);
                }
                fprintf(fp, "\n");
                fprintf(fp, "Percentage: %.2f%%\n", s->percentage);
                fprintf(fp, "-------------------------------------\n");
            }
            fprintf(fp, "\n");
        }
    }

    if (ferror(fp)) {
        print_msg_err("Failed while writing TXT file.");
        fclose(fp);
        return 0;
    }
    if (fclose(fp) != 0) {
        print_msg_err("Failed to close TXT file.");
        return 0;
    }

    print_saved_location(filename);
    return 1;
}

static int read_file_line(FILE *fp, char *buf, size_t size) {
    if (fgets(buf, (int)size, fp) == NULL) {
        return 0;
    }
    if (strchr(buf, '\n') == NULL) {
        drain_line(fp);
    }
    trim_newline(buf);
    return 1;
}

static int read_nonblank_file_line(FILE *fp, char *buf, size_t size) {
    while (read_file_line(fp, buf, size)) {
        size_t i = 0;
        while (buf[i] != '\0' && isspace((unsigned char)buf[i])) {
            i++;
        }
        if (buf[i] != '\0') {
            return 1;
        }
    }
    return 0;
}

static int load_txt(const char *filename, AttendanceSystem *sys) {
    FILE *fp = fopen(filename, "r");
    char line[1024];
    int class_count = 0;
    int ci, bi, si, k;

    if (fp == NULL) {
        return 0;
    }

    if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
        strcmp(line, "===== STUDENT ATTENDANCE SYSTEM =====") != 0) {
        fclose(fp);
        return 0;
    }

    if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
        strncmp(line, "Classes: ", 9) != 0 ||
        !parse_int_line(line + 9, &class_count) || class_count <= 0) {
        fclose(fp);
        return 0;
    }

    for (ci = 0; ci < class_count; ci++) {
        CourseClass *c;
        int batch_count = 0;

        if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
            strcmp(line, "[CLASS]") != 0) {
            free_system(sys);
            fclose(fp);
            return 0;
        }

        if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
            strncmp(line, "ClassName: ", 11) != 0 || line[11] == '\0') {
            free_system(sys);
            fclose(fp);
            return 0;
        }

        c = add_class(sys, line + 11);
        if (!c) {
            free_system(sys);
            fclose(fp);
            return 0;
        }

        if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
            strncmp(line, "Batches: ", 9) != 0 ||
            !parse_int_line(line + 9, &batch_count) || batch_count < 0) {
            free_system(sys);
            fclose(fp);
            return 0;
        }

        for (bi = 0; bi < batch_count; bi++) {
            Batch *b;
            char bname[MAX_NAME_LEN];
            int sessions = 0;
            int student_count = 0;

            if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                strcmp(line, "[BATCH]") != 0) {
                free_system(sys);
                fclose(fp);
                return 0;
            }

            if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                strncmp(line, "BatchName: ", 11) != 0 || line[11] == '\0') {
                free_system(sys);
                fclose(fp);
                return 0;
            }
            snprintf(bname, sizeof(bname), "%s", line + 11);

            if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                strncmp(line, "Sessions: ", 10) != 0 ||
                !parse_int_line(line + 10, &sessions) || sessions <= 0) {
                free_system(sys);
                fclose(fp);
                return 0;
            }

            if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                strncmp(line, "Students: ", 10) != 0 ||
                !parse_int_line(line + 10, &student_count) || student_count < 0) {
                free_system(sys);
                fclose(fp);
                return 0;
            }

            b = add_batch(c, bname, sessions);
            if (!b) {
                free_system(sys);
                fclose(fp);
                return 0;
            }

            for (si = 0; si < student_count; si++) {
                Student *s = add_student_slot(b);
                const char *p;
                int present = 0;

                if (!s) {
                    free_system(sys);
                    fclose(fp);
                    return 0;
                }

                if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                    strncmp(line, "Roll: ", 6) != 0 ||
                    !parse_int_line(line + 6, &s->roll)) {
                    free_system(sys);
                    fclose(fp);
                    return 0;
                }

                if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                    strncmp(line, "Name: ", 6) != 0 || line[6] == '\0') {
                    free_system(sys);
                    fclose(fp);
                    return 0;
                }
                snprintf(s->name, MAX_NAME_LEN, "%s", line + 6);

                if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                    strncmp(line, "Attendance:", 11) != 0) {
                    free_system(sys);
                    fclose(fp);
                    return 0;
                }

                p = line + 11;
                for (k = 0; k < sessions; k++) {
                    char *endptr;
                    long val;
                    while (*p != '\0' && isspace((unsigned char)*p)) {
                        p++;
                    }
                    if (*p == '\0') {
                        free_system(sys);
                        fclose(fp);
                        return 0;
                    }
                    errno = 0;
                    val = strtol(p, &endptr, 10);
                    if (errno == ERANGE || endptr == p || (val != 0 && val != 1)) {
                        free_system(sys);
                        fclose(fp);
                        return 0;
                    }
                    s->attendance[k] = (int)val;
                    if (val == 1) {
                        present++;
                    }
                    p = endptr;
                }
                s->percentage = ((float)present / (float)sessions) * 100.0f;

                if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                    strncmp(line, "Percentage:", 11) != 0) {
                    free_system(sys);
                    fclose(fp);
                    return 0;
                }

                if (!read_nonblank_file_line(fp, line, sizeof(line)) ||
                    line[0] != '-') {
                    free_system(sys);
                    fclose(fp);
                    return 0;
                }
            }
        }
    }

    fclose(fp);
    sys->active_class = 0;
    sys->active_batch = 0;
    return 1;
}

static void write_csv_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    while (*s != '\0') {
        if (*s == '"') {
            fputs("\"\"", fp);
        } else {
            fputc(*s, fp);
        }
        s++;
    }
    fputc('"', fp);
}

static int export_csv(const char *filename, AttendanceSystem *sys) {
    CourseClass *c = get_active_class(sys);
    Batch *b = get_active_batch(sys);
    int i, j;
    FILE *fp;

    if (!c || !b) {
        print_msg_warn("No active batch selected to export.");
        return 0;
    }

    fp = fopen(filename, "w");
    if (fp == NULL) {
        print_msg_err("Could not export CSV file.");
        return 0;
    }

    fprintf(fp, "Class,Batch,Roll Number,Name");
    for (j = 0; j < b->sessions; j++) {
        fprintf(fp, ",Session %d", j + 1);
    }
    fprintf(fp, ",Attendance (%%)\n");

    for (i = 0; i < b->student_count; i++) {
        const Student *s = &b->students[i];
        write_csv_escaped(fp, c->name);
        fputc(',', fp);
        write_csv_escaped(fp, b->name);
        fprintf(fp, ",%d,", s->roll);
        write_csv_escaped(fp, s->name);
        for (j = 0; j < b->sessions; j++) {
            fprintf(fp, ",%s", s->attendance[j] == 1 ? "Present" : "Absent");
        }
        fprintf(fp, ",%.2f\n", s->percentage);
    }

    if (ferror(fp)) {
        print_msg_err("Failed while writing CSV file.");
        fclose(fp);
        return 0;
    }
    if (fclose(fp) != 0) {
        print_msg_err("Failed to close CSV file.");
        return 0;
    }

    print_saved_location(filename);
    return 1;
}

static int add_students_to_batch(Batch *b, int count) {
    int i, j;
    int start_idx = b->student_count;

    for (i = 0; i < count; i++) {
        Student *s = add_student_slot(b);
        int present = 0;
        if (!s) {
            print_msg_err("Memory allocation failed!");
            return 0;
        }

        printf("\n  %s%s-- New Student %d of %d (Total in batch: %d) --%s\n",
               c_bold(), c_cyan(), i + 1, count, start_idx + i + 1, c_reset());

        for (;;) {
            if (!read_int("Enter Roll Number: ", &s->roll)) {
                b->student_count--;
                free(s->attendance);
                return 0;
            }
            /* Check against earlier students in this batch */
            {
                int dup = 0;
                int k;
                for (k = 0; k < b->student_count - 1; k++) {
                    if (b->students[k].roll == s->roll) {
                        dup = 1;
                        break;
                    }
                }
                if (!dup) {
                    break;
                }
            }
            print_msg_warn("That roll number already exists in this batch.");
        }

        if (!read_nonempty_line("Enter Name: ", s->name, MAX_NAME_LEN)) {
            b->student_count--;
            free(s->attendance);
            return 0;
        }

        for (j = 0; j < b->sessions; j++) {
            char prompt[64];
            snprintf(prompt, sizeof(prompt), "Session %d (1=Present, 0=Absent): ", j + 1);
            if (!read_int_range(prompt, 0, 1, &s->attendance[j])) {
                b->student_count--;
                free(s->attendance);
                return 0;
            }
            if (s->attendance[j] == 1) {
                present++;
            }
        }

        s->percentage = ((float)present / (float)b->sessions) * 100.0f;
    }

    return 1;
}

static int setup_initial_system(AttendanceSystem *sys) {
    char class_name[MAX_NAME_LEN];
    char batch_name[MAX_NAME_LEN];
    int sessions, count;
    CourseClass *c;
    Batch *b;

    clear_screen();
    print_banner("INITIAL SETUP");
    printf("\n");

    if (!read_nonempty_line("Enter Class/Subject Name (e.g., Maths, C): ", class_name, sizeof(class_name))) {
        return 0;
    }
    if (!read_nonempty_line("Enter Batch Name (e.g., Batch A, Morning): ", batch_name, sizeof(batch_name))) {
        return 0;
    }
    if (!read_int_min("Enter number of sessions: ", 1, &sessions)) {
        return 0;
    }
    if (!read_int_min("Enter number of students to add now: ", 1, &count)) {
        return 0;
    }

    c = add_class(sys, class_name);
    if (!c) {
        return 0;
    }
    b = add_batch(c, batch_name, sessions);
    if (!b) {
        return 0;
    }

    if (!add_students_to_batch(b, count)) {
        return 0;
    }

    sys->active_class = 0;
    sys->active_batch = 0;
    return 1;
}

static void show_report(AttendanceSystem *sys) {
    Batch *b = get_active_batch(sys);
    int i;

    clear_screen();
    print_dashboard_header(sys);
    if (!b || b->student_count == 0) {
        print_msg_warn("No students in the active batch yet.");
        return;
    }

    printf("\n  %s%sATTENDANCE REPORT%s\n", c_bold(), c_white(), c_reset());
    print_rule(box_tl(), box_tr(), UI_WIDTH);
    printf("  %s%s%s %-6s %s %-20s %s %-8s %s %-7s %s %-10s %s %-6s %s%s%s\n",
           c_cyan(), box_v(), c_bold(),
           "Roll", box_v(), "Name", box_v(), "Present", box_v(), "Percent", box_v(), "Progress", box_v(), "Status",
           c_cyan(), box_v(), c_reset());
    print_rule(box_ml(), box_mr(), UI_WIDTH);

    for (i = 0; i < b->student_count; i++) {
        const Student *s = &b->students[i];
        int present = count_present(s, b->sessions);
        float pct = s->percentage;
        const char *pcol = pct_color(pct);
        const char *status = (pct >= 75.0f) ? "OK" : "LOW";
        const char *scol = (pct >= 75.0f) ? c_green() : c_red();
        char pres_buf[16];

        snprintf(pres_buf, sizeof(pres_buf), "%d/%d", present, b->sessions);

        printf("  %s%s%s %s%-6d%s %s%s%s %-20.20s %s%s%s %-8s %s%s%s %s%6.2f%%%s %s%s%s ",
               c_cyan(), box_v(), c_reset(),
               c_cyan(), s->roll, c_reset(),
               c_gray(), box_v(), c_reset(),
               s->name,
               c_gray(), box_v(), c_reset(),
               pres_buf,
               c_gray(), box_v(), c_reset(),
               pcol, pct, c_reset(),
               c_gray(), box_v(), c_reset());
        print_progress_bar(pct, 10);
        printf(" %s%s%s %s%-6s%s %s%s%s\n",
               c_gray(), box_v(), c_reset(),
               scol, status, c_reset(),
               c_cyan(), box_v(), c_reset());
    }

    print_rule(box_bl(), box_br(), UI_WIDTH);
}

static void show_below_75(AttendanceSystem *sys) {
    Batch *b = get_active_batch(sys);
    int i;
    int found = 0;

    clear_screen();
    print_dashboard_header(sys);
    if (!b || b->student_count == 0) {
        print_msg_warn("No students in the active batch yet.");
        return;
    }

    printf("\n  %s%sSTUDENTS BELOW 75%% ATTENDANCE%s\n", c_bold(), c_red(), c_reset());
    print_rule(box_tl(), box_tr(), UI_WIDTH);
    printf("  %s%s%s %-6s %s %-24s %s %-9s %s %-9s %s %-12s %s%s%s\n",
           c_cyan(), box_v(), c_bold(),
           "Roll", box_v(), "Name", box_v(), "Present", box_v(), "Current", box_v(), "Shortfall",
           c_cyan(), box_v(), c_reset());
    print_rule(box_ml(), box_mr(), UI_WIDTH);

    for (i = 0; i < b->student_count; i++) {
        const Student *s = &b->students[i];
        if (s->percentage < 75.0f) {
            int present = count_present(s, b->sessions);
            float pct = s->percentage;
            float gap = 75.0f - pct;
            char pres_buf[16];
            char pct_buf[16];
            char gap_buf[16];

            snprintf(pres_buf, sizeof(pres_buf), "%d/%d", present, b->sessions);
            snprintf(pct_buf, sizeof(pct_buf), "%.2f%%", pct);
            snprintf(gap_buf, sizeof(gap_buf), "-%.2f%%", gap);

            printf("  %s%s%s %s%-6d%s %s%s%s %-24.24s %s%s%s %-9s %s%s%s %s%-9s%s %s%s%s %s%-12s%s %s%s%s\n",
                   c_cyan(), box_v(), c_reset(),
                   c_cyan(), s->roll, c_reset(),
                   c_gray(), box_v(), c_reset(),
                   s->name,
                   c_gray(), box_v(), c_reset(),
                   pres_buf,
                   c_gray(), box_v(), c_reset(),
                   pct_color(pct), pct_buf, c_reset(),
                   c_gray(), box_v(), c_reset(),
                   c_red(), gap_buf, c_reset(),
                   c_cyan(), box_v(), c_reset());
            found = 1;
        }
    }

    if (!found) {
        const char *ok_msg = "All students have 75% or above attendance!";
        int pad = UI_WIDTH - 2 - (int)strlen(ok_msg);
        printf("  %s%s%s  %s%s%s",
               c_cyan(), box_v(), c_reset(), c_green(), ok_msg, c_reset());
        print_repeat(" ", pad > 0 ? pad : 0);
        printf("%s%s%s\n", c_cyan(), box_v(), c_reset());
    }

    print_rule(box_bl(), box_br(), UI_WIDTH);
}

static void print_student_card(const Student *s, int sessions) {
    int j;
    int present = count_present(s, sessions);
    float pct = s->percentage;
    char buf[128];
    int pad;

    printf("\n");
    print_rule(box_tl(), box_tr(), UI_WIDTH);
    print_centered_box_line("STUDENT RECORD", c_white(), UI_WIDTH);
    print_rule(box_ml(), box_mr(), UI_WIDTH);

    snprintf(buf, sizeof(buf), "Roll Number: %d", s->roll);
    pad = UI_WIDTH - 2 - (int)strlen(buf);
    printf("  %s%s%s  %sRoll Number:%s %s%d%s",
           c_cyan(), box_v(), c_reset(), c_gray(), c_reset(), c_cyan(), s->roll, c_reset());
    print_repeat(" ", pad > 0 ? pad : 0);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());

    snprintf(buf, sizeof(buf), "Name:        %s", s->name);
    pad = UI_WIDTH - 2 - (int)strlen(buf);
    printf("  %s%s%s  %sName:%s        %s%s%s",
           c_cyan(), box_v(), c_reset(), c_gray(), c_reset(), c_white(), s->name, c_reset());
    print_repeat(" ", pad > 0 ? pad : 0);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());

    snprintf(buf, sizeof(buf), "Attended:    %d / %d sessions", present, sessions);
    pad = UI_WIDTH - 2 - (int)strlen(buf);
    printf("  %s%s%s  %sAttended:%s    %d / %d sessions",
           c_cyan(), box_v(), c_reset(), c_gray(), c_reset(), present, sessions);
    print_repeat(" ", pad > 0 ? pad : 0);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());

    {
        const char *tag = pct >= 75.0f ? "ELIGIBLE" : "BELOW 75%";
        char pct_str[16];
        snprintf(pct_str, sizeof(pct_str), "%6.2f%%", pct);
        pad = UI_WIDTH - 2 - (13 + (int)strlen(pct_str) + 2 + 20 + 2 + 1 + (int)strlen(tag) + 1);
        printf("  %s%s%s  %sPercentage:%s  %s%s%s  ",
               c_cyan(), box_v(), c_reset(), c_gray(), c_reset(), pct_color(pct), pct_str, c_reset());
        print_progress_bar(pct, 20);
        printf("  %s[%s]%s",
               pct >= 75.0f ? c_green() : c_red(), tag, c_reset());
        print_repeat(" ", pad > 0 ? pad : 0);
        printf("%s%s%s\n", c_cyan(), box_v(), c_reset());
    }

    {
        int col = 15;
        printf("  %s%s%s  %sSessions:%s    ", c_cyan(), box_v(), c_reset(), c_gray(), c_reset());
        for (j = 0; j < sessions; j++) {
            char tok[24];
            int tlen = snprintf(tok, sizeof(tok), "S%d:[%s] ", j + 1, s->attendance[j] == 1 ? "P" : "A");
            if (col + tlen > UI_WIDTH - 1) {
                print_repeat(" ", UI_WIDTH - col);
                printf("%s%s%s\n  %s%s%s               ",
                       c_cyan(), box_v(), c_reset(), c_cyan(), box_v(), c_reset());
                col = 15;
            }
            printf("S%d:%s[%s]%s ",
                   j + 1,
                   s->attendance[j] == 1 ? c_green() : c_red(),
                   s->attendance[j] == 1 ? "P" : "A",
                   c_reset());
            col += tlen;
        }
        print_repeat(" ", UI_WIDTH - col > 0 ? UI_WIDTH - col : 0);
        printf("%s%s%s\n", c_cyan(), box_v(), c_reset());
    }

    print_rule(box_bl(), box_br(), UI_WIDTH);
}

static void search_student(AttendanceSystem *sys) {
    Batch *b = get_active_batch(sys);
    int roll_num, idx;

    clear_screen();
    print_dashboard_header(sys);
    if (!b || b->student_count == 0) {
        print_msg_warn("No students in the active batch yet.");
        return;
    }

    printf("\n  %s%sSEARCH STUDENT%s\n\n", c_bold(), c_white(), c_reset());
    if (!read_int("Enter Roll Number to search: ", &roll_num)) {
        return;
    }

    idx = find_roll_index(b, roll_num);
    if (idx < 0) {
        print_msg_err("Student not found in active batch!");
        return;
    }

    print_student_card(&b->students[idx], b->sessions);
}

static void show_batch_analytics(AttendanceSystem *sys) {
    Batch *b = get_active_batch(sys);
    int i;
    int highest = 0;
    int lowest = 0;
    int below, eligible;
    float avg;
    char buf[160];
    int pad;

    clear_screen();
    print_dashboard_header(sys);
    if (!b || b->student_count == 0) {
        print_msg_warn("No students in the active batch yet.");
        return;
    }

    below = count_below_75(b);
    eligible = b->student_count - below;
    avg = calc_batch_average(b);

    for (i = 1; i < b->student_count; i++) {
        if (b->students[i].percentage > b->students[highest].percentage) {
            highest = i;
        }
        if (b->students[i].percentage < b->students[lowest].percentage) {
            lowest = i;
        }
    }

    printf("\n");
    print_rule(box_tl(), box_tr(), UI_WIDTH);
    print_centered_box_line("BATCH ANALYTICS", c_white(), UI_WIDTH);
    print_rule(box_ml(), box_mr(), UI_WIDTH);

    {
        char avg_str[16];
        snprintf(avg_str, sizeof(avg_str), "%6.2f%%", avg);
        pad = UI_WIDTH - 2 - (17 + (int)strlen(avg_str) + 2 + 20);
        printf("  %s%s%s  %sBatch Average:%s   %s%s%s  ",
               c_cyan(), box_v(), c_reset(), c_gray(), c_reset(), pct_color(avg), avg_str, c_reset());
        print_progress_bar(avg, 20);
        print_repeat(" ", pad > 0 ? pad : 0);
        printf("%s%s%s\n", c_cyan(), box_v(), c_reset());
    }

    snprintf(buf, sizeof(buf), "Eligible (>=75%%): %d   Below 75%%: %d", eligible, below);
    pad = UI_WIDTH - 2 - (int)strlen(buf);
    printf("  %s%s%s  %sEligible (>=75%%):%s %s%d%s   %sBelow 75%%:%s %s%d%s",
           c_cyan(), box_v(), c_reset(),
           c_gray(), c_reset(), c_green(), eligible, c_reset(),
           c_gray(), c_reset(), below > 0 ? c_red() : c_green(), below, c_reset());
    print_repeat(" ", pad > 0 ? pad : 0);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());

    print_rule(box_ml(), box_mr(), UI_WIDTH);

    snprintf(buf, sizeof(buf), "Highest:  %s (Roll %d) - %.2f%%",
             b->students[highest].name, b->students[highest].roll, b->students[highest].percentage);
    pad = UI_WIDTH - 2 - (int)strlen(buf);
    printf("  %s%s%s  %sHighest:%s  %s%s%s (Roll %s%d%s) - %s%.2f%%%s",
           c_cyan(), box_v(), c_reset(),
           c_green(), c_reset(),
           c_white(), b->students[highest].name, c_reset(),
           c_cyan(), b->students[highest].roll, c_reset(),
           c_green(), b->students[highest].percentage, c_reset());
    print_repeat(" ", pad > 0 ? pad : 0);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());

    snprintf(buf, sizeof(buf), "Lowest:   %s (Roll %d) - %.2f%%",
             b->students[lowest].name, b->students[lowest].roll, b->students[lowest].percentage);
    pad = UI_WIDTH - 2 - (int)strlen(buf);
    printf("  %s%s%s  %sLowest:%s   %s%s%s (Roll %s%d%s) - %s%.2f%%%s",
           c_cyan(), box_v(), c_reset(),
           c_red(), c_reset(),
           c_white(), b->students[lowest].name, c_reset(),
           c_cyan(), b->students[lowest].roll, c_reset(),
           pct_color(b->students[lowest].percentage), b->students[lowest].percentage, c_reset());
    print_repeat(" ", pad > 0 ? pad : 0);
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());

    print_rule(box_bl(), box_br(), UI_WIDTH);
}

static void add_more_students_ui(AttendanceSystem *sys) {
    Batch *b = get_active_batch(sys);
    int count = 0;

    clear_screen();
    print_dashboard_header(sys);
    if (!b) {
        print_msg_warn("No active batch selected.");
        return;
    }

    printf("\n  %s%sADD MORE STUDENTS%s\n\n", c_bold(), c_white(), c_reset());
    if (!read_int_min("How many students to add? ", 1, &count)) {
        return;
    }

    if (add_students_to_batch(b, count)) {
        print_msg_ok("Students added.");
        save_txt(DATA_FILE, sys);
    }
}

static void update_student_attendance(AttendanceSystem *sys) {
    Batch *b = get_active_batch(sys);
    int roll_num, idx, j, present = 0;
    Student *s;

    clear_screen();
    print_dashboard_header(sys);
    if (!b || b->student_count == 0) {
        print_msg_warn("No students in the active batch yet.");
        return;
    }

    printf("\n  %s%sUPDATE STUDENT ATTENDANCE%s\n\n", c_bold(), c_white(), c_reset());
    if (!read_int("Enter Roll Number to update: ", &roll_num)) {
        return;
    }

    idx = find_roll_index(b, roll_num);
    if (idx < 0) {
        print_msg_err("Student not found!");
        return;
    }

    s = &b->students[idx];
    print_student_card(s, b->sessions);
    printf("\n  %sEnter updated attendance for %s:%s\n", c_cyan(), s->name, c_reset());

    for (j = 0; j < b->sessions; j++) {
        char prompt[64];
        snprintf(prompt, sizeof(prompt), "Session %d (1=Present, 0=Absent): ", j + 1);
        if (!read_int_range(prompt, 0, 1, &s->attendance[j])) {
            return;
        }
        if (s->attendance[j] == 1) {
            present++;
        }
    }

    s->percentage = ((float)present / (float)b->sessions) * 100.0f;
    print_msg_ok("Attendance updated.");
    save_txt(DATA_FILE, sys);
}

static void manage_classes_batches(AttendanceSystem *sys) {
    int choice = -1;
    for (;;) {
        int i;
        CourseClass *active_c = get_active_class(sys);

        clear_screen();
        print_dashboard_header(sys);
        printf("\n  %s%sCLASSES & BATCHES%s\n", c_bold(), c_white(), c_reset());

        for (i = 0; i < sys->class_count; i++) {
            const CourseClass *c = &sys->classes[i];
            int j;
            printf("  %s[%d]%s %s%s%s%s\n",
                   c_cyan(), i + 1, c_reset(),
                   c_white(), c->name, c_reset(),
                   (i == sys->active_class) ? " (Active)" : "");
            for (j = 0; j < c->batch_count; j++) {
                const Batch *b = &c->batches[j];
                printf("      %s- [%d.%d]%s %s (%d students, %d sessions)%s\n",
                       c_gray(), i + 1, j + 1, c_reset(),
                       b->name, b->student_count, b->sessions,
                       (i == sys->active_class && j == sys->active_batch) ? " *" : "");
            }
        }

        printf("\n");
        print_rule(box_tl(), box_tr(), UI_WIDTH);
        printf("  %s%s%s  %s[1]%s Switch Active Class/Batch   %s[4]%s Rename Active Class\n",
               c_cyan(), box_v(), c_reset(), c_cyan(), c_reset(), c_yellow(), c_reset());
        printf("  %s%s%s  %s[2]%s Add New Class               %s[5]%s Rename Active Batch\n",
               c_cyan(), box_v(), c_reset(), c_green(), c_reset(), c_yellow(), c_reset());
        printf("  %s%s%s  %s[3]%s Add Batch to Active Class   %s[0]%s Back to Main Menu\n",
               c_cyan(), box_v(), c_reset(), c_green(), c_reset(), c_red(), c_reset());
        print_rule(box_bl(), box_br(), UI_WIDTH);
        printf("\n");

        if (!read_int_range("Select an option: ", 0, 5, &choice)) {
            return;
        }

        if (choice == 0) {
            return;
        } else if (choice == 1) {
            int ci, bi;
            if (!read_int_range("Enter Class number: ", 1, sys->class_count, &ci)) {
                continue;
            }
            if (sys->classes[ci - 1].batch_count <= 0) {
                print_msg_warn("That class has no batches yet.");
                wait_for_enter();
                continue;
            }
            if (!read_int_range("Enter Batch number: ", 1, sys->classes[ci - 1].batch_count, &bi)) {
                continue;
            }
            sys->active_class = ci - 1;
            sys->active_batch = bi - 1;
            print_msg_ok("Switched active class/batch.");
            wait_for_enter();
        } else if (choice == 2) {
            char cname[MAX_NAME_LEN];
            char bname[MAX_NAME_LEN];
            int sessions, count;
            CourseClass *nc;
            Batch *nb;
            if (!read_nonempty_line("New Class/Subject Name: ", cname, sizeof(cname))) {
                continue;
            }
            if (!read_nonempty_line("Initial Batch Name: ", bname, sizeof(bname))) {
                continue;
            }
            if (!read_int_min("Number of sessions: ", 1, &sessions)) {
                continue;
            }
            if (!read_int_min("Initial students (0 or more): ", 0, &count)) {
                continue;
            }
            nc = add_class(sys, cname);
            if (!nc) {
                print_msg_err("Memory allocation failed.");
                wait_for_enter();
                continue;
            }
            nb = add_batch(nc, bname, sessions);
            if (!nb) {
                print_msg_err("Memory allocation failed.");
                wait_for_enter();
                continue;
            }
            if (count > 0) {
                add_students_to_batch(nb, count);
            }
            sys->active_class = sys->class_count - 1;
            sys->active_batch = 0;
            save_txt(DATA_FILE, sys);
            wait_for_enter();
        } else if (choice == 3) {
            char bname[MAX_NAME_LEN];
            int sessions, count;
            Batch *nb;
            if (!active_c) {
                print_msg_warn("No active class.");
                wait_for_enter();
                continue;
            }
            if (!read_nonempty_line("New Batch Name: ", bname, sizeof(bname))) {
                continue;
            }
            if (!read_int_min("Number of sessions: ", 1, &sessions)) {
                continue;
            }
            if (!read_int_min("Initial students (0 or more): ", 0, &count)) {
                continue;
            }
            nb = add_batch(active_c, bname, sessions);
            if (!nb) {
                print_msg_err("Memory allocation failed.");
                wait_for_enter();
                continue;
            }
            if (count > 0) {
                add_students_to_batch(nb, count);
            }
            sys->active_batch = active_c->batch_count - 1;
            save_txt(DATA_FILE, sys);
            wait_for_enter();
        } else if (choice == 4) {
            char cname[MAX_NAME_LEN];
            if (active_c && read_nonempty_line("New Class Name: ", cname, sizeof(cname))) {
                snprintf(active_c->name, MAX_NAME_LEN, "%s", cname);
                save_txt(DATA_FILE, sys);
                wait_for_enter();
            }
        } else if (choice == 5) {
            Batch *active_b = get_active_batch(sys);
            char bname[MAX_NAME_LEN];
            if (active_b && read_nonempty_line("New Batch Name: ", bname, sizeof(bname))) {
                snprintf(active_b->name, MAX_NAME_LEN, "%s", bname);
                save_txt(DATA_FILE, sys);
                wait_for_enter();
            }
        }
    }
}

static void print_menu_row(int num1, const char *col1, const char *label1,
                           int num2, const char *col2, const char *label2) {
    printf("  %s%s%s  %s[%d]%s %-26s  ",
           c_cyan(), box_v(), c_reset(), col1, num1, c_reset(), label1);
    if (num2 >= 0) {
        printf("%s[%d]%s %-36s", col2, num2, c_reset(), label2);
    } else {
        print_repeat(" ", 40);
    }
    printf("%s%s%s\n", c_cyan(), box_v(), c_reset());
}

static void print_menu(AttendanceSystem *sys) {
    char txt_label[48];
    char csv_label[48];
    snprintf(txt_label, sizeof(txt_label), "Save Data to TXT (%s)", DATA_FILE);
    snprintf(csv_label, sizeof(csv_label), "Export Batch to CSV (%s)", CSV_FILE);

    clear_screen();
    print_dashboard_header(sys);
    printf("\n");
    print_rule(box_tl(), box_tr(), UI_WIDTH);
    print_centered_box_line("MAIN MENU", c_white(), UI_WIDTH);
    print_rule(box_ml(), box_mr(), UI_WIDTH);

    print_menu_row(1, c_cyan(),    "View Attendance Report",    6, c_cyan(),    "Update Student Attendance");
    print_menu_row(2, c_yellow(),  "Students Below 75%",        7, c_magenta(), "Manage Classes & Batches");
    print_menu_row(3, c_cyan(),    "Search Student",            8, c_green(),   txt_label);
    print_menu_row(4, c_cyan(),    "Batch Analytics",           9, c_blue(),    csv_label);
    print_menu_row(5, c_green(),   "Add More Students",         0, c_red(),     "Exit");

    print_rule(box_bl(), box_br(), UI_WIDTH);
    printf("\n");
}

int main(void) {
    AttendanceSystem sys;
    FILE *probe;
    int loaded = 0;
    int choice = -1;

    init_console();
    memset(&sys, 0, sizeof(sys));

    clear_screen();
    print_banner("CLASSES, BATCHES & TXT PERSISTENCE");

    probe = fopen(DATA_FILE, "r");
    if (probe != NULL) {
        int load_choice = 0;
        fclose(probe);
        printf("\n  %sFound existing data in %s%s%s.%s\n",
               c_cyan(), c_white(), DATA_FILE, c_cyan(), c_reset());
        if (!read_int_range("Load saved data? (1=Yes, 0=No, start fresh): ", 0, 1, &load_choice)) {
            return 0;
        }
        if (load_choice == 1) {
            if (load_txt(DATA_FILE, &sys)) {
                char msg[96];
                snprintf(msg, sizeof(msg), "Loaded %d class(es) from %s.", sys.class_count, DATA_FILE);
                print_msg_ok(msg);
                wait_for_enter();
                loaded = 1;
            } else {
                print_msg_warn("Could not parse attendance.txt (old or invalid format). Starting fresh.");
                wait_for_enter();
            }
        }
    }

    if (!loaded) {
        if (!setup_initial_system(&sys)) {
            print_msg_warn("Setup cancelled.");
            free_system(&sys);
            return 1;
        }
        save_txt(DATA_FILE, &sys);
        wait_for_enter();
    }

    for (;;) {
        print_menu(&sys);
        if (!read_int("Select an option: ", &choice)) {
            break;
        }

        switch (choice) {
            case 1:
                show_report(&sys);
                wait_for_enter();
                break;
            case 2:
                show_below_75(&sys);
                wait_for_enter();
                break;
            case 3:
                search_student(&sys);
                wait_for_enter();
                break;
            case 4:
                show_batch_analytics(&sys);
                wait_for_enter();
                break;
            case 5:
                add_more_students_ui(&sys);
                wait_for_enter();
                break;
            case 6:
                update_student_attendance(&sys);
                wait_for_enter();
                break;
            case 7:
                manage_classes_batches(&sys);
                break;
            case 8:
                save_txt(DATA_FILE, &sys);
                wait_for_enter();
                break;
            case 9:
                export_csv(CSV_FILE, &sys);
                wait_for_enter();
                break;
            case 0:
                printf("\n  %sGoodbye!%s\n", c_cyan(), c_reset());
                free_system(&sys);
                return 0;
            default:
                print_msg_warn("Invalid option. Choose 0 through 9.");
                wait_for_enter();
                break;
        }
    }

    free_system(&sys);
    return 0;
}
