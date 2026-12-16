#ifndef CUE_PARSE_H
#define CUE_PARSE_H
#include <string.h>
/* One record without its terminator. Both output buffers hold 256 bytes.
   Validate before copying so rejected rows leave both fields unchanged. */
static int cue_parse(const char *line, char *path, char *note)
{
    const char *separator;
    size_t n;
    if (!line || !path || !note || strpbrk(line, "\r\n")) return 0;
    separator = strchr(line, '\t');
    if (!separator || separator == line || strchr(separator + 1, '\t')) return 0;
    n = (size_t)(separator - line);
    if (n > 255 || strlen(separator + 1) > 255) return 0;
    memcpy(path, line, n);
    path[n] = 0;
    strcpy(note, separator + 1);
    return 1;
}
#endif
