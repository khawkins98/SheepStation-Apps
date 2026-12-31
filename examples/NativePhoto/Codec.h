#pragma once
#include "Image.h"

/* On success the caller owns the returned buffer. */
BytePixel *decodePhoto(const BytePixel *data, int n, Bitmap *image);
BytePixel *encodePhoto(Bitmap base, Bitmap layer, EditState edit, int jpeg, int *length);
