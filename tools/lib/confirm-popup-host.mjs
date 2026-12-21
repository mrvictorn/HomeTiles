// Host stand-in for the confirmation dialog that popup_shell.cpp dismisses
// when another popup opens. Layout harnesses strip includes.
export function confirmPopupHost() {
  return `
bool is_confirm_popup_visible() { return false; }
lv_obj_t* confirm_popup_body() { return nullptr; }
void hide_confirm_popup() {}
`;
}
