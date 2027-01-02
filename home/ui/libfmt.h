/* The music library on the internal storage (/data/ap80_lib): written by "apd -m", read by the interface as it lies there. All places are offsets from the beginning. */
#pragma once
#define LIBF "/data/ap80_lib"
#define LIB_MAGIC 0x31344c41
enum{ G_ARTIST,G_ALBUM,G_GENRE,G_N };
/* The previously reserved kind field is zero in old library records. */
enum { LIB_UNPROBED=0, LIB_OTHER, LIB_ALAC, LIB_AAC };
struct librec{ unsigned path,title,artist,album,genre,kind; unsigned size,mtime; unsigned start,end,dur; unsigned rate,br; unsigned char bits,ch,flags,disc; unsigned short track,year; };      /* start, end: piece of a file (from a cue sheet), in ms; flags 1: not shown, its pieces are */
struct libgrp{ unsigned name,first,n; };
struct libhead{ unsigned magic,size,n,shown; unsigned rec,all,hash; unsigned grp[G_N],ngrp[G_N],ord[G_N]; unsigned str; };      /* all: the shown songs by title; ord: by group, grp.first counts in it; hash: {hash of the path, record} sorted */
struct libhash{ unsigned h,i; };
static inline unsigned lib_hash(const char*s){ unsigned h=5381; while(*s) h=h*33^(unsigned char)*s++; return h; }
