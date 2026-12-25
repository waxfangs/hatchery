/* the app's own fetching, no screens: ./getall folder path */
#include <stdio.h>
#include "../get.h"
#include "../log.h"
int main(int c, char **v)
{
    if (c != 3) return 9;
    nlog_open("get-log.txt");
    get_start(v[1], v[2]);
    while (get_phase() != G_DONE) nap(.05);
    const Got *g = get_got();
    printf("result %d: %d new, %d changed (%s), app %d %s\n", g->result, g->fresh, g->better, g->names, g->app, g->version);
    return g->result;
}
