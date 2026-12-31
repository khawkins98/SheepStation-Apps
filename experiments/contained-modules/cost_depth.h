/* Comparison only: the usual depth counter, which needs work at every exit. */
extern unsigned long cm_depth;
static inline void cm_leave(int *unused) { (void)unused; cm_depth--; }
#define W2C2_FUNCTION_ENTER(instance)                                   \
    if (__builtin_expect(++cm_depth > 500, 0)) cm_check_failed(instance); \
    int cm_scope __attribute__((cleanup(cm_leave))) = 0; (void)cm_scope;
