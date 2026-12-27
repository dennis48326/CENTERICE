// The scores ticker under the game's picture (ticker=1 in nhl2k5.ini, NHL_TICKER=1): the real NHL's games of today and the last results,
// laid out like the BottomLine of ESPN's broadcasts from 2014 to 2018. From the ESPN NFL 2K5 port. A thread gets the scores from the
// address that ESPN's own scoreboard page uses, and the logos from ESPN's picture server; nothing of them is kept on disk or comes with
// the port. Drawn on the thread that presents (gfx_d3d11.c), which leaves ticker_height() lines free under the picture.
// Testing: NHL_TICKER_FILE=<json>[|<json of the day before>] in place of the address, read every 2 seconds.
#include <winsock2.h>
#include <d3d11.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <wincodec.h>
#include <winhttp.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

// ---- JSON ------------------------------------------------------------------------------------------------
struct Json {
  std::string s;                       // a string's text, a number's or true / false as written
  std::vector<std::pair<std::string, Json>> in;   // an object's members; an array's, without names
  const Json& operator[](const char* k) const { for (auto& m : in) if (m.first == k) return m.second; return none(); }
  const Json& at(std::size_t i) const { return i < in.size() ? in[i].second : none(); }
  int num() const { return std::atoi(s.c_str()); }
  bool yes() const { return s == "true"; }
  static const Json& none() { static const Json n; return n; }
};
struct Parser {
  const char *p, *end;
  void space() { while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; }
  static void utf8(std::string& o, unsigned c) {
    if (c < 0x80) o += char(c);
    else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
    else { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
  }
  bool text(std::string& o) {
    for (++p; p < end && *p != '"'; ++p) {
      if (*p != '\\') { o += *p; continue; }
      if (++p >= end) return false;
      if (*p == 'u') {
        if (end - p < 5) return false;
        utf8(o, unsigned(std::strtoul(std::string(p + 1, 4).c_str(), nullptr, 16)));
        p += 4;
      } else o += *p == 'n' || *p == 't' || *p == 'r' ? ' ' : *p;
    }
    return p < end && *p++ == '"';
  }
  bool value(Json& j, int depth) {
    space();
    if (p >= end || depth > 40) return false;
    if (*p == '"') return text(j.s);
    if (*p != '{' && *p != '[') {
      while (p < end && !std::strchr(",]} \r\n\t", *p)) j.s += *p++;
      return !j.s.empty();
    }
    const bool obj = *p == '{';
    const char close = obj ? '}' : ']';
    ++p; space();
    if (p < end && *p == close) { ++p; return true; }
    for (;;) {
      j.in.emplace_back();
      auto& m = j.in.back();
      space();
      if (obj) {
        if (p >= end || *p != '"' || !text(m.first)) return false;
        space();
        if (p >= end || *p++ != ':') return false;
      }
      if (!value(m.second, depth + 1)) return false;
      space();
      if (p >= end) return false;
      if (*p == close) { ++p; return true; }
      if (*p++ != ',') return false;
    }
  }
};

// ---- What is shown ---------------------------------------------------------------------------------------
enum { kPre, kLive, kFinal };
struct Side { std::string name, abbr, score, record, logo, id; ImU32 color = 0; bool winner = false; };
struct Game {
  std::string id, status;
  int state = kPre;
  time_t faceoff = 0;
  Side side[2];                        // away, home
  std::vector<std::string> lines;
};
struct Picture { int w = 0, h = 0; std::vector<std::uint8_t> px; };
struct Shared {
  std::mutex m;
  std::vector<Game> games;
  std::string scored;                  // scored: the game whose score has just changed
  int version = 0;                     // 0 = nothing has come yet
  bool failed = false;
  ULONGLONG good = 0;
  std::map<std::string, Picture> pictures;   // loaded, for the drawing side to take
};
Shared& S = *new Shared;               // (never destroyed: the thread runs until the process ends)

constexpr char kScores[] = "https://site.api.espn.com/apis/site/v2/sports/hockey/nhl/scoreboard";
constexpr char kPictures[] = "https://a.espncdn.com/";
constexpr char kMark[] = "https://a.espncdn.com/redesign/assets/img/logos/logo-espn-82x20@2x.png";

std::string upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c -= 32; return s; }

