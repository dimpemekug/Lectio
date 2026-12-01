/* A small test runner for the C tests: named cases, checks that report and
 * go on (one run shows every failure), a summary and the exit code.
 *
 *   static void una_posizione_si_rilegge(void) { CHECK(x == 1); }
 *   int main(void) {
 *       RUN("Una posizione salvata si rilegge uguale", una_posizione_si_rilegge);
 *       return test_summary("pos");
 *   } */
#ifndef CHECK_H
#define CHECK_H

#define CHECK(cond) check_true(!!(cond), #cond, __FILE__, __LINE__)
#define CHECK_EQ_INT(a, b) check_eq_int((long)(a), (long)(b), #a " == " #b, __FILE__, __LINE__)
#define CHECK_EQ_STR(a, b) check_eq_str((a), (b), #a " == " #b, __FILE__, __LINE__)
#define RUN(name, fn) test_run((name), (fn))

int check_true(int ok, const char *expr, const char *file, int line);
int check_eq_int(long a, long b, const char *expr, const char *file, int line);
int check_eq_str(const char *a, const char *b, const char *expr, const char *file, int line);
void test_run(const char *name, void (*fn)(void));
int test_summary(const char *suite);           /* prints the counts; 0 if all passed */
long test_now_ms(void);                        /* monotonic clock, for timings */

#endif
