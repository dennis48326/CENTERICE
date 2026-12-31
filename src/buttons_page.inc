// CONTROLS, first part: the player's own buttons (remap.inc plays by them). The pages are the game's own CONTROLLERlayout
// screens; the skater's share one set of buttons, the goalie's another. Buttons in the order of XBOX_BUTTON_*.
enum { kButtons = 8 };
struct ButtonLook { const char* name; const char* text; ImVec4 color; };
const ButtonLook kButtonLooks[kButtons] = {
    {"A", "A", Rgb(0x4e, 0x9a, 0x2c)}, {"B", "B", Rgb(0xb8, 0x1f, 0x24)}, {"X", "X", Rgb(0x25, 0x55, 0xc4)}, {"Y", "Y", Rgb(0xd8, 0x8a, 0x10)},
    {"RB", "RB (Black)", Rgb(0x3a, 0x3e, 0x4b)}, {"LB", "LB (White)", Rgb(0xa8, 0xac, 0xb6)}, {"LT", "LT", Rgb(0x5a, 0x5e, 0x68)}, {"RT", "RT", Rgb(0x5a, 0x5e, 0x68)}};
const int kButtonRows[kButtons] = {0, 1, 2, 3, 6, 7, 5, 4};  // as listed: A B X Y | LT RT LB RB
struct ActionPage { const char* title; int set; const char* actions[kButtons]; };
const ActionPage kActionPages[] = {
    {"OFFENSE WITH PUCK", 0, {"Pass", "Protect Puck", "Shoot", "Dump", nullptr, "Pass and Go", "Mod", "Speed Burst / Mod"}},
    {"OFFENSE NO PUCK", 0, {"Change Players", "Check / Push / Pin", "One-Timer / Deflection", "Poke Check", "Shot Block / Knee Drop", "Call For Pass", "Mod", "Speed Burst / Mod"}},
    {"DEFENSE", 0, {"Change Players", "Check / Push / Pin", nullptr, "Poke Check", "Shot Block / Knee Drop", "Grab Puck", "Mod", "Speed Burst / Mod"}},
    {"GOALIE WITH PUCK", 1, {"Pass", "Leave Puck", "Clear", "Cover", nullptr, nullptr, nullptr, "Mod"}},
    {"GOALIE NO PUCK", 1, {"Change Skaters", "Check / Slash", "Poke Check", "Save / Best Stance", nullptr, nullptr, nullptr, "Position Goalie / Mod"}},
};
const int kActionPageCount = int(sizeof kActionPages / sizeof kActionPages[0]);

struct ButtonPicker {
  int page = 0;
  int asking = -1;           // the Xbox button that gets another one
  bool ready = false;        // every button was let go since it was asked
  bool settle = false;       // answered: until they are let go again the pad drives nothing here
} g_pick;

void buttons_default(unsigned char* from) { for (int i = 0; i < kButtons; ++i) from[i] = (unsigned char)i; }
std::string buttons_text(const unsigned char* from) {
  std::string s;
  for (int i = 0; i < kButtons; ++i) s += (i ? "," : "") + std::string(kButtonLooks[from[i]].name);
  return s;
}
void buttons_parse(const std::string& v, unsigned char* from) {  // each button once, or the game's own
  unsigned char out[kButtons];
  unsigned seen = 0;
  std::size_t p = 0;
  for (int i = 0; i < kButtons; ++i) {
    const std::size_t q = std::min(v.find(',', p), v.size());
    const std::string one = p <= v.size() ? v.substr(p, q - p) : "";
    p = q + 1;
    for (int b = 0; b < kButtons; ++b)
      if (one == kButtonLooks[b].name) out[i] = (unsigned char)b, seen |= 1u << b;
  }
  if (seen == 0xFF) std::memcpy(from, out, kButtons);
}

// What is down on any pad, or on the keys that stand for a pad's buttons.
int button_down() {
  static const SDL_GamepadButton kPad[6] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
                                            SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER};
  static const ImGuiKey kKeys[kButtons] = {ImGuiKey_Z, ImGuiKey_X, ImGuiKey_C, ImGuiKey_V, ImGuiKey_E, ImGuiKey_Q, ImGuiKey_1, ImGuiKey_3};
  int found = -1, count = 0;
  for (int b = 0; b < kButtons; ++b)
    if (ImGui::IsKeyDown(kKeys[b])) found = b;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  for (int i = 0; i < count; ++i) {
    SDL_Gamepad* g = SDL_OpenGamepad(ids[i]);  // (counted: closed again below, the first one stays the launcher's)
    if (!g) continue;
    for (int b = 0; b < 6; ++b)
      if (SDL_GetGamepadButton(g, kPad[b])) found = b;
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 12000) found = 6;
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 12000) found = 7;
    static std::vector<SDL_JoystickID> kept;   // opened once and kept: a pad opened anew reports nothing for a moment
    if (std::find(kept.begin(), kept.end(), ids[i]) == kept.end()) kept.push_back(ids[i]);
    else SDL_CloseGamepad(g);
  }
  SDL_free(ids);
  return found;
}
bool buttons_busy() { return g_pick.asking >= 0 || g_pick.settle; }  // the pad's buttons are answers now, not the launcher's

