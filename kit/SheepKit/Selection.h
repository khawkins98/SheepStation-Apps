#pragma once
#include <Multiverse.h>
/* Classic Mac OS only. Sample the user's highlight each time we repaint.
   The system preference can also be black, so pair the text with its fill. */
static inline unsigned long labSelection(int foreground){
 /* The Multiversal macro is an absolute lvalue. A volatile pointer keeps
    GCC from treating this OS-owned address as a zero-length C object. */
 const volatile RGBColor * volatile source=&LMGetHiliteRGB();
 RGBColor rgb=*source;
 unsigned long r=rgb.red>>8,g=rgb.green>>8,b=rgb.blue>>8;
 if(foreground)return r*299+g*587+b*114>140000?0x101010:0xffffff;
 return r<<16|g<<8|b;
}
