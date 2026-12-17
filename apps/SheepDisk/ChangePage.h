#pragma once
#include "ListPage.h"

/* The changes list occupies the map well. Leave a full button and a
   margin above the details strip, even on a compact desktop. */
static inline ListPage changeLayout(int width,int height){
 return (ListPage){19,102,width-38,20,(height-283)/20,19,height-178,width-38};
}
