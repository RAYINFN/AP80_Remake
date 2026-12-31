/* The music library and the lists of the user (lib.c) */
#pragma once
#include "ui.h"
#include "libfmt.h"
enum{ V_ALL,V_ARTIST,V_ALBUM,V_GENRE,V_FAV,V_HIS,V_M3U,V_SUB,V_DIR=20 };      /* what a list shows; V_SUB+V_ARTIST.. the songs of one of them; V_DIR a folder */
int  lib_load(void); extern int lib_gen; int lib_n(void);      /* load: 1 when there is a new one */
const struct librec*lib_rec(int i); const char*lib_s(u32 off); int lib_find(const char*path,u32 start);
/* one song wherever it comes from: r is its place in the library or -1, then only the path is known */
struct sref{ int r; const char*path; u32 a,b; }; const char*sref_t(const struct sref*s,char*b,int z),*sref_a(const struct sref*s);
/* a list of songs, or of artists, albums, genres, playlists. The names stay valid until lib_gen changes or the list is given back */
struct list_{ int v,n,gen; char name[200]; int g0; char*tx; u32*of; int*rx; }; int list_make(struct list_*l,int v,const char*name); void list_free(struct list_*l);
int  list_song(struct list_*l,int i,struct sref*s); const char*list_group(struct list_*l,int i,int*count); int list_first(struct list_*l,int i,struct sref*s),list_make_file(struct list_*l,const char*p); const char*list_line(struct list_*l,int i); int list_where(struct list_*l,const char*path,u32 start);
/* lists of the user: files with one song in a line */
#define UL_FAV "/data/ap80_fav.m3u"
#define UL_HIS "/data/ap80_recent.m3u"
#define UL_DIR "/data/playlist"
void ul_path(char*o,const char*name); int ul_has(const char*f,const struct sref*s),ul_add(const char*f,const struct sref*s,int front,int max),ul_del(const char*f,const struct sref*s),ul_new(const char*name),ul_ren(const char*a,const char*b); void ul_drop(const char*name);
int  is_music(const char*name); const char*pbase(const char*p); void pbare(const char*p,char*o,int z); u32 dhash(const char*s);
/* Chinese texts: the table and one text made to UTF-8 (allocated) */
const u16*gbk_tab(void); int isu8(const u8*s); char*to_u8(char*b,int n);
