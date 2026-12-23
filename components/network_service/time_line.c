#include "time_line.h"
#include <string.h>

#define PREFIX "TIME "
#define PREFIX_LENGTH (sizeof(PREFIX)-1)
/* 2025-01-01 00:00:00 and 2099-12-31 23:59:59 UTC; the PCF85063A ends there. */
#define FIRST_SECOND 1735689600LL
#define LAST_SECOND 4102444799LL

static bool is_digit(char c) { return c>='0' && c<='9'; }

static bool parse_time(const char *text, size_t length, int64_t *unix_ms)
{
    size_t i=0;
    int64_t seconds=0;
    for (;i<length && is_digit(text[i]);++i) {
        seconds=seconds*10+(text[i]-'0');
        if (seconds>LAST_SECOND) return false;
    }
    if (i==0 || seconds<FIRST_SECOND) return false;
    int milliseconds=0;
    if (i<length) {
        if (text[i++]!='.' || i==length || length-i>3) return false;
        for (int scale=100;i<length;++i,scale/=10) {
            if (!is_digit(text[i])) return false;
            milliseconds+=(text[i]-'0')*scale;
        }
    }
    *unix_ms=seconds*1000+milliseconds;
    return true;
}

static time_line_result_t finish_line(const time_line_t *line, int64_t *unix_ms)
{
    size_t length=line->length;
    if (length<PREFIX_LENGTH || memcmp(line->text,PREFIX,PREFIX_LENGTH)!=0) return TIME_LINE_NONE;
    if (line->too_long) return TIME_LINE_INVALID;
    if (line->text[length-1]=='\r') --length;
    return parse_time(line->text+PREFIX_LENGTH,length-PREFIX_LENGTH,unix_ms)
           ?TIME_LINE_VALID:TIME_LINE_INVALID;
}

time_line_result_t time_line_push(time_line_t *line, char byte, int64_t *unix_ms)
{
    if (byte!='\n') {
        if (line->length<TIME_LINE_LIMIT) line->text[line->length++]=byte;
        else line->too_long=true;
        return TIME_LINE_NONE;
    }
    const time_line_result_t result=finish_line(line,unix_ms);
    line->length=0;
    line->too_long=false;
    return result;
}
