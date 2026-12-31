#include "../loader/prefs/report_client.h"
#include <assert.h>

int main(int argc, char **argv)
{
    if (argc == 3) {
        assert(!strcmp(argv[1], "report") && !strcmp(argv[2], "-"));
        char note[32];
        assert(fgets(note, sizeof note, stdin));
        if (!strcmp(note, "fail")) {
            puts("error 429");
            return 1;
        }
        assert(!strcmp(note, "a 'quoted' note"));
        puts("WK6-123");
        return 0;
    }
    char answer[32];
    FILE *note = tmpfile();
    assert(note && fputs("a 'quoted' note", note) >= 0 && !fflush(note));
    assert(w6_report_run(argv[0], fileno(note), answer, sizeof answer) == 0);
    assert(!strcmp(answer, "WK6-123"));
    assert(w6_report_run(argv[0], fileno(note), answer, 5) == -1 && !answer[0]);
    assert(w6_report_run("/missing/webkit6-report", fileno(note), answer, sizeof answer) == -1);
    fclose(note);
    note = tmpfile();
    assert(note && fputs("fail", note) >= 0 && !fflush(note));
    assert(w6_report_run(argv[0], fileno(note), answer, sizeof answer) == 1);
    assert(!strcmp(answer, "error 429"));
    fclose(note);
    return 0;
}
