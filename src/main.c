#include "thoughtcrime.h"

int main(void)
{
    lv_init();

    lv_display_t *display = lv_sdl_window_create(
        800,
        600
    );

    if (display == NULL)
        return 1;

    lv_obj_t *label = lv_label_create(lv_screen_active());

    lv_label_set_text(label, "Thoughtcrime");
    lv_obj_center(label);

    while (true)
    {
        lv_timer_handler();
        SDL_Delay(5);
    }

    return 0;
}