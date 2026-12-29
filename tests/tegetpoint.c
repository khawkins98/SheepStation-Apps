/* Compile only. Generated headers must expose the public Point result
   on both architectures, without an application declaration override. */
#include <Multiverse.h>
Point read_position(TEHandle text) {
    Point p = TEGetPoint(2, text);
    return p;
}
