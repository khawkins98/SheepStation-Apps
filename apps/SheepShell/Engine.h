#ifndef SHEEP_LAB_ENGINE_H
#define SHEEP_LAB_ENGINE_H

/* Single-threaded. Copy each line during the callback, do not reenter.
   ShellPath is owned by the engine and changes only at init or cd. */
#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>
void ShellInit(void);
int ShellEnter(short volume,int32_t folder);
void ShellInteractive(void (*sink)(const char *));
int ShellPollUsage(int cancel);
int ShellScanning(void);
int ShellTreeReport(short volume,int32_t folder,char *text,int capacity);
int ShellMap(void);
int ShellRevealLargest(void);
void ShellSetReveal(short (*callback)(short,long,const char *));
/* Current folder identity for read-only native reports. */
int ShellFolder(short *volume, int32_t *directory);
const char *ShellPath(void);
/* Complete the last argument and return match count. On positive return
   out contains the new command (possibly just a shared prefix). Failure
   codes: -1 length, -2 malformed, -3 scan error or incomplete directory. */
int ShellCompletePath(const char *line, char *out, int capacity);
void ShellCommand(const char *line, void (*emit)(const char *line));
#ifdef __cplusplus
}
#endif
#endif
