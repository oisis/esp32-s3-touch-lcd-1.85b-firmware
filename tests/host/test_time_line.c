#include "check.h"
#include "time_line.h"
#include <string.h>

typedef struct {
    int valid;
    int invalid;
    int64_t unix_ms; /* of the last valid line */
} answers_t;

static void push(time_line_t *line, const char *bytes, size_t length, answers_t *answers)
{
    for (size_t i = 0; i < length; ++i) {
        const time_line_result_t result = time_line_push(line, bytes[i], &answers->unix_ms);
        answers->valid += result == TIME_LINE_VALID;
        answers->invalid += result == TIME_LINE_INVALID;
    }
}

static answers_t feed(const char *text)
{
    time_line_t line = {0};
    answers_t answers = {0};
    push(&line, text, strlen(text), &answers);
    return answers;
}

static void check_valid(const char *text, int64_t unix_ms)
{
    const answers_t answers = feed(text);
    CHECK(answers.valid == 1 && answers.invalid == 0 && answers.unix_ms == unix_ms);
}

static void check_invalid(const char *text)
{
    const answers_t answers = feed(text);
    CHECK(answers.valid == 0 && answers.invalid == 1);
}

static void check_ignored(const char *text)
{
    const answers_t answers = feed(text);
    CHECK(answers.valid == 0 && answers.invalid == 0);
}

static void test_valid(void)
{
    check_valid("TIME 1800000000\n", 1800000000000LL);
    check_valid("TIME 1800000000\r\n", 1800000000000LL);
    check_valid("TIME 1800000000.5\n", 1800000000500LL);
    check_valid("TIME 1800000000.05\n", 1800000000050LL);
    check_valid("TIME 1800000000.007\r\n", 1800000000007LL);
}

static void test_range(void)
{
    check_valid("TIME 1735689600\n", 1735689600000LL);
    check_valid("TIME 4102444799.999\n", 4102444799999LL);
    check_invalid("TIME 1735689599.999\n");
    check_invalid("TIME 4102444800\n");
    check_invalid("TIME 0\n");
    check_invalid("TIME 99999999999999999999\n");
    check_invalid("TIME 18446744075509551616\n");
}

static void test_malformed(void)
{
    const char *lines[] = {
        "TIME \n", "TIME \r\n", "TIME -1800000000\n", "TIME +1800000000\n",
        "TIME  1800000000\n", "TIME 1800000000 \n", "TIME 1800000000x\n",
        "TIME 1800000000.\n", "TIME 1800000000.1234\n", "TIME 1800000000.-1\n",
        "TIME 1800000000.1.2\n", "TIME .5\n", "TIME 18e8\n", "TIME 1800000000\r\r\n",
    };
    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); ++i) check_invalid(lines[i]);

    time_line_t line = {0};
    answers_t answers = {0};
    push(&line, "TIME 1800000000\0junk\n", 21, &answers);
    CHECK(answers.valid == 0 && answers.invalid == 1);
}

static void test_other_input(void)
{
    check_ignored("\n");
    check_ignored("reboot\n");
    check_ignored("TIME\n");
    check_ignored("time 1800000000\n");
    check_ignored(" TIME 1800000000\n");
    check_ignored("xxTIME 1800000000\n");
    check_ignored("TIME 1800000000"); /* no newline yet */
    check_valid("garbage\nTIME 1800000000\n", 1800000000000LL);
    check_valid("\x01\xff\nTIME 1800000000\n", 1800000000000LL);
}

static void test_split_and_joined(void)
{
    time_line_t line = {0};
    answers_t answers = {0};
    push(&line, "TI", 2, &answers);
    push(&line, "ME 18000", 8, &answers);
    CHECK(answers.valid == 0 && answers.invalid == 0);
    push(&line, "00000\r", 6, &answers);
    push(&line, "\n", 1, &answers);
    CHECK(answers.valid == 1 && answers.unix_ms == 1800000000000LL);

    answers = feed("TIME 1800000000\nTIME 1800000001\n");
    CHECK(answers.valid == 2 && answers.invalid == 0 && answers.unix_ms == 1800000001000LL);
}

static void test_too_long(void)
{
    char text[600];
    memset(text, 'a', sizeof(text));
    time_line_t line = {0};
    answers_t answers = {0};
    push(&line, text, sizeof(text), &answers);
    /* The tail of a dropped line is not a line of its own. */
    push(&line, "TIME 1800000000\n", 16, &answers);
    CHECK(answers.valid == 0 && answers.invalid == 0);
    push(&line, "TIME 1800000000\n", 16, &answers);
    CHECK(answers.valid == 1);

    /* A line cut at the limit would otherwise parse. */
    check_invalid("TIME 000000000000000001800000000.999\n");
}

int main(void)
{
    test_valid();
    test_range();
    test_malformed();
    test_other_input();
    test_split_and_joined();
    test_too_long();
    puts("time_line: OK");
    return 0;
}