void button_chip(ImDrawList* dl, const ImVec2& c, float r, int b, bool dim) {
  const ButtonLook& k = kButtonLooks[b];
  const ImVec4 col = dim ? Rgb(0x2c, 0x2f, 0x38) : k.color;
  ImFont* f = pick(g_bold, kBodySizes, (std::strlen(k.name) > 1 ? 15 : 19) * g_s);
  if (b < 4) dl->AddCircleFilled(c, r, U32(col), 32);
  else dl->AddRectFilled(ImVec2(c.x - r * 1.25f, c.y - r * 0.85f), ImVec2(c.x + r * 1.25f, c.y + r * 0.85f), U32(col), 6 * g_s);
  const ImVec2 t = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, k.name);
  text_at(dl, f, ImVec2(c.x - t.x * 0.5f, c.y - t.y * 0.5f), dim ? kGreyDim : b == 5 ? kBg : kWhite, k.name);
}

void give_button(unsigned char* from, int action, int button) {  // it changes places with the one that had it
  for (int i = 0; i < kButtons; ++i)
    if (from[i] == button) from[i] = from[action];
  from[action] = (unsigned char)button;
  g_pick.asking = -1;
  g_pick.settle = true;
}

bool arrow_button(const char* id, bool right, const ImVec2& p, float s) {
  ImGui::SetCursorScreenPos(p);
  const bool hit = ImGui::InvisibleButton(id, ImVec2(s, s), ImGuiButtonFlags_EnableNav);
  const bool hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(p, ImVec2(p.x + s, p.y + s), U32(hot ? Rgb(0x3a, 0x3e, 0x4b) : kPanelHi), 3 * g_s);
  const float a = s * 0.32f, b = s * 0.68f;
  dl->AddTriangleFilled(ImVec2(p.x + (right ? a : b), p.y + a), ImVec2(p.x + (right ? a : b), p.y + b), ImVec2(p.x + (right ? b : a), p.y + s * 0.5f), U32(kGold));
  return hit;
}

