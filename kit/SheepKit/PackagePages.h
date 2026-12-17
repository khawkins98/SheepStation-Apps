#pragma once
#include "ListPage.h"

/* Standalone and embedded Advanced share the same rows at different widths. */
static inline ListPage manualPage(int width){
    return (ListPage){15,95,width-30,20,5,16,195,width-32};
}
static const ListPage managedPage={16,115,337,25,4,40,216,317};
static const ListPage discoverPage={13,118,194,38,5,13,318,194};
