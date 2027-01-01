#include "../ui.c"
#include "../home.c"
#include <assert.h>

extern const struct pclass home_page;
static int closed;
static void count_close(struct page*p){ closed++; }
static const struct pclass test_page={.name="test",.close=count_close};

int main(void){
    struct page *root=nav_open(&home_page,0,NAV_NONE);
    assert(root && root==nav_top());
    nav_back();
    assert(nav_top()==root);
    settings_open();
    struct page *settings=nav_top();
    assert(settings->below==root);
    nav_open(&test_page,1,NAV_PUSH);
    nav_replace(&test_page,2);
    assert(closed==1 && nav_top()->a==2 && nav_top()->below==settings);
    nav_back();
    assert(closed==2 && nav_top()==settings);
    nav_open(&test_page,3,NAV_PUSH);
    nav_home();
    assert(closed==3 && nav_top()==root && !nav_has(&test_page));
    return 0;
}
