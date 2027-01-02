#pragma once
void ime_reset(void);
void ime_show(int on); int ime_height(void); void ime_draw(float v); void ime_text(const char*hint,const char*t,int cur,int max); int ime_get(char*o,int z); void ime_tap(int x); void ime_field(int x,int y,int w,int h); void dlg_ok(void); void ui_dialogs(void),ui_notices(void);
const char*ime_query(void); void ime_search(int on);
