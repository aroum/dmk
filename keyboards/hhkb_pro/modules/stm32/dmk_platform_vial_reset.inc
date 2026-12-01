extern bool vial_keyboard_keymap_reset(void);
static bool vial_platform_settings_reset(void) {
    return vial_keyboard_keymap_reset();
}
