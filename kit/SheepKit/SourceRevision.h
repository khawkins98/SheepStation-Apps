#pragma once
#include "Digest.h"

/* Identify the normalized text for a round trip through ScriptDeck. */
static void sourceRevision(const char *text,char *hex){
 Digest digest;
 unsigned char bytes[32];
 digestInit(&digest);
 digestAdd(&digest,(const unsigned char *)text,strlen(text));
 digestEnd(&digest,bytes);
 digestHex(hex,bytes);
}
