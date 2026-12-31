// --prepare --game=<disc image or folder>: the launcher's UNPACK without a window, for RecompLauncher and scripts (included
// by launcher.cpp). An image is unpacked into `game` in the data folder; a folder is used where it is. prepared.txt says which,
// written last, so a setup that was cut short never counts. Run again it finds that and does nothing; without --game it
// only looks whether the game is there. Prints "progress <0-1> <text>" lines, for a wrong file "wrong-input game <why>";
// 0 = ready to play.
struct Prepared {
  std::string folder;  // folder=<path>: the player's own
  std::string image;   // image=<fingerprint>: unpacked into game
};
std::string prepared_file() { return base_dir() + "prepared.txt"; }
Prepared prepared_read() {
  Prepared p;
  std::ifstream f(prepared_file());
  std::string line;
  while (std::getline(f, line)) {
    if (!line.compare(0, 7, "folder=")) p.folder = line.substr(7);
    if (!line.compare(0, 6, "image=")) p.image = line.substr(6);
  }
  return p;
}
bool prepared_write(const std::string& line) {
  const std::string tmp = prepared_file() + ".tmp";
  std::ofstream f(tmp, std::ios::trunc);
  f << line << "\n";
  f.close();
  return f && MoveFileExA(tmp.c_str(), prepared_file().c_str(), MOVEFILE_REPLACE_EXISTING);
}
// The folder --prepare set up, "" = none.
std::string prepared_dir() {
  const Prepared p = prepared_read();
  if (!p.folder.empty() && file_exists(p.folder + "\\default.xbe")) return p.folder;
  const std::string own = base_dir() + "game";
  return (!p.image.empty() || !data_dir().empty()) && file_exists(own + "\\default.xbe") ? own : "";
}

std::string fingerprint(const DiscImage& d) {  // what is on the disc and where: another image has another one
  std::uint64_t h = 14695981039346656037ull;
  const auto add = [&h](const void* p, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) h = (h ^ static_cast<const unsigned char*>(p)[i]) * 1099511628211ull;
  };
  const std::uint64_t base = d.files.empty() ? 0 : d.files[0].at;
  for (const DiscFile& f : d.files) {
    const std::uint64_t at = f.at - base;
    add(f.path.c_str(), f.path.size() + 1);
    add(&at, 8);
    add(&f.size, 8);
  }
  char b[20];
  std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
  return b;
}
bool unpacked_whole(const DiscImage& d, const std::string& dir) {
  for (const DiscFile& f : d.files) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA((dir + "\\" + f.path).c_str(), GetFileExInfoStandard, &a)) return false;
    if (!f.dir && ((std::uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow) != f.size) return false;
  }
  return !d.files.empty();
}
void remove_tree(const std::string& dir) {
  std::error_code e;
  std::filesystem::remove_all(std::filesystem::path(wide(dir, CP_ACP)), e);
}
int prepare_wrong(const std::string& why) {
  std::printf("wrong-input game %s.\n", why.c_str());
  return 1;
}
int prepare_failed(const std::string& why) {
  std::printf("%s.\n", why.c_str());
  return 1;
}
int prepare_built() {
  std::printf("progress 1 Already built\n");
  return 0;
}

int prepare() {
  if (data_dir().empty() && (!option("data").empty() || std::getenv("RECOMPLAUNCHER_DATA")))
    return prepare_failed("This folder's name has letters the game can't use. Choose a library folder with a plain name");
  const std::string own = base_dir() + "game";
  const bool ours = !data_dir().empty();  // `game` in the data folder is always this step's own
  remove_tree(own + ".unpacking");        // (left by a setup that was stopped)
  remove_tree(own + ".replaced");
  for (const char* n : {"saves", "music"})
    if (ours) CreateDirectoryA((base_dir() + n).c_str(), nullptr);
  const Prepared was = prepared_read();
  const std::wstring game = wide(option("game"), CP_UTF8);
  if (game.empty()) {
    GameCheck c;
    check_game(c, prepared_dir());
    if (!c.ok) return prepare_failed("The game isn't set up yet. Choose your disc image of ESPN NHL 2K5");
    if (was.folder.empty() && was.image.empty()) return prepare_failed("The setup didn't finish. Choose your disc image of ESPN NHL 2K5 again");
    return prepare_built();
  }
  std::printf("progress 0.01 Checking your copy\n");
  const DWORD kind = GetFileAttributesW(game.c_str());
  if (kind == INVALID_FILE_ATTRIBUTES) return prepare_wrong("It isn't there any more");

  const auto drop_own = [&]() -> bool {  // the unpacked disc of before, out of the way in one step
    if (folder_free(own)) return true;
    DeleteFileA(prepared_file().c_str());
    if (!MoveFileA(own.c_str(), (own + ".replaced").c_str())) return false;
    remove_tree(own + ".replaced");
    return true;
  };

  if (kind & FILE_ATTRIBUTE_DIRECTORY) {
    const std::string dir = ansi_path(game);
    if (dir.empty()) return prepare_wrong("This folder's name has letters the game can't use. Rename it, or choose the disc image");
    GameCheck c;
    check_game(c, dir);
    if (!c.ok) return prepare_wrong(c.error);
    const DWORD vc = GetFileAttributesA((dir + "\\vcdata").c_str());
    if (vc == INVALID_FILE_ATTRIBUTES || !(vc & FILE_ATTRIBUTE_DIRECTORY)) return prepare_wrong("The folder has default.xbe but not vcdata, the game's data");
    if (!_stricmp(was.folder.c_str(), dir.c_str())) return prepare_built();
    if (!was.image.empty() && _stricmp(dir.c_str(), own.c_str())) drop_own();
    if (!prepared_write("folder=" + dir)) return prepare_failed("The setup can't write into its folder");
    std::printf("progress 1 Ready\n");
    return 0;
  }

  const DiscImage d = open_image(narrow(game));
  if (!d.error.empty()) return prepare_wrong(d.error);
  const std::string id = fingerprint(d);
  if (was.image == id && unpacked_whole(d, own)) return prepare_built();
  if (was.image.empty() && unpacked_whole(d, own))
    return prepared_write("image=" + id) ? prepare_built() : prepare_failed("The setup can't write into its folder");
  if (!ours && was.image.empty() && !folder_free(own)) return prepare_failed("There is something else in " + to_utf8(own) + ". Move it away first");
  if (!drop_own()) return prepare_failed("The game's old files can't be replaced: is the game still running?");
  DeleteFileA(prepared_file().c_str());
  ULARGE_INTEGER room{};
  if (GetDiskFreeSpaceExA(base_dir().c_str(), &room, nullptr, nullptr) && room.QuadPart < d.bytes + (64ull << 20)) {
    char t[96];
    std::snprintf(t, sizeof t, "Not enough room: the game needs %.1f GB, %.1f GB is free", double(d.bytes) / 1e9, double(room.QuadPart) / 1e9);
    return prepare_failed(t);
  }
  Unpacker u;
  u.start(d, own);
  for (int i = 0; !u.ended; ++i) {
    if (i % 5 == 0)
      std::printf("progress %.3f Unpacking your disc: %.1f of %.1f GB\n", 0.02 + 0.97 * double(u.done) / double(u.total ? u.total : 1),
                  double(u.done) / 1e9, double(u.total) / 1e9);
    Sleep(100);
  }
  u.thread.join();
  if (!u.error.empty()) return prepare_failed(u.error);
  if (!prepared_write("image=" + id)) return prepare_failed("The setup can't write into its folder");
  std::printf("progress 1 Ready\n");
  return 0;
}