void buttons_section(Launcher& l) {
  ButtonPicker& k = g_pick;
  const ActionPage& pg = kActionPages[k.page];
  unsigned char* from = l.s->buttons[pg.set];
  ImDrawList* dl = ImGui::GetWindowDrawList();
  heading("BUTTONS");

  // the page: < title >
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float w = ImGui::GetContentRegionAvail().x - 4 * g_s, bar = 38 * g_s;
  dl->AddRectFilled(o, ImVec2(o.x + w, o.y + bar), U32(Rgb(0x0e, 0x0f, 0x14)), 3 * g_s);
  ImGui::BeginDisabled(buttons_busy());
  int turn = 0;
  if (arrow_button("##prev", false, o, bar)) turn = -1;
  if (arrow_button("##next", true, ImVec2(o.x + w - bar, o.y), bar)) turn = 1;
  ImGui::EndDisabled();
  ImFont* tf = pick(g_bold, kBodySizes, 20 * g_s);
  const ImVec2 ts = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0, pg.title);
  text_at(dl, tf, ImVec2(o.x + (w - ts.x) * 0.5f, o.y + (bar - ts.y) * 0.5f), kWhite, pg.title);
  ImFont* sf = pick(g_body, kBodySizes, 14 * g_s);
  char at[16];
  std::snprintf(at, sizeof at, "%d / %d", k.page + 1, kActionPageCount);
  const ImVec2 as = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, at);
  text_at(dl, sf, ImVec2(o.x + w - bar - as.x - 14 * g_s, o.y + (bar - as.y) * 0.5f), kGrey, at);

  // what the buttons do, two columns
  ImFont* af = pick(g_body, kBodySizes, 18 * g_s);
  const float rh = 44 * g_s, gap = 5 * g_s, cw = (w - 12 * g_s) * 0.5f, y0 = o.y + bar + 8 * g_s;
  for (int i = 0; i < kButtons; ++i) {
    const int action = kButtonRows[i];
    const ImVec2 p(o.x + (i / 4) * (cw + 12 * g_s), y0 + (i % 4) * (rh + gap));
    ImGui::SetCursorScreenPos(p);
    ImGui::PushID(i);
    ImGui::BeginDisabled(k.settle || !pg.actions[action]);
    if (ImGui::InvisibleButton("##action", ImVec2(cw, rh), ImGuiButtonFlags_EnableNav)) k.asking = k.asking == action ? -1 : action, k.ready = false;
    ImGui::EndDisabled();
    const bool on = k.asking == action, hot = pg.actions[action] && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    ImGui::PopID();
    dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + rh), U32(on ? kRedDark : hot ? Rgb(0x2c, 0x30, 0x3b) : Rgb(0x1b, 0x1e, 0x26)), 3 * g_s);
    button_chip(dl, ImVec2(p.x + 32 * g_s, p.y + rh * 0.5f), 15 * g_s, from[action], !pg.actions[action]);
    const char* what = pg.actions[action] ? pg.actions[action] : "Not used";
    text_at(dl, af, ImVec2(p.x + 66 * g_s, p.y + (rh - af->FontSize) * 0.5f), pg.actions[action] ? kWhite : kGreyDim, what);
    if (from[action] != action && pg.actions[action]) {  // the game's own button, small
      char own[32];
      std::snprintf(own, sizeof own, "was %s", kButtonLooks[action].name);
      const ImVec2 os = sf->CalcTextSizeA(sf->FontSize, FLT_MAX, 0, own);
      text_at(dl, sf, ImVec2(p.x + cw - os.x - 12 * g_s, p.y + (rh - os.y) * 0.5f), kGold, own);
    }
  }

  // below: the question, or what goes with what
  const ImVec2 q(o.x, y0 + 4 * (rh + gap) + 4 * g_s);
  const float qh = 40 * g_s;
  ImGui::SetCursorScreenPos(q);
  if (k.asking >= 0) {
    char ask[96];
    std::snprintf(ask, sizeof ask, "Press the button for %s, or pick it:", pg.actions[k.asking]);
    text_at(dl, af, ImVec2(q.x, q.y + (qh - af->FontSize) * 0.5f), kGold, ask);
    float x = q.x + af->CalcTextSizeA(af->FontSize, FLT_MAX, 0, ask).x + 14 * g_s;
    int answer = -1;
    for (int i = 0; i < kButtons; ++i) {
      const int b = kButtonRows[i];
      const float bw = 40 * g_s;
      ImGui::SetCursorScreenPos(ImVec2(x, q.y));
      ImGui::PushID(100 + i);
      if (ImGui::InvisibleButton("##pick", ImVec2(bw, qh), ImGuiButtonFlags_EnableNav)) answer = b;
      if (ImGui::IsItemHovered() || ImGui::IsItemFocused()) dl->AddRect(ImVec2(x, q.y), ImVec2(x + bw, q.y + qh), U32(kGold), 4 * g_s, 0, 2 * g_s);
      ImGui::PopID();
      button_chip(dl, ImVec2(x + bw * 0.5f, q.y + qh * 0.5f), 13 * g_s, b, false);
      x += bw + 2 * g_s;
    }
    const int down = button_down();
    if (down < 0) k.ready = true;
    else if (k.ready) answer = down;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) k.asking = -1, k.settle = true;
    else if (answer >= 0) give_button(from, k.asking, answer);
  } else {
    if (k.settle && button_down() < 0) k.settle = false;
    ImGui::BeginDisabled(k.settle);
    if (ImGui::Button(pg.set ? " RESET GOALIE " : " RESET SKATERS ", ImVec2(0, qh * 0.85f))) buttons_default(from);
    ImGui::EndDisabled();
    ImGui::SameLine(0, 14 * g_s);
    ImGui::BeginGroup();
    note(pg.set ? "Choose an action, then its new button. The two goalie pages share these buttons."
                : "Choose an action, then its new button. The three skater pages share these buttons.");
    ImGui::EndGroup();
  }
  ImGui::SetCursorScreenPos(ImVec2(o.x, q.y + qh + 6 * g_s));
  note("Two buttons change places. This counts on the ice only: menus keep the usual buttons. The game's own controller layout "
       "screen doesn't show it; swaps made there come on top.");
  if (turn) k.page = (k.page + turn + kActionPageCount) % kActionPageCount;
  ImGui::Dummy(ImVec2(1, 10 * g_s));
}