std::string when(const std::string& iso, bool set, time_t* at) {
  std::tm t{};
  if (std::sscanf(iso.c_str(), "%d-%d-%dT%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min) != 5) return "";
  t.tm_year -= 1900; t.tm_mon -= 1;
  *at = _mkgmtime(&t);
  std::tm l{};
  if (*at < 0 || localtime_s(&l, at)) return "";
  char b[48];
  if (!set) return "TIME TBD";
  std::snprintf(b, sizeof b, "%d:%02d %s", (l.tm_hour + 11) % 12 + 1, l.tm_min, l.tm_hour < 12 ? "AM" : "PM");
  return b;
}

// Which day a game is, in the PC's own time zone.
std::string day_name(time_t at) {
  const time_t now = std::time(nullptr);
  std::tm g{}, l{};
  if (at <= 0 || localtime_s(&g, &at) || localtime_s(&l, &now)) return "";
  auto same = [&](int days) {
    std::tm d = l;
    d.tm_mday += days; d.tm_hour = 12; d.tm_isdst = -1;
    std::mktime(&d);
    return d.tm_yday == g.tm_yday && d.tm_year == g.tm_year;
  };
  if (same(0)) return "TODAY";
  if (same(-1)) return "YESTERDAY";
  if (same(1)) return "TOMORROW";
  static const char* const day[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char* const month[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  return std::string(day[g.tm_wday]) + " " + month[g.tm_mon] + " " + std::to_string(g.tm_mday);
}

const std::string& stat(const Json& of, const char* name) {      // from a player's or a team's list of statistics
  for (auto& m : of["statistics"].in) if (m.second["name"].s == name) return m.second["displayValue"].s;
  return Json::none().s;
}

Game read_game(const Json& e) {
  Game g;
  const Json &c = e["competitions"].at(0), &st = c["status"], &type = st["type"];
  const Json* of[2] = {&Json::none(), &Json::none()};
  g.id = e["id"].s;
  const std::string& state = type["state"].s;
  g.state = state == "in" ? kLive : state == "post" ? kFinal : kPre;
  for (auto& m : c["competitors"].in) {
    const Json &t = m.second, &team = t["team"];
    const int k = t["homeAway"].s == "home";
    Side& s = g.side[k];
    of[k] = &t;
    s.id = t["id"].s;
    s.name = team["shortDisplayName"].s;
    s.abbr = team["abbreviation"].s;
    if (s.name.empty()) s.name = s.abbr;
    s.score = t["score"].s;
    s.winner = t["winner"].yes();
    s.logo = !team["logoDark"].s.empty() ? team["logoDark"].s : team["logo"].s;
    s.record = t["records"].at(0)["summary"].s;
    const unsigned rgb = unsigned(std::strtoul(team["color"].s.c_str(), nullptr, 16));
    s.color = IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, 255);
  }
  const std::string time = when(e["date"].s, type["name"].s != "STATUS_TBD" && c["timeValid"].s != "false", &g.faceoff);
  if (g.state == kPre) {
    const std::string& n = type["name"].s;
    g.status = n == "STATUS_SCHEDULED" || n == "STATUS_TBD" || n.empty() ? time : upper(type["shortDetail"].s);
  } else {
    g.status = upper(type["shortDetail"].s);
    const std::size_t dash = g.status.find(" - ");     // "4:12 - 3RD": as on the air, the period first
    if (g.state == kLive && dash != std::string::npos) g.status = g.status.substr(dash + 3) + "  " + g.status.substr(0, dash);
  }
  auto line = [&](const std::string& s) { if (!s.empty() && g.lines.size() < 4) g.lines.push_back(s.substr(0, 400)); };
  auto abbr = [&](const Json& who) {
    const std::string& t = who["team"]["id"].s;
    return t == g.side[0].id ? g.side[0].abbr + " " : t == g.side[1].id ? g.side[1].abbr + " " : std::string();
  };
  // a playoff game: "East 2nd Round - Game 3: MTL leads series 2-1"
  std::string round = c["series"]["type"].s == "playoff" ? c["series"]["summary"].s : "";
  const std::string& note = c["notes"].at(0)["headline"].s;
  if (!note.empty()) round = round.empty() ? note : note + ": " + round;
  if (g.state == kLive) {
    /* "TV Timeout" and "End of 1st Period" say nothing the clock doesn't. */
    std::string kind = c["situation"]["lastPlay"]["type"]["abbreviation"].s;
    if (kind != "stoppage" && kind.compare(0, 7, "period-") != 0)
        line(c["situation"]["lastPlay"]["text"].s);
    // Shots on goal: the feed has each goalie's saves, and what he didn't save went in (checked against the box scores of a whole day).
    std::string shots;
    for (int k = 0; k < 2; ++k) {
      const std::string &saves = stat(*of[!k], "saves"), &goals = stat(*of[k], "goals");
      if (saves.empty() || goals.empty()) { shots.clear(); break; }
      shots += (k ? ", " : "Shots on goal: ") + g.side[k].abbr + " " + std::to_string(std::atoi(saves.c_str()) + std::atoi(goals.c_str()));
    }
    line(shots);
  }
  if (g.state == kFinal) {
    line(c["headlines"].at(0)["shortLinkText"].s);
    std::string stars;
    for (auto& m : st["featuredAthletes"].in) {
      const Json& p = m.second;
      if (p["shortDisplayName"].s.find(" Star") == std::string::npos || p["athlete"]["shortName"].s.empty()) continue;
      const int goals = stat(p, "goals").empty() ? 0 : std::atoi(stat(p, "goals").c_str()), assists = std::atoi(stat(p, "assists").c_str()),
                saves = std::atoi(stat(p, "saves").c_str());
      std::string did = goals ? std::to_string(goals) + " G" : "";
      if (assists) did += (did.empty() ? "" : ", ") + std::to_string(assists) + " A";
      if (saves) did = std::to_string(saves) + " saves";
      stars += (stars.empty() ? "Three stars: " : "   ") + abbr(p) + p["athlete"]["shortName"].s + (did.empty() ? "" : " (" + did + ")");
    }
    line(stars);
  }
  if (g.state == kPre) {
    const std::string& tv = c["broadcast"].s;
    std::string s = g.side[0].name + " (" + g.side[0].record + ") at " + g.side[1].name + " (" + g.side[1].record + ")";
    if (!tv.empty()) s += "  on " + tv;
    line(s);
  }
  line(round);
  if (g.state == kPre) {
    std::string nets;
    for (int k = 0; k < 2; ++k) for (auto& m : (*of[k])["probables"].in) {
      const Json& p = m.second;
      if (p["name"].s != "probableStartingGoalie" || p["athlete"]["shortName"].s.empty()) continue;
      std::string sure = p["status"]["name"].s;
      for (char& ch : sure) if (ch >= 'A' && ch <= 'Z') ch += 32;
      nets += (nets.empty() ? "In goal: " : ", ") + g.side[k].abbr + " " + p["athlete"]["shortName"].s + (sure.empty() ? "" : " (" + sure + ")");
      break;
    }
    line(nets);
  }
  if (g.state != kFinal) {                  // each team's best: this season's before the game, tonight's during it
    std::string best;
    for (int k = 0; k < 2; ++k) for (auto& m : (*of[k])["leaders"].in) {
      const Json &kind = m.second, &l = kind["leaders"].at(0);
      if (kind["shortDisplayName"].s != "Points" || l["athlete"]["shortName"].s.empty() || std::atoi(l["displayValue"].s.c_str()) <= 0) continue;
      best += (best.empty() ? g.state == kPre ? "Season points: " : "Points in this game: " : ", ") + g.side[k].abbr + " " + l["athlete"]["shortName"].s + " " + l["displayValue"].s;
      break;
    }
    line(best);
  }
  if (g.lines.empty()) line(c["venue"]["fullName"].s);
  if (g.lines.empty()) g.lines.push_back(" ");
  return g;
}

// A scoreboard answer: one day's games. For the one without a date: that day, and the days with games just before and after it.
struct Day { std::vector<Game> games; std::string date, before, after; };
bool read_scores(const std::string& body, Day& d) {
  Json j;
  Parser p{body.data(), body.data() + body.size()};
  if (!p.value(j, 0) || (j["events"].in.empty() && j["leagues"].in.empty())) return false;
  for (auto& e : j["events"].in) {
    Game g = read_game(e.second);
    if (!g.id.empty() && !g.side[0].name.empty() && !g.side[1].name.empty()) d.games.push_back(std::move(g));
  }
  auto digits = [](const std::string& s) {     // "2026-12-27T08:00Z" -> "20261227"
    std::string o;
    for (char ch : s.substr(0, 10)) if (ch >= '0' && ch <= '9') o += ch;
    return o.size() == 8 ? o : std::string();
  };
  d.date = digits(j["day"]["date"].s);
  if (!d.date.empty()) for (auto& m : j["leagues"].at(0)["calendar"].in) {
    const std::string c = digits(m.second.s);
    if (c.empty()) continue;
    if (c < d.date && c > d.before) d.before = c;
    if (c > d.date && (d.after.empty() || c < d.after)) d.after = c;
  }
  return true;
}

// ---- Getting it (the thread) -----------------------------------------------------------------------------
bool get(const std::string& url, std::string& body, std::size_t most) {
  static const HINTERNET net = [] {
    const HINTERNET s = WinHttpOpen(L"Mozilla/5.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (s) {
      DWORD zip = WINHTTP_DECOMPRESSION_FLAG_ALL;
      WinHttpSetTimeouts(s, 8000, 8000, 8000, 8000);
      WinHttpSetOption(s, WINHTTP_OPTION_DECOMPRESSION, &zip, sizeof zip);
    }
    return s;
  }();
  body.clear();
  const std::wstring u(url.begin(), url.end());
  wchar_t host[256];
  URL_COMPONENTS c{};
  c.dwStructSize = sizeof c;
  c.lpszHostName = host;
  c.dwHostNameLength = 256;
  c.dwUrlPathLength = 1;
  if (!net || !WinHttpCrackUrl(u.c_str(), 0, 0, &c) || c.nScheme != INTERNET_SCHEME_HTTPS) return false;
  bool ok = false;
  const HINTERNET n = WinHttpConnect(net, host, c.nPort, 0);
  const HINTERNET r = n ? WinHttpOpenRequest(n, L"GET", c.lpszUrlPath, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr;
  if (r) {
    DWORD off = WINHTTP_DISABLE_COOKIES, code = 0, size = sizeof code, got = 0;
    WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
    if (WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &size, nullptr) && code == 200) {
      char b[16384];
      while (WinHttpReadData(r, b, sizeof b, &got)) {
        if (!got) { ok = true; break; }
        if (body.size() + got > most) break;
        body.append(b, got);
      }
    }
    WinHttpCloseHandle(r);
  }
  if (n) WinHttpCloseHandle(n);
  return ok;
}

bool decode(const std::string& file, Picture& out) {
  static IWICImagingFactory* wic = nullptr;
  if (!wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
  IWICStream* s = nullptr;
  IWICBitmapDecoder* d = nullptr;
  IWICBitmapFrameDecode* f = nullptr;
  IWICFormatConverter* v = nullptr;
  UINT w = 0, h = 0;
  bool ok = SUCCEEDED(wic->CreateStream(&s)) && SUCCEEDED(s->InitializeFromMemory((BYTE*)file.data(), DWORD(file.size()))) &&
            SUCCEEDED(wic->CreateDecoderFromStream(s, nullptr, WICDecodeMetadataCacheOnDemand, &d)) && SUCCEEDED(d->GetFrame(0, &f)) &&
            SUCCEEDED(wic->CreateFormatConverter(&v)) &&
            SUCCEEDED(v->Initialize(f, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(v->GetSize(&w, &h)) && w && h && w <= 1024 && h <= 1024;
  if (ok) {
    out.w = int(w); out.h = int(h);
    out.px.resize(std::size_t(w) * h * 4);
    ok = SUCCEEDED(v->CopyPixels(nullptr, w * 4, UINT(out.px.size()), out.px.data()));
  }
  if (v) v->Release();
  if (f) f->Release();
  if (d) d->Release();
  if (s) s->Release();
  return ok;
}

bool load_picture(const std::string& url) {
  std::string from = url, file;
  if (url.compare(0, sizeof kPictures - 1, kPictures)) return true;
  if (url != kMark) {                    // the size we need, not 500x500
    const std::string path = url.substr(sizeof kPictures - 2);
    if (path.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789/_.-") != std::string::npos) return true;
    from = std::string(kPictures) + "combiner/i?img=" + path + "&h=128&w=128";
  }
  Picture p;
  if (!get(from, file, 1 << 20) || !decode(file, p)) { std::fprintf(stderr, "[ticker] no picture from %s\n", from.c_str()); return false; }
  if (url == kMark) for (std::size_t i = 0; i < p.px.size(); i += 4) p.px[i] = p.px[i + 1] = p.px[i + 2] = 255;    // white, as on the bar
  std::lock_guard<std::mutex> l(S.m);
  S.pictures[url] = std::move(p);
  return true;
}

void run() {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  std::vector<std::string> files;
  if (const char* e = std::getenv("NHL_TICKER_FILE")) for (std::stringstream in(e); in.good();) {
    std::string f;
    std::getline(in, f, '|');
    if (!f.empty()) files.push_back(f);
  }
  std::map<std::string, std::string> before;   // scores
  std::set<std::string> tried;
  struct Other { Day day; ULONGLONG at = 0; };
  std::map<std::string, Other> others;         // the day before and, when today has no games, the next: by date
  auto look = [&](const std::string& url, std::size_t i, Day& d) {
    std::string body;
    if (files.empty()) { if (!get(url, body, 8 << 20)) return false; }
    else if (i < files.size()) { std::ifstream f(files[i], std::ios::binary); body.assign(std::istreambuf_iterator<char>(f), {}); }
    return read_scores(body, d);
  };
  for (int fails = 0;;) {
    Day today;
    const bool ok = look(kScores, 0, today);
    std::vector<Game> games = std::move(today.games);
    if (ok) {
      std::vector<std::string> want = {today.before};
      if (games.empty()) want.push_back(today.after);
      if (!files.empty()) want = {files.size() > 1 ? "file" : ""};
      for (auto i = others.begin(); i != others.end();) i = std::count(want.begin(), want.end(), i->first) ? std::next(i) : others.erase(i);
      for (const std::string& date : want) if (!date.empty()) {
        Other& o = others[date];
        const bool on = std::any_of(o.day.games.begin(), o.day.games.end(), [](const Game& g) { return g.state == kLive; });
        if (!o.at || on || GetTickCount64() - o.at > 840000 || !files.empty()) {
          Day d;
          if (look(std::string(kScores) + "?dates=" + date, 1, d)) { o.day = std::move(d); o.at = GetTickCount64(); }
        }
        for (const Game& g : o.day.games)
          if (std::none_of(games.begin(), games.end(), [&](const Game& t) { return t.id == g.id; })) games.push_back(g);
      }
      // On now, then today's results, then the ones to come, then the last results from before today.
      const std::time_t t0 = std::time(nullptr);
      auto order = [&](const Game& g) { return g.state == kLive ? 0 : g.state == kPre ? 2 : day_name(g.faceoff) == "TODAY" || g.faceoff > t0 ? 1 : 3; };
      std::stable_sort(games.begin(), games.end(), [&](const Game& a, const Game& b) {
        const int x = order(a), y = order(b);
        return x != y ? x < y : a.faceoff < b.faceoff;
      });
    }
    const time_t now = std::time(nullptr);
    int wait = 900;                        // seconds to the next look
    std::vector<std::string> logos;
    if (ok) {
      std::string scored;
      for (const Game& g : games) {
        const std::string s = g.side[0].score + "-" + g.side[1].score;
        std::string& b = before[g.id];
        if (!b.empty() && b != s && g.state != kPre) scored = g.id;
        b = s;
        if (g.state == kLive) wait = std::min(wait, 30);
        if (g.state == kPre) wait = std::min(wait, g.faceoff <= now ? 60 : int(std::min<time_t>(900, g.faceoff - now + 20)));
        for (const Side& t : g.side) if (!t.logo.empty()) logos.push_back(t.logo);
      }
      std::lock_guard<std::mutex> l(S.m);
      if (!S.version) std::fprintf(stderr, "[ticker] %zu games\n", games.size());
      S.games = std::move(games);
      if (!scored.empty()) S.scored = scored;
      S.failed = false;
      S.good = GetTickCount64();
      ++S.version;
      fails = 0;
    } else {
      if (!fails++) std::fprintf(stderr, "[ticker] no scores\n");
      wait = std::min(600, 30 * fails);
      std::lock_guard<std::mutex> l(S.m);
      S.failed = true;
    }
    if (ok) {
      logos.insert(logos.begin(), kMark);
      for (const std::string& u : logos) if (!tried.count(u) && load_picture(u)) tried.insert(u);    // (one that failed: again next time)
    }
    Sleep(DWORD(!files.empty() ? 2 : std::max(wait, 20)) * 1000);
  }
}

// ---- Drawing ---------------------------------------------------------------------------------------------
struct View {
  ImGuiContext* ctx = nullptr;
  ImFont *bold = nullptr, *plain = nullptr;
  int made = 0, version = 0;
  std::map<std::string, std::pair<ID3D11ShaderResourceView*, ImVec2>> tex;
  std::vector<Game> games;
  bool failed = false, late = false;
  Game cur, old;                       // the one shown, the one leaving
  std::string line, old_line;
  std::size_t line_n = 0;
  double game_at = -10, line_at = -10;
};

ID3D11ShaderResourceView* texture(ID3D11Device* dev, ID3D11DeviceContext* ctx, const Picture& p) {
  D3D11_TEXTURE2D_DESC d{};
  d.Width = UINT(p.w); d.Height = UINT(p.h);
  d.MipLevels = 0; d.ArraySize = 1;
  d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  d.SampleDesc.Count = 1;
  d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
  ID3D11Texture2D* t = nullptr;
  ID3D11ShaderResourceView* v = nullptr;
  if (FAILED(dev->CreateTexture2D(&d, nullptr, &t))) return nullptr;
  ctx->UpdateSubresource(t, 0, nullptr, p.px.data(), UINT(p.w) * 4, 0);
  if (SUCCEEDED(dev->CreateShaderResourceView(t, nullptr, &v))) ctx->GenerateMips(v);
  t->Release();
  return v;
}

float width(ImFont* f, float size, const std::string& s) { return f->CalcTextSizeA(size, 1e6f, 0, s.c_str()).x; }

void picture(View& v, ImDrawList* dl, const std::string& url, ImVec2 mid, float w, float h, ImU32 tint) {
  const auto i = v.tex.find(url);
  if (i == v.tex.end() || !i->second.first) return;
  const float k = std::min(w / i->second.second.x, h / i->second.second.y);
  const ImVec2 half(i->second.second.x * k / 2, i->second.second.y * k / 2);
  dl->AddImage(ImTextureID(reinterpret_cast<std::uintptr_t>(i->second.first)), ImVec2(mid.x - half.x, mid.y - half.y),
               ImVec2(mid.x + half.x, mid.y + half.y), ImVec2(0, 0), ImVec2(1, 1), tint);
}

struct Bar { float x, y, w, h, row; };       // the content's left, the bar's top, the content's width, the bar's and a row's height
constexpr float kTag = 0.105f, kA = 0.110f, kB = 0.359f, kStatus = 0.608f, kMarkAt = 0.862f, kSideW = 0.244f;

void draw_game(View& v, ImDrawList* dl, const Bar& b, const Game& g, float y) {
  const float size = b.row * 0.86f, pad = b.row * 0.22f;
  const ImU32 dark = IM_COL32(28, 30, 34, 255), red = IM_COL32(168, 14, 28, 255);
  for (int k = 0; k < 2; ++k) {
    const Side& s = g.side[k];
    const float x = b.x + b.w * (k ? kB : kA), r = x + b.w * kSideW, box = b.row * 1.75f;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + box, y + b.row), s.color);
    dl->AddRectFilledMultiColor(ImVec2(x, y), ImVec2(x + box, y + b.row), IM_COL32(255, 255, 255, 46), IM_COL32(255, 255, 255, 46), 0, 0);
    picture(v, dl, s.logo, ImVec2(x + box / 2, y + b.row / 2), box * 0.94f, b.row * 1.04f, IM_COL32_WHITE);
    dl->AddRectFilledMultiColor(ImVec2(x + box, y), ImVec2(r, y + b.row), IM_COL32(246, 246, 248, 255), IM_COL32(246, 246, 248, 255),
                                IM_COL32(200, 202, 207, 255), IM_COL32(200, 202, 207, 255));
    const ImU32 ink = g.state == kFinal && s.winner ? red : dark;
    const std::string right = g.state == kPre ? s.record : s.score;
    const float small_ = g.state == kPre ? size * 0.74f : size, rw = width(v.bold, small_, right);
    dl->AddText(v.bold, small_, ImVec2(std::floor(r - pad - rw), y + (b.row - small_) / 2), g.state == kPre ? IM_COL32(92, 95, 102, 255) : ink, right.c_str());
    const float room = r - pad * 2 - rw - (x + box + pad);
    float ns = size, nw = width(v.bold, size, s.name);     // (a long name a little smaller, else in letters)
    const std::string& name = nw * 0.76f <= room ? s.name : s.abbr;
    if (&name == &s.name && nw > room) ns *= room / nw;
    dl->AddText(v.bold, ns, ImVec2(x + box + pad, y + (b.row - ns) / 2), ink, name.c_str());
  }
  const float x = b.x + b.w * kStatus, r = b.x + b.w * (kMarkAt - 0.005f);
  dl->AddRectFilledMultiColor(ImVec2(x, y), ImVec2(r, y + b.row), IM_COL32(10, 10, 12, 255), IM_COL32(10, 10, 12, 255), IM_COL32(26, 27, 30, 255), IM_COL32(26, 27, 30, 255));
  float fs = size * 0.94f;
  const float sw = width(v.bold, fs, g.status), most = r - x - pad * 2;
  if (sw > most) fs *= most / sw;
  dl->AddText(v.bold, fs, ImVec2(x + pad, y + (b.row - fs) / 2),
              g.state != kLive ? IM_COL32(236, 237, 240, 255) : IM_COL32(255, 212, 60, 255), g.status.c_str());
}

// How long a line is there, and how far it has moved to show its end.
double line_time(float over, float speed) { return over > 0 ? 2.2 + over / speed + 1.6 : 3.6; }
float line_shift(double t, float over, float speed) { return over > 0 ? std::clamp(float(t - 2.2) * speed, 0.0f, over) : 0.0f; }

double seconds() {
  static LARGE_INTEGER f, first;
  LARGE_INTEGER n;
  QueryPerformanceCounter(&n);
  if (!f.QuadPart) { QueryPerformanceFrequency(&f); first = n; }
  return double(n.QuadPart - first.QuadPart) / double(f.QuadPart);
}

}  // namespace

extern "C" int ticker_height(int h) {
  static const bool on = [] { const char* e = std::getenv("NHL_TICKER"); return e && std::atoi(e); }();
  return on && h >= 240 ? int(h * 0.094f + 0.5f) : 0;
}

extern "C" void ticker_draw(ID3D11Device* dev, ID3D11DeviceContext* dc, int w, int h) {
  const int bar = ticker_height(h);
  if (!bar) return;
  static View& v = *new View;
  ImGuiContext* const other = ImGui::GetCurrentContext();
  if (!v.ctx) {
    std::thread(run).detach();
    v.ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(v.ctx);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplDX11_Init(dev, dc);
  }
  ImGui::SetCurrentContext(v.ctx);
  ImGuiIO& io = ImGui::GetIO();
  if (v.made != h) {
    v.made = h;
    ImGui_ImplDX11_InvalidateDeviceObjects();
    io.Fonts->Clear();
    const char* windir = std::getenv("WINDIR");
    auto add = [&](const char* file, float size) {
      const std::string p = std::string(windir ? windir : "C:\\Windows") + "\\Fonts\\" + file;
      static const ImWchar range[] = {0x20, 0x17F, 0x2010, 0x2026, 0};
      if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES)
        if (ImFont* f = io.Fonts->AddFontFromFileTTF(p.c_str(), size, nullptr, range)) return f;
      ImFontConfig d;
      d.SizePixels = size;
      return io.Fonts->AddFontDefault(&d);
    };
    v.bold = add("arialbd.ttf", bar * 0.35f);
    v.plain = add("arial.ttf", bar * 0.30f);
  }

  const double now = seconds();
  std::string scored;
  {
    std::lock_guard<std::mutex> l(S.m);
    if (v.version != S.version) {
      v.version = S.version;
      v.games = S.games;
      scored.swap(S.scored);
      for (const Game& g : v.games) if (g.id == v.cur.id) v.cur = g;       // the new score at once
    }
    v.failed = S.failed;
    v.late = S.failed && S.version && GetTickCount64() - S.good > 300000;
    for (auto& p : S.pictures) v.tex[p.first] = {texture(dev, dc, p.second), ImVec2(float(p.second.w), float(p.second.h))};
    S.pictures.clear();
  }

  const float W = float(w), bh = float(bar), top = float(h - bar), side = std::max(W * 0.025f, (W - bh * 20) / 2);
  const Bar b{std::floor(side), top, W - 2 * std::floor(side), bh, std::floor(bh * 0.40f)};
  const float y1 = std::floor(top + bh * 0.09f), y2 = std::floor(y1 + b.row + bh * 0.03f), fs = bh * 0.30f, speed = bh * 1.3f;
  const float lx = b.x + b.w * kA, lr = b.x + b.w * (kMarkAt - 0.005f), room = lr - lx - bh * 0.1f;

  auto next_line = [&](const std::string& s) { v.old_line = v.line; v.line = s; v.line_at = now; };
  if (!v.games.empty()) {
    const float over = width(v.plain, fs, v.line) - room;
    const bool none = v.cur.id.empty(), gone = std::none_of(v.games.begin(), v.games.end(), [&](const Game& g) { return g.id == v.cur.id; });
    if (none || gone || !scored.empty() || now - v.line_at > line_time(over, speed)) {
      if (none || gone || !scored.empty() || ++v.line_n >= v.cur.lines.size()) {
        std::size_t i = 0;
        if (!scored.empty()) { while (i < v.games.size() && v.games[i].id != scored) ++i; }
        else if (!none && !gone) { while (v.games[i].id != v.cur.id) ++i; ++i; }
        const Game& g = v.games[i % v.games.size()];
        if (g.id != v.cur.id) { v.old = v.cur; v.cur = g; v.game_at = now; }
        v.line_n = 0;
      }
      next_line(v.cur.lines[v.line_n]);
    }
  }

  io.DisplaySize = ImVec2(W, float(h));
  io.DeltaTime = 1.0f / 60;
  ImGui_ImplDX11_NewFrame();
  ImGui::NewFrame();
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const ImU32 up = IM_COL32(58, 60, 66, 255), low = IM_COL32(20, 21, 24, 255);
  dl->AddRectFilledMultiColor(ImVec2(0, top), ImVec2(W, float(h)), up, up, low, low);
  dl->AddRectFilled(ImVec2(0, top), ImVec2(W, top + std::max(1.0f, bh * 0.018f)), IM_COL32(120, 123, 132, 255));
  // left: the league and the day of the game shown; right: whose scores they are
  const float tr = b.x + b.w * kTag;
  dl->AddRectFilledMultiColor(ImVec2(0, y1), ImVec2(tr, y1 + b.row), IM_COL32(10, 10, 12, 255), IM_COL32(10, 10, 12, 255), IM_COL32(26, 27, 30, 255), IM_COL32(26, 27, 30, 255));
  auto tag = [&](ImFont* f, float size, float y, ImU32 c, const std::string& s) {
    const float tw = width(f, size, s), most = tr - bh * 0.12f - 2;
    if (tw > most) size *= most / tw;
    dl->AddText(f, size, ImVec2(std::floor(tr - bh * 0.1f - std::min(tw, most)), y + (b.row - size) / 2), c, s.c_str());
  };
  tag(v.bold, b.row * 0.86f, y1, IM_COL32(240, 241, 244, 255), "NHL");
  const bool on = v.cur.state == kLive;
  tag(v.bold, bh * 0.215f, y2, v.late ? IM_COL32(255, 212, 60, 255) : on ? IM_COL32(255, 92, 84, 255) : IM_COL32(170, 173, 182, 255),
      v.late ? "DELAYED" : v.cur.id.empty() ? "" : on ? "LIVE" : day_name(v.cur.faceoff));
  dl->AddRectFilled(ImVec2(b.x + b.w * kMarkAt, y1), ImVec2(b.x + b.w * kMarkAt + std::max(1.0f, bh * 0.012f), y2 + b.row), IM_COL32(90, 93, 100, 255));
  picture(v, dl, kMark, ImVec2(b.x + b.w * (kMarkAt + 1) / 2, top + bh * 0.5f), b.w * (1 - kMarkAt) * 0.78f, bh * 0.42f, IM_COL32(214, 216, 222, 255));

  const auto ease = [](double t) { const float x = std::clamp(float(t / 0.35), 0.0f, 1.0f); return x * x * (3 - 2 * x); };
  if (v.games.empty()) {
    const char* say = !v.version ? (v.failed ? "The scores can't be reached right now." : "Getting the scores...") : "No NHL games today.";
    dl->AddText(v.plain, fs, ImVec2(lx + bh * 0.05f, y1 + (b.row - fs) / 2), IM_COL32(232, 233, 236, 255), say);
  } else {
    float k = ease(now - v.game_at);
    dl->PushClipRect(ImVec2(lx, y1), ImVec2(lr, y1 + b.row), true);
    if (k < 1 && !v.old.id.empty()) draw_game(v, dl, b, v.old, y1 - k * b.row);
    draw_game(v, dl, b, v.cur, y1 + (1 - k) * b.row);
    dl->PopClipRect();
    k = ease(now - v.line_at);
    const float ly = y2 + (b.row - fs) / 2, tx = lx + bh * 0.05f;
    dl->PushClipRect(ImVec2(lx, y2), ImVec2(lr, y2 + b.row), true);
    const ImU32 c = IM_COL32(232, 233, 236, 255);
    if (k < 1) dl->AddText(v.plain, fs, ImVec2(tx - std::max(0.0f, width(v.plain, fs, v.old_line) - room), ly - k * b.row), c, v.old_line.c_str());
    dl->AddText(v.plain, fs, ImVec2(tx - line_shift(now - v.line_at, width(v.plain, fs, v.line) - room, speed), ly + (1 - k) * b.row), c, v.line.c_str());
    dl->PopClipRect();
  }
  ImGui::Render();
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());  // (puts the device's state back)
  ImGui::SetCurrentContext(other);
}
