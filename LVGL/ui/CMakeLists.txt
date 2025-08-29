SET(SOURCES screens/ui_ScreenMain.c
    screens/ui_ScreenHumiture.c
    screens/ui_ScreenHeartRate.c
    screens/ui_ScreenFlashLight.c
    screens/ui_ScreenSetBrightness.c
    screens/ui_ScreenCalendar.c
    screens/ui_ScreenSetColor.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    ui_events.c
    images/ui_img_step_png.c
    images/ui_img_ble_png.c
    images/ui_img_temp_png.c
    images/ui_img_humi_png.c
    images/ui_img_heart_png.c
    images/ui_img_flashlight_png.c
    images/ui_img_brightness_png.c)

add_library(ui ${SOURCES})
