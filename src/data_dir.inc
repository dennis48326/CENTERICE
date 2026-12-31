// Options on the command line, and the one folder for everything the game makes (included by launcher.cpp).
//   --data=<folder>  settings, log, saves, music, shader cache, online key and the unpacked disc go there. RECOMPLAUNCHER_DATA
//                    (RecompLauncher sets it) means the same. Without either: beside the exe and the game files, as always.
//   --game=<folder>  the unpacked game, for this start only. With --prepare: the disc image or the folder to set up.
//   --prepare        sets the game up without a window and ends (prepare.inc).
std::wstring wide(const std::string& s, UINT cp) {
  std::wstring w(s.size() + 1, 0);
  w.resize(std::size_t(MultiByteToWideChar(cp, 0, s.c_str(), int(s.size()), &w[0], int(w.size()))));
  return w;
}
std::string narrow(const std::wstring& w) {  // UTF-8
  std::string o(w.size() * 4 + 1, 0);
  o.resize(std::size_t(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &o[0], int(o.size()), nullptr, nullptr)));
  return o;
}
const std::vector<std::wstring>& arguments() {
  static const std::vector<std::wstring> all = [] {
    std::vector<std::wstring> v;
    int n = 0;
    if (LPWSTR* a = CommandLineToArgvW(GetCommandLineW(), &n)) {
      for (int i = 1; i < n; ++i) v.push_back(a[i]);
      LocalFree(a);
    }
    return v;
  }();
  return all;
}
bool has_option(const char* name) {
  const std::wstring want = L"--" + wide(name, CP_UTF8);
  return std::find(arguments().begin(), arguments().end(), want) != arguments().end();
}
std::string option(const char* name) {  // --name=value or --name value, UTF-8; "" = not given
  const std::wstring want = L"--" + wide(name, CP_UTF8);
  const auto& a = arguments();
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (!a[i].compare(0, want.size() + 1, want + L"=")) return narrow(a[i].substr(want.size() + 1));
    if (a[i] == want && i + 1 < a.size() && a[i + 1].compare(0, 2, L"--")) return narrow(a[i + 1]);
  }
  return "";
}
// A whole path in the ANSI code page, which the toolkit works in: the short name where the long one doesn't fit; "" = no way.
std::string ansi_path(const std::wstring& p) {
  wchar_t b[1200], sh[1200];
  DWORD n = GetFullPathNameW(p.c_str(), 1200, b, nullptr);
  std::wstring w = n && n < 1200 ? b : p;
  while (w.size() > 3 && w.back() == L'\\') w.pop_back();
  const auto exact = [](const std::wstring& x) {
    const std::string a = to_ansi(narrow(x));
    return wide(a, CP_ACP) == x ? a : std::string();
  };
  std::string a = exact(w);
  if (a.empty() && (n = GetShortPathNameW(w.c_str(), sh, 1200)) && n < 1200) a = exact(sh);
  return a;
}
const std::string& data_dir() {  // no trailing separator; "" = none given
  static const std::string dir = [] {
    std::wstring w = wide(option("data"), CP_UTF8);
    if (w.empty()) {
      wchar_t b[1200];
      const DWORD n = GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", b, 1200);
      if (n && n < 1200) w = b;
    }
    if (w.empty()) return std::string();
    CreateDirectoryW(w.c_str(), nullptr);
    return ansi_path(w);
  }();
  return dir;
}
std::string base_dir() { return data_dir().empty() ? exe_dir() : data_dir() + "\\"; }  // with a trailing separator
