/*
 * cairo-features.h for the static libcairo.a in lib/macosx.
 *
 * cairo generates this header at configure time, and lib/cairo-1.14 does not
 * contain it. The values match the configure options of that build (see the
 * BUILD_STATIC=MACOSX comment in the Makefile): image surface, FreeType fonts
 * and PNG output, without Quartz, X11, fontconfig, PDF, PS or script.
 */
#ifndef CAIRO_FEATURES_H
#define CAIRO_FEATURES_H

#define CAIRO_HAS_IMAGE_SURFACE 1
#define CAIRO_HAS_RECORDING_SURFACE 1
#define CAIRO_HAS_OBSERVER_SURFACE 1
#define CAIRO_HAS_MIME_SURFACE 1
#define CAIRO_HAS_USER_FONT 1
#define CAIRO_HAS_FT_FONT 1
#define CAIRO_HAS_PNG_FUNCTIONS 1

#endif
